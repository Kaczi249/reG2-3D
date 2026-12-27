"""The drawing tools of propsmith: bevelled plates cut from an outline, turned parts, rods, boxes, on carsmith's mesh.

A plate is an outline read off a sprite, in sprite pixels, given a thickness and a bevel. Everything else is
`carsmith/core.py`: lathe, sweep, rounded_box and the .glb writer.
"""
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from carsmith import core  # noqa: E402

COLOURS = {}


def colour(name, *rgb):
    """Registers a material: 0..255 values, as a sprite's pixel has them."""
    COLOURS[name] = tuple(c / 255.0 for c in rgb)
    return name


def write(mesh, path):
    missing = [n for n in mesh.parts if n not in COLOURS]
    if missing:
        raise SystemExit("%s: no colour for %s" % (path, ", ".join(missing)))
    mesh.write(path, lambda n: COLOURS[n], sorted(mesh.parts))
    return mesh.count()


# ---------------------------------------------------------------- outlines

def area(p):
    x, y = p[:, 0], p[:, 1]
    return 0.5 * float(np.sum(x * np.roll(y, -1) - np.roll(x, -1) * y))


def ccw(pts):
    p = np.asarray(pts, float)
    return p if area(p) > 0 else p[::-1]


def soft(pts, r, n=3):
    """The outline with its corners rounded to radius r (or a radius per corner)."""
    p = np.asarray(pts, float)
    rs = np.broadcast_to(np.asarray(r, float), (len(p),))
    out = []
    for i in range(len(p)):
        a, b, c = p[i - 1], p[i], p[(i + 1) % len(p)]
        u, v = a - b, c - b
        lu, lv = np.linalg.norm(u), np.linalg.norm(v)
        u, v = u / lu, v / lv
        cosang = float(np.clip(u @ v, -1, 1))
        half = math.acos(cosang) / 2
        if rs[i] <= 0 or half > math.radians(86):
            out.append(b)
            continue
        cut = min(rs[i] / math.tan(half), lu * 0.48, lv * 0.48)
        p0, p1 = b + u * cut, b + v * cut
        for t in np.linspace(0, 1, n + 1):
            out.append((1 - t) ** 2 * p0 + 2 * t * (1 - t) * b + t * t * p1)
    return np.array(out)


def ring(cx, cy, r, n=20, ry=None, a0=0.0, a1=360.0):
    full = abs(a1 - a0) >= 360
    a = np.radians(np.linspace(a0, a1, n, endpoint=not full))
    return np.stack([cx + np.cos(a) * r, cy + np.sin(a) * (r if ry is None else ry)], 1)


def bar(x0, y0, x1, y1, w, r=0.0):
    """A straight bar from one point to the other, w wide."""
    a, b = np.array([x0, y0], float), np.array([x1, y1], float)
    d = (b - a) / np.linalg.norm(b - a)
    n = np.array([-d[1], d[0]]) * w / 2
    q = np.array([a - n, b - n, b + n, a + n])
    return soft(q, r) if r else q


def grow(pts, k):
    """The outline moved out by k (in, when negative), point for point. An edge too short for the move (the arc of a
    corner rounder than the bevel is wide) shrinks to nothing: its points meet where its neighbours cross."""
    p = ccw(pts)
    count = len(p)
    e = np.roll(p, -1, 0) - p
    e = e / np.maximum(np.linalg.norm(e, axis=1, keepdims=True), 1e-12)
    n = np.stack([e[:, 1], -e[:, 0]], 1)
    alive = np.ones(count, bool)
    for _ in range(count):
        live = np.flatnonzero(alive)
        q = np.empty_like(p)
        for i in range(count):
            j1 = live[np.searchsorted(live, i) % len(live)]                 # the living edges before and after point i
            j0 = live[(np.searchsorted(live, i) - 1) % len(live)]
            n0, n1 = n[j0], n[j1]
            det = n0[0] * n1[1] - n0[1] * n1[0]
            if abs(det) < 1e-3:
                q[i] = p[i] + core.unit(n0 + n1) * k
            else:
                c0, c1 = n0 @ p[j0] + k, n1 @ p[j1] + k
                x = np.array([c0 * n1[1] - c1 * n0[1], c1 * n0[0] - c0 * n1[0]]) / det
                step = x - p[i]
                far = np.linalg.norm(step)
                limit = max(3.0 * abs(k), 1e-9) if j0 == (i - 1) % count and j1 == i else 1e9
                q[i] = p[i] + step * min(1.0, limit / max(far, 1e-12))
        run = np.einsum('ij,ij->i', np.roll(q, -1, 0) - q, e)
        bad = alive & (run < -1e-9)
        if not bad.any() or alive.sum() - 1 < 3:
            break
        alive[np.argmin(np.where(bad, run, np.inf))] = False
    return q


def ears(p):
    """Triangles (index triples) of a simple counter-clockwise outline."""
    idx, out = list(range(len(p))), []

    def cross(a, b, c):
        return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    while len(idx) > 3:
        best, pick = -2.0, None
        for k in range(len(idx)):
            i, j, l = idx[k - 1], idx[k], idx[(k + 1) % len(idx)]
            a, b, c = p[i], p[j], p[l]
            if cross(a, b, c) <= 1e-14:
                continue
            rest = p[[q for q in idx if q not in (i, j, l)]]
            s0 = (b[0] - a[0]) * (rest[:, 1] - a[1]) - (b[1] - a[1]) * (rest[:, 0] - a[0])
            s1 = (c[0] - b[0]) * (rest[:, 1] - b[1]) - (c[1] - b[1]) * (rest[:, 0] - b[0])
            s2 = (a[0] - c[0]) * (rest[:, 1] - c[1]) - (a[1] - c[1]) * (rest[:, 0] - c[0])
            if np.any((s0 > -1e-14) & (s1 > -1e-14) & (s2 > -1e-14)):
                continue
            u, v = a - c, b - c
            fat = cross(a, b, c) / max((a - b) @ (a - b), u @ u, v @ v)   # the fattest ear first: no slivers
            if fat > best:
                best, pick = fat, k
        if pick is None:
            break
        out.append((idx[pick - 1], idx[pick], idx[(pick + 1) % len(idx)]))
        idx.pop(pick)
    if len(idx) == 3:
        out.append(tuple(idx))
    return np.array(out)


class Frame(object):
    """Where a flat drawing lies: point = o + u*a + v*b + w*n."""

    def __init__(self, a, b, n, o=(0, 0, 0)):
        self.a, self.b, self.n, self.o = [np.asarray(q, float) for q in (a, b, n, o)]

    def __call__(self, p, w):
        p = np.asarray(p, float)
        return self.o + p[:, :1] * self.a + p[:, 1:2] * self.b + np.asarray(w, float).reshape(-1, 1) * self.n


FRONT = Frame((1, 0, 0), (0, 1, 0), (0, 0, 1))      # x right, y up, thickness along z
PLAN = Frame((1, 0, 0), (0, 0, 1), (0, 1, 0))       # seen from above: x right, z down the page, thickness up


def plate(mesh, mat, pts, w0, w1, bevel=0.0, frame=FRONT, caps=(True, True), crease=38.0, bevels=(True, True)):
    """An outline with a thickness from w0 to w1 and its rims bevelled."""
    p = ccw(pts)
    keep = np.linalg.norm(np.roll(p, -1, 0) - p, axis=1) > 1e-7
    p = p[keep]
    if w1 < w0:
        w0, w1 = w1, w0
    bevel = min(bevel, (w1 - w0) * 0.49)
    e = np.roll(p, -1, 0) - p
    e = e / np.linalg.norm(e, axis=1, keepdims=True)
    n = np.stack([e[:, 1], -e[:, 0]], 1)                       # outward, of the edge after each point
    before = np.roll(n, 1, 0)
    smooth = np.einsum('ij,ij->i', before, n) > math.cos(math.radians(crease))
    mean = core.unit(before + n)
    n_start = np.where(smooth[:, None], mean, n)               # normal at the edge's first point
    n_end = np.where(np.roll(smooth, -1)[:, None], np.roll(mean, -1, 0), n)
    inner = grow(p, -bevel) if bevel else p
    b0, b1 = bevel if bevels[0] else 0.0, bevel if bevels[1] else 0.0
    loops = [(inner if b0 else p, w0), (p, w0 + b0), (p, w1 - b1), (inner if b1 else p, w1)]
    tilt = [-1, 0, 1]
    for k in range(3):
        (q0, z0), (q1, z1) = loops[k], loops[k + 1]
        if z1 - z0 < 1e-9:
            continue
        a, b = frame(q0, z0), frame(np.roll(q0, -1, 0), z0)
        c, d = frame(np.roll(q1, -1, 0), z1), frame(q1, z1)

        def normal(v):
            return core.unit(v[:, :1] * frame.a + v[:, 1:2] * frame.b + tilt[k] * frame.n)
        ns, ne = normal(n_start), normal(n_end)
        mesh.tris(mat, np.stack([a, b, c, a, c, d], 1).reshape(-1, 3), np.stack([ns, ne, ne, ns, ne, ns], 1).reshape(-1, 3))
    for q, z, s, on in ((loops[0][0], w0, -1, caps[0]), (loops[3][0], w1, 1, caps[1])):
        if on:
            q = q[np.linalg.norm(np.roll(q, -1, 0) - q, axis=1) > 1e-7]
            t = ears(q)
            if len(t) != len(q) - 2:
                raise ValueError("a plate of %s has an outline that crosses itself: %s" % (mat, p.round(2).tolist()))
            mesh.tris(mat, frame(q[t.ravel()], z), np.broadcast_to(frame.n * s, (len(t) * 3, 3)))


def turned(mesh, mat, centre, axis, profile, sides=20, sharp=32.0, sx=1.0, sy=1.0, up=(0, 1, 0)):
    """A lathe part; the profile's corners sharper than `sharp` degrees stay edges."""
    pr = np.asarray(profile, float)
    d = core.unit(pr[1:] - pr[:-1])
    crease = [i for i in range(1, len(pr) - 1) if d[i - 1] @ d[i] < math.cos(math.radians(sharp))]
    core.lathe(mesh, mat, centre, axis, pr, sides=sides, crease=crease, sx=sx, sy=sy, up=up)


def rod(mesh, mat, a, b, r, sides=12, r1=None, bevel=0.0):
    a, b = np.asarray(a, float), np.asarray(b, float)
    l = float(np.linalg.norm(b - a))
    r1 = r if r1 is None else r1
    if bevel:
        pr = [(0, 0), (r - bevel, 0), (r, bevel), (r1, l - bevel), (r1 - bevel, l), (0, l)]
    else:
        pr = [(0, 0), (r, 0), (r1, l), (0, l)]
    turned(mesh, mat, a, b - a, pr, sides)


def box(mesh, mat, x, y, z, r=0.0, rot=None, n=2):
    """A box from its extents along each axis, edges rounded to r."""
    lo, hi = np.array([min(x), min(y), min(z)], float), np.array([max(x), max(y), max(z)], float)
    core.rounded_box(mesh, mat, (lo + hi) / 2, hi - lo, r if r else (hi - lo).min() * 0.02, rot=rot, n=n)


def pipe(mesh, mat, pts, r, sides=8, up=(0, 1, 0), closed=False, round_ends=2, ry=None):
    core.sweep(mesh, mat, pts, up, core.circle(r, sides, ry), closed=closed, round_ends=0 if closed else round_ends)


def curve(pts, n=16):
    """A smooth line through the points (Catmull-Rom)."""
    p = np.asarray(pts, float)
    q = np.concatenate([[2 * p[0] - p[1]], p, [2 * p[-1] - p[-2]]])
    out = []
    per = max(2, n // (len(p) - 1))
    for i in range(1, len(q) - 2):
        for t in np.arange(per) / per:
            out.append(0.5 * (2 * q[i] + (q[i + 1] - q[i - 1]) * t + (2 * q[i - 1] - 5 * q[i] + 4 * q[i + 1] - q[i + 2]) * t * t
                              + (3 * q[i] - q[i - 1] - 3 * q[i + 1] + q[i + 2]) * t ** 3))
    out.append(p[-1])
    return np.array(out)


def rotation(axis, deg):
    a = math.radians(deg)
    x, y, z = core.unit(axis)
    c, s, t = math.cos(a), math.sin(a), 1 - math.cos(a)
    return np.array([[t * x * x + c, t * x * y - s * z, t * x * z + s * y],
                     [t * x * y + s * z, t * y * y + c, t * y * z - s * x],
                     [t * x * z - s * y, t * y * z + s * x, t * z * z + c]])


def moved(mesh, rot=None, scale=1.0, shift=(0, 0, 0), names=None):
    """A copy of the mesh turned, scaled and moved (in that order); `names` renames materials."""
    out = core.Mesh()
    r = np.eye(3) if rot is None else np.asarray(rot, float)
    for mat, chunks in mesh.parts.items():
        to = names(mat) if names else mat
        for p, n, u in chunks:
            out.parts.setdefault(to, []).append((p @ r.T * scale + np.asarray(shift, float), n @ r.T, u))
    return out


def join(mesh, other):
    for mat, chunks in other.parts.items():
        mesh.parts.setdefault(mat, []).extend(chunks)
    return mesh


def stand(mesh, height=None, longest=None, y0=0.0):
    """Scaled to a height or a longest side, centred over the origin, its lowest point on y0."""
    lo, hi = mesh.bounds()
    k = 1.0
    if height:
        k = height / (hi[1] - lo[1])
    if longest:
        k = longest / float((hi - lo).max())
    c = (lo + hi) / 2 * k
    return moved(mesh, scale=k, shift=(-c[0], y0 - lo[1] * k, -c[2]))
