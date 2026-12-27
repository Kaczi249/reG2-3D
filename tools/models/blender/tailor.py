# The tailor of the pedestrians' clothes (build_ped.py): a garment is one piece of cloth, not a barrel with tubes stuck
# into it. It is cut on a body that holds its limbs a little away from itself — a signed distance field, the torso
# and the limbs run together over a few millimetres, so the armpit and the crotch are fillets and the shoulder is one
# line from the neck to the arm — meshed evenly, trimmed (hems, cuffs, neckline, the open front, the armhole), and then
# laid onto the rest pose, where the arms hang straight down.
#
# Pure numpy, game axes (x right, y up, z back). Everything is symmetric in x; `ax` below is |x|.
import math

import numpy as np


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def smooth_union(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0.0, 1.0)
    return b + (a - b) * h - k * h * (1.0 - h)


class Table:
    """A value along y, tabulated from a function (or knots) and smoothed, so a profile given by its corners has none."""

    def __init__(self, of, y0, y1, smooth=0.0020, dy=0.0005):
        self.y = np.arange(y0, y1 + dy, dy)
        if callable(of):
            v = np.array([of(y) for y in self.y], float)
        else:
            knots = sorted(of)
            v = np.interp(self.y, [k[0] for k in knots], [k[1] for k in knots])
        if smooth > 0.0:
            n = int(round(3.0 * smooth / dy))
            w = np.exp(-0.5 * (np.arange(-n, n + 1) * dy / smooth) ** 2)
            v = np.convolve(np.pad(v, n, mode="edge"), w / w.sum(), mode="valid")
        self.v = v
        self.d = np.gradient(v, dy)

    def __call__(self, y):
        return np.interp(y, self.y, self.v)

    def slope(self, y):
        return np.interp(y, self.y, self.d)


class Trunk:
    """A stack of superellipses along y: `section(y)` is (half width, half depth)."""

    def __init__(self, section, y0, y1, power=2.12, smooth=0.0020):
        self.hx = Table(lambda y: section(y)[0], y0, y1, smooth)
        self.hz = Table(lambda y: section(y)[1], y0, y1, smooth)
        self.power = power

    def __call__(self, q):
        n, y = self.power, q[:, 1]
        hx, hz = self.hx(y), self.hz(y)
        u, v = np.abs(q[:, 0]) / hx, np.abs(q[:, 2]) / hz
        r = np.maximum((u ** n + v ** n) ** (1.0 / n), 1e-4)
        k = r ** (1.0 - n)
        gx, gz = k * u ** (n - 1.0) / hx, k * v ** (n - 1.0) / hz
        gy = -k * (u ** n * self.hx.slope(y) / hx + v ** n * self.hz.slope(y) / hz)
        return (r - 1.0) / np.maximum(np.sqrt(gx * gx + gy * gy + gz * gz), 0.35 / np.maximum(hx, hz))


class Limb:
    """An arm or a leg hanging from `pivot`: round about the vertical through x = cx, z = 0 in the rest pose, its radius along
    y a table, capped with a ball at `top`. In the cut it is turned out about the pivot by `spread`."""

    def __init__(self, pivot, cx, top, radii, spread, depth=0.94, smooth=0.0020):
        self.pivot, self.cx, self.top, self.depth, self.spread = pivot, cx, top, depth, spread
        self.r = Table(radii, min(k[0] for k in radii) - 0.03, top + 0.004, smooth)

    def turn(self, q, angle):
        """q (x >= 0) turned about the pivot, outwards for a positive angle (one per point, or one)."""
        c, s = np.cos(angle), np.sin(angle)
        dx, dy = q[:, 0] - self.pivot[0], q[:, 1] - self.pivot[1]
        # hanging down is -y; outwards is +x
        return np.stack([self.pivot[0] + c * dx - s * dy, self.pivot[1] + s * dx + c * dy, q[:, 2]], 1)

    def __call__(self, q):
        r = self.turn(q, -self.spread)
        y = np.minimum(r[:, 1], self.top)
        over = np.maximum(r[:, 1] - self.top, 0.0)
        rad = self.r(y)
        d = np.sqrt((r[:, 0] - self.cx) ** 2 + (r[:, 2] / self.depth) ** 2 + over ** 2) - rad
        return d / np.sqrt(1.0 + self.r.slope(y) ** 2)


def capsule(q, a, b, ra, rb, depth):
    s = np.array([1.0, 1.0, 1.0 / depth])
    a, b, q = np.asarray(a) * s, np.asarray(b) * s, q * s
    ab = b - a
    t = np.clip(((q - a) @ ab) / (ab @ ab), 0.0, 1.0)
    return np.linalg.norm(q - a - t[:, None] * ab, axis=1) - (ra + (rb - ra) * t)


def mirrored(field):
    def f(p):
        q = p.copy()
        q[:, 0] = np.abs(q[:, 0])
        return field(q)
    return f


def gradient(field, p, e=2e-4):
    g = np.empty_like(p)
    for k in range(3):
        d = np.zeros(3)
        d[k] = e
        g[:, k] = (field(p + d) - field(p - d)) / (2.0 * e)
    return g


def project(field, p, rounds=3):
    for _ in range(rounds):
        g = gradient(field, p)
        move = field(p)[:, None] * g / np.maximum((g * g).sum(1), 0.05)[:, None]
        n = np.linalg.norm(move, axis=1, keepdims=True)
        p = p - move * np.minimum(1.0, 0.002 / np.maximum(n, 1e-12))
    return p


def surface(field, lo, hi, h):
    """The zero surface of `field` as (points, quads): surface nets, evened out and pulled back onto the surface."""
    n = [int(math.ceil((b - a) / h)) + 1 for a, b in zip(lo, hi)]
    # symmetric about x = 0, with a plane of cell middles on it: a column of vertices runs down the middle of the front
    if n[0] % 2:
        n[0] += 1
    x0 = -(n[0] - 1) * h / 2.0
    axes = [x0 + np.arange(n[0]) * h, lo[1] + np.arange(n[1]) * h, -(n[2] - 1) * h / 2.0 + np.arange(n[2]) * h]
    grid = np.stack(np.meshgrid(*axes, indexing="ij"), -1).reshape(-1, 3)
    f = field(grid).reshape(n)
    inside = f < 0.0
    total = np.zeros([k - 1 for k in n] + [3])
    count = np.zeros([k - 1 for k in n])
    edges = []
    for d in range(3):
        a = tuple(slice(0, -1) if k == d else slice(None) for k in range(3))
        b = tuple(slice(1, None) if k == d else slice(None) for k in range(3))
        idx = np.argwhere(inside[a] != inside[b])
        fa, fb = f[a][tuple(idx.T)], f[b][tuple(idx.T)]
        at = np.stack([axes[k][idx[:, k]] for k in range(3)], 1)
        at[:, d] += h * fa / (fa - fb)
        e1, e2 = (d + 1) % 3, (d + 2) % 3
        cells = []
        for s1, s2 in ((0, 0), (1, 0), (1, 1), (0, 1)):
            c = idx.copy()
            c[:, e1] -= s1
            c[:, e2] -= s2
            cells.append(c)
        ok = np.all([np.all((c >= 0) & (c < np.array(n) - 1), axis=1) for c in cells], axis=0)
        for c in cells:
            np.add.at(total, tuple(c[ok].T), at[ok])
            np.add.at(count, tuple(c[ok].T), 1.0)
        edges.append(([c[ok] for c in cells], fa[ok] < 0.0))
    used = count > 0
    number = np.full(count.shape, -1)
    number[used] = np.arange(used.sum())
    points = total[used] / count[used][:, None]
    quads = []
    for cells, out in edges:
        q = np.stack([number[tuple(c.T)] for c in cells], 1)
        q[~out] = q[~out][:, ::-1]
        quads.append(q)
    quads = np.concatenate(quads)
    points = project(field, points)
    middle = np.abs(points[:, 0]) < h * 0.05
    a, b = quads.ravel(), np.roll(quads, -1, axis=1).ravel()
    i, j = np.concatenate([a, b]), np.concatenate([b, a])
    deg = np.bincount(i, minlength=len(points))[:, None]
    for _ in range(8):
        mean = np.stack([np.bincount(i, points[j, k], minlength=len(points)) for k in range(3)], 1) / deg
        points = points + 0.55 * (mean - points)
        points[middle, 0] = 0.0
        points = project(field, points, 1)
        points[middle, 0] = 0.0
    return points, [list(map(int, q)) for q in quads]


class Cloth:
    """The mesh while it is being cut: `points`, `polys` (outward wound) and `piece`, one label for each polygon."""

    def __init__(self, field, lo, hi, h):
        self.field, self.h = field, h
        points, self.polys = surface(field, lo, hi, h)
        self.points = list(points)
        self.piece = [0] * len(self.polys)

    def trim(self, g, keep=True, label=None, snap=0.34):
        """Cut along g = 0 (a function of an (n, 3) array). The side g < 0 falls away, or with `label` becomes that piece.
        A vertex close to the line is moved onto it, so the cut leaves no slivers."""
        p = np.array(self.points)
        v = g(p)
        near = {}
        for poly in self.polys:
            for a, b in zip(poly, poly[1:] + poly[:1]):
                if a < b and v[a] * v[b] < 0.0:
                    t = v[a] / (v[a] - v[b])
                    at = p[a] + (p[b] - p[a]) * t
                    for k, share in ((a, t), (b, 1.0 - t)):
                        if share < snap and share < near.get(k, (9.0,))[0]:
                            near[k] = (share, at)
        if near:
            ks = list(near)
            at = np.array([near[k][1] for k in ks])
            for _ in range(3):                      # on the surface and on the line
                at = project(self.field, at, 1)
                gg = gradient(g, at)
                at = at - np.clip(g(at), -0.001, 0.001)[:, None] * gg / np.maximum((gg * gg).sum(1), 0.05)[:, None]
            for k, q in zip(ks, at):
                self.points[k] = q
                v[k] = 0.0
        eps = 1e-7
        made = {}

        def crossing(a, b):
            key = (min(a, b), max(a, b))
            if key not in made:
                a, b = key
                t = v[a] / (v[a] - v[b])
                q = np.asarray(self.points[a]) * (1.0 - t) + np.asarray(self.points[b]) * t
                made[key] = len(self.points)
                self.points.append(project(self.field, q[None], 1)[0])
            return made[key]

        polys, piece = [], []
        for poly, lab in zip(self.polys, self.piece):
            s = [v[k] for k in poly]
            if min(s) >= -eps:
                polys.append(poly)
                piece.append(lab)
                continue
            if max(s) <= eps:
                if label is not None:
                    polys.append(poly)
                    piece.append(label)
                continue
            sides = ([], [])
            for i, a in enumerate(poly):
                b = poly[(i + 1) % len(poly)]
                if v[a] >= -eps:
                    sides[0].append(a)
                if v[a] <= eps:
                    sides[1].append(a)
                if (v[a] > eps and v[b] < -eps) or (v[a] < -eps and v[b] > eps):
                    c = crossing(a, b)
                    sides[0].append(c)
                    sides[1].append(c)
            for part, lab2 in ((sides[0], lab), (sides[1], label)):
                if len(part) > 2 and lab2 is not None:
                    polys.append(part)
                    piece.append(lab2)
        self.polys, self.piece = polys, piece
        return self

    def finish(self):
        """Drop what no polygon uses; returns self with arrays."""
        used = sorted({k for poly in self.polys for k in poly})
        new = {k: i for i, k in enumerate(used)}
        self.points = np.array([self.points[k] for k in used])
        self.polys = [[new[k] for k in poly] for poly in self.polys]
        return self


def normals(points, polys):
    """Angle-free area-weighted vertex normals of an outward wound mesh."""
    n = np.zeros_like(points)
    for poly in polys:
        q = points[poly]
        c = np.zeros(3)
        for i in range(1, len(poly) - 1):
            c += np.cross(q[i] - q[0], q[i + 1] - q[0])
        for k in poly:
            n[k] += c
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-15)


def boundary(polys, member=None):
    """The open edges of the polygons (of those in `member`) as (a, b) in the polygon's own direction."""
    seen = {}
    for i, poly in enumerate(polys):
        if member is not None and not member[i]:
            continue
        for a, b in zip(poly, poly[1:] + poly[:1]):
            seen[(a, b)] = i
    return [(e, i) for e, i in seen.items() if (e[1], e[0]) not in seen]


def loops(edges):
    """Edges joined end to end into lines: lists of vertices, a closed one with its first repeated at the end."""
    after = {}
    for a, b in edges:
        after.setdefault(a, []).append(b)
    starts = [a for a in after if a not in {b for _a, b in edges}] + list(after)
    out = []
    for s in starts:
        while after.get(s):
            line = [s]
            while after.get(line[-1]):
                line.append(after[line[-1]].pop())
            out.append(line)
    return out
