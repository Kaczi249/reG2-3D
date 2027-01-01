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
LEAN = .1 / 64   # cells: the smooth outline lies this far outside the pixels' steps (a model short of a pixel's half loses it)
SETBACK = .88    # the least a corner's distance from where the end begins is squeezed to: more opened the seams of a round nose
APRON = 3        # pixels: how far from either end the gap behind a bumper is closed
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
    triangles cut. (For rail stock, trailers, the tank and wrecks only: sheet metal creases under it, see `ease`.)"""
    d = mask(spec["car"])
    if d is None:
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


def _soft(stair, room=.3 / 64.0, steps=False):
    """The smoothest line within `room` of a line of pixel steps (cells): a pixel is the model's when the model covers
    more than half of it, so a line that stays under half a pixel from the steps draws the same picture - and a slope
    drawn as a flight of steps is a slope again.

    `steps`: where the picture steps in by more than a pixel from one row to the next - the end of a pontoon fender,
    a cab before its load - sheet metal cannot follow, and pressed onto the step it creased there; the line has room
    for a slope across such a step instead, and the picture's corner is left to the pixels."""
    from hull import gauss
    stair = stair + LEAN
    if steps:
        jump = np.abs(np.diff(stair)) * 64.0
        jump = np.maximum(np.concatenate([[0.0], jump]), np.concatenate([jump, [0.0]]))
        over = np.max(np.lib.stride_tricks.sliding_window_view(np.pad(np.maximum(jump - 1.0, 0), 2), 5), 1)
        room = room + .6 * over / 64.0
    lo, hi = stair - room, stair + room
    out = stair.astype(float)
    for sigma in (8.0, 5.0, 3.0, 1.5):
        for _ in range(40):
            out = np.clip(gauss(out, min(sigma, (len(out) - 2) / 4.0)), lo, hi)
    return out


def _closed(line, reach=8):
    """The line with its notches up to `reach` pixels to either side filled; its corners stay."""
    view = lambda v, pad: np.lib.stride_tricks.sliding_window_view(np.pad(v, reach, mode="constant", constant_values=pad), 2 * reach + 1)
    return view(view(line, -np.inf).max(1), np.inf).min(1)


def _extent(tris, ax, at, grid):
    """How far the triangles reach along `ax` to either side at each place of `grid` along `at`: (plus, minus)."""
    g0, step, n = grid[0], grid[1] - grid[0], len(grid)
    plus, minus = np.zeros(n), np.zeros(n)
    v = tris.reshape(-1, 3)
    i = np.clip(np.rint((v[:, at] - g0) / step).astype(int), 0, n - 1)
    np.maximum.at(plus, i, v[:, ax])
    np.maximum.at(minus, i, -v[:, ax])
    for k in range(3):
        a, b = tris[:, k], tris[:, (k + 1) % 3]
        i0 = np.ceil((np.minimum(a[:, at], b[:, at]) - g0) / step).astype(int)
        i1 = np.floor((np.maximum(a[:, at], b[:, at]) - g0) / step).astype(int)
        i0, i1 = np.clip(i0, 0, n), np.clip(i1, -1, n - 1)
        count = np.maximum(i1 - i0 + 1, 0)
        e = np.repeat(np.arange(len(a)), count)
        if not len(e):
            continue
        j = np.arange(len(e)) - np.repeat(np.cumsum(count) - count, count) + i0[e]
        d = b[e, at] - a[e, at]
        t = np.where(np.abs(d) > 1e-12, (grid[j] - a[e, at]) / np.where(np.abs(d) > 1e-12, d, 1), 0)
        x = a[e, ax] + (b[e, ax] - a[e, ax]) * np.clip(t, 0, 1)
        np.maximum.at(plus, j, x)
        np.maximum.at(minus, j, -x)
    return plus, minus


def ease(mesh, spec, span=.16):
    """A car's body is drawn in onto its picture without a cut: `trim` moved the points that stood outside onto the
    steps of the pixels and left the sheet metal round them where it was, which showed as creases behind the arches,
    at the corners and along the sills. Here the outline is the smooth line the steps stand for (_soft), and the body
    is pressed in onto it as footprint.fit does (footprint.press): what stands outside comes in, the sheet metal
    beside it gives way, and nothing is cut.

    Along the car first (a bumper is a bar and the picture's nose is round: the corners are set back over the last
    `span` of the length, by a pixel at most - a rounder nose than its hull stays the hull's), then across. Tyres are left round; mirrors and handles amidships are not the body.

    A truck's load goes the same way: its boxes take the squeeze as a bend of a third of a pixel, where the cut left
    dents in the skirt under them."""
    d = mask(spec["car"])
    if d is None:
        return
    from core import smoothstep
    from hull import gauss
    h, w = d.shape
    rows = [np.where(r)[0] for r in d]
    cols = [np.where(c)[0] for c in d.T]
    SUB = 4                                             # places a pixel

    def body(only=None):
        out = []
        for name, chunks in mesh.parts.items():
            if "car_tyre" in name or "car_rim" in name or "glass" in name:
                continue
            if only and not name.startswith(only):
                continue
            for p, _, _ in chunks:
                t = np.asarray(p, float).reshape(-1, 3, 3)
                if "chrome" in name:
                    t = t[np.abs(t[:, :, 2]).min(1) > h / 128.0 - .10]
                out.append(t)
        return np.concatenate(out)

    def calm(s):
        """A factor along the outline without a jump, and nowhere much larger than asked: over a pixel and a half to
        either side (over a third of a pixel, as it was, the step folded bumpers and headlamps onto themselves)."""
        low = np.min(np.lib.stride_tricks.sliding_window_view(np.pad(s, 5, mode="edge"), 11), 1)
        return gauss(low, 3.0)

    def moved(fn):
        lamps = {key: mesh.parts[key[0]][key[1]][0] for key in mesh.held() if key[1] < len(mesh.parts.get(key[0], ()))}
        for name, chunks in mesh.parts.items():
            if "car_tyre" in name or "car_rim" in name:
                continue
            for i, (p, n, u) in enumerate(chunks):
                chunks[i] = (fn(np.asarray(p, float).copy()), n, u)
        for part in mesh.rigid:         # (a lamp goes whole, see core.Mesh.press_points)
            own = [key for key in part if key in lamps]
            if own:
                q = np.concatenate([lamps[key] for key in own])
                c = ((q.min(0) + q.max(0)) / 2)[None]
                d = fn(c.copy()) - c
                for name, k in own:
                    mesh.parts[name][k] = (lamps[(name, k)] + d,) + tuple(mesh.parts[name][k][1:])
        for k, p in mesh.anchors.items():
            if k != "eye":
                mesh.anchors[k] = fn(np.asarray(p, float).copy())

    # -- along: each column's two ends
    grid = (np.arange(w * SUB) + .5) / SUB / 64.0 - w / 128.0
    centre = (np.arange(w) + .5 - w / 2.0) / 64.0
    full = np.array([len(c) > 0 for c in cols])
    if full.sum() >= 4:
        far = _soft(np.array([(c.max() + 1 - h / 2.0) / 64.0 for c in cols if len(c)]))
        near = _soft(np.array([(h / 2.0 - c.min()) / 64.0 for c in cols if len(c)]))
        if hasattr(mesh, "side"):   # a bumper runs straight past the notches between lamps and guards
            far, near = _closed(far), _closed(near)
        ref = h / 128.0 - span
        plus, minus = _extent(body(), 2, 0, grid)
        fs = []
        for have, lim in ((plus, far), (minus, near)):
            lim = np.interp(grid, centre[full], lim)
            s = np.where(have > ref + 1e-4, np.clip((lim - ref) / np.maximum(have - ref, 1e-6), SETBACK, 1.0), 1.0)
            inside = (grid >= centre[full][0]) & (grid <= centre[full][-1])
            s = np.interp(grid, grid[inside], s[inside])        # (what stands beside the picture goes along with its edge)
            wide = np.max(np.lib.stride_tricks.sliding_window_view(np.pad(have, 5, mode="edge"), 11), 1)
            fs.append((gauss(wide, 3.0), calm(s)))

        def along(p):
            for sign, (have, s) in ((1.0, fs[0]), (-1.0, fs[1])):
                q = sign * p[:, 2] - ref
                on = q > 0
                room = np.maximum(np.interp(p[:, 0], grid, have) - ref, 1e-6)
                u = np.clip(q / room, 0, 1)
                f = 1 + (np.interp(p[:, 0], grid, s) - 1) * u
                p[:, 2] = np.where(on, sign * (ref + q * f), p[:, 2])
            return p
        moved(along)

    # -- across: each row's two sides
    grid = (np.arange(h * SUB) + .5) / SUB / 64.0 - h / 128.0
    centre = (np.arange(h) + .5 - h / 2.0) / 64.0
    full = np.array([len(c) > 0 for c in rows])
    # (a truck's load is a box: its side keeps to the steps within a pixel, not a third, and runs straight)
    room = np.where(centre[full] > getattr(mesh, "load_z", 9.0), 1.0, .3) / 64.0
    far = _soft(np.array([(c.max() + 1 - w / 2.0) / 64.0 for c in rows if len(c)]), room, steps=True)
    near = _soft(np.array([(w / 2.0 - c.min()) / 64.0 for c in rows if len(c)]), room, steps=True)
    # The ends of the smooth line ran inside the picture (it has room there for the step of a round nose), up to three
    # pixels: bumpers were pressed to that and folded. It is nowhere narrower there than the row drawn.
    i = np.arange(full.sum())
    end = np.minimum(i, i[::-1]) < 10
    far = np.where(end, np.maximum(far, [(c.max() + 1 - w / 2.0) / 64.0 + LEAN for c in rows if len(c)]), far)
    near = np.where(end, np.maximum(near, [(w / 2.0 - c.min()) / 64.0 + LEAN for c in rows if len(c)]), near)
    if hasattr(mesh, "side"):       # a side drawn straight is not pressed into the picture's waists
        side = mesh.side(centre[full])
        far, near = np.maximum(far, side), np.maximum(near, side)
    import footprint
    for _ in range(2):
        # The body, and what lies on it for a length - a moulding, a running board; a mirror or a handle would press
        # a dimple into the panel under it, and is left standing out (a pixel).
        fs = []
        for have, all_, lim in zip(_extent(body(footprint.BODY), 0, 2, grid), _extent(body(), 0, 2, grid), (far, near)):
            on = np.maximum(all_ - have, 0)
            win = 4 * SUB + 1
            low = np.min(np.lib.stride_tricks.sliding_window_view(np.pad(on, win // 2, mode="edge"), win), 1)
            on = np.max(np.lib.stride_tricks.sliding_window_view(np.pad(low, win // 2, mode="edge"), win), 1)
            # (The face of a bumper lies along a row: pressed in by the width of its own row it sheared and folded. The
            # ends have been set back column by column above; the sides are pressed in from three pixels behind them.)
            lim = np.interp(grid, centre[full], lim)
            face = smoothstep(1.5 / 64, 5.0 / 64, h / 128.0 - np.abs(grid)) if not hasattr(mesh, "load_z") else 1.0
            lim = have + on - np.maximum(have + on - lim, 0) * face
            fs.append((have + on, footprint.within(have + on, lim, 2.5 * SUB)))

        def across(p):
            for sign, (have, lim) in ((1.0, fs[0]), (-1.0, fs[1])):
                x = footprint.press(sign * p[:, 0], np.interp(p[:, 2], grid, have), np.interp(p[:, 2], grid, lim))
                p[:, 0] = np.where(sign * p[:, 0] > 0, sign * x, p[:, 0])
            return p
        footprint.finer(mesh, across)
        moved(across)


def holes(mesh, spec, edge=False, least=1):
    """Drawn pixels inside the picture that the model leaves open (rows from the tail, as compare.top draws), as a list
    of holes: (pixels [(row, col)], the height its plate lies at). `edge`: the picture's outline pixels too, where the
    hole is `least` pixels wide across the car or reaches inside the outline."""
    import compare
    drawn_px = mask(spec["car"])
    if drawn_px is None:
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
    # ... and the apron: between a bumper's bar and the body the picture is drawn through, and the model has a gap a
    # pixel deep there, on the outline's last rows where no pixel is an inner one.
    apron = pad[1:-1, :-2] & d & pad[1:-1, 2:]
    apron[APRON:h - APRON] = False
    open_px = (d if edge else inner | apron) & ~body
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
        across = max(b for _, b in part) - min(b for _, b in part) + 1
        if (across >= least or any(inner[a, b] for a, b in part)) if edge else len(part) >= LEAST:            # (smaller: the rasteriser's, not the model's)
            # Just under the low metal round the hole (its lower quarter: one tyre beside it is not the frame), so the plate closes the frame it lies in and does not hang
            # in the air below it (a plate at one height for all showed from the side as a line under the transporter).
            out.append((part, max(Y, (float(np.percentile(rim, 25)) if rim else Y) - DROP)))
    return (h, w), out


def fill(mesh, spec, edge=False, least=1):
    """Lays the plates; returns how many pixels they cover. `edge`: out to the picture's outline (a vehicle of boxes,
    whose outline is brackets and buffers; a car's is its hull's business). `least`: a truck's load is smooth sheet
    metal with the outline's steps a pixel beside it - a plate under each single step showed from the side as a row of
    dark ticks beside the skirt, so only what lies across the car is closed there (the gap between cab and load, the tail)."""
    size, found = holes(mesh, spec, edge, least)
    if not found:
        return 0
    h, w = size
    pts, count = [], 0
    for part, y in found:
        px = np.zeros((h, w), bool)
        for a, b in part:
            px[a, b] = True
        if hasattr(mesh, "side"):       # its bumper is one straight bar: no plate stands ahead of it
            px[[0, -1]] = False
        if hasattr(mesh, "body"):       # its wheels stand outside the body: past it a plate would hang in the air
            q = np.abs((np.arange(w) + .5 - w / 2.0) / 64.0)
            px &= q[None] < mesh.body((h / 2.0 - np.arange(h) - .5) / 64.0)[:, None] - 5 / 64.0
        count += int(px.sum())
        for i in np.where(px.any(1))[0]:
            row = np.concatenate([[False], px[i], [False]])
            edges = np.where(row[1:] != row[:-1])[0]
            z0, z1 = (h / 2.0 - i) / 64.0, (h / 2.0 - i - 1) / 64.0
            for a, b in zip(edges[::2], edges[1::2]):
                x0, x1 = (a - w / 2.0) / 64.0, (b - w / 2.0) / 64.0
                pts += [(x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z0), (x1, y, z1), (x0, y, z1)]
    if not pts:
        return 0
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
