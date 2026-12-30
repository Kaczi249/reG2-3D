"""Markings: thin faces of their own over the lacquer, each with a colour from the car's paint job (lacquer.py).

DECALS[car] = [(kind, colour, numbers ...)], measured in the sprite's art pixels: |x| from the centre line, rows from
the nose, so a marking stands where the top-down picture has it. A face keeps clear of windows; one that crosses a door
belongs to that door and swings with it.
"""
import numpy as np

from core import unit

LIFT = .0016
TAXI = lambda a, b: [("check", "white", "black", r0, r1, 4) for r0, r1 in (a, b)]
STAR = [("star", "star", 0, 27, 7.5)]
DECALS = {
    11: [("bar", "body", -8, 8, r0, r1) for r0, r1 in ((26, 92), (118, 134), (160, 182), (208, 238))],
    19: [("bar", "stripe", -3.6, 3.6, 5, 29), ("disc", "stripe", 0, 65, 11), ("bar", "stripe", -5.5, 5.5, 97, 121)],
    22: STAR, 30: STAR,
    34: [("life", "cross", "hood", 127.5, 17.5), ("belt", "belt", .445, .475, 30, 176)],
    49: [("bar", "stripe", -4.5, 4.5, 14, 35), ("bar", "stripe", -4.5, 4.5, 59, 93), ("bar", "stripe", -4.5, 4.5, 102, 121)],
    51: TAXI((49, 58), (80, 108)) + [("band", "black", "white", .515, .575, 32, 104)],
    56: TAXI((37, 46), (71, 100)) + [("band", "black", "white", .42, .47, 16, 118)],
    71: [("bar", "stripe", s * 6.5, s * 13.5, r0, r1) for s in (1, -1) for r0, r1 in ((18, 57), (73, 107))],
    83: [("bar", "stripe", -5, 5, 26, 41), ("bar", "stripe", -6.5, 6.5, 58, 91), ("bar", "stripe", -5, 5, 108, 121)],
    86: [("bar", "strip", -8, 8, r0, r1) for r0, r1 in ((52, 72), (96, 134), (158, 182))],
}


class Layer(object):
    def __init__(self, car):
        self.car, self.cx = car, car.st["cx"]
        self.z = car.st["z"]

    def lay(self, colour, xz, lift=LIFT):
        """A lattice of (x, z) dropped onto the car from above."""
        q = np.array([[self.car.hull.top_y(x, z) for x, z in row] for row in xz])
        self._put("car_paint", colour, q[:, :, 0] + q[:, :, 1] * lift, q[:, :, 1])

    def _put(self, mat, colour, g, nrm):
        """The marking shines as the panel under it: `nrm` are the hull's own normals."""
        uv = self.car.sheet(colour, g.reshape(-1, 3)).reshape(g.shape[0], g.shape[1], 2)
        self.car.m.grid(mat, g, unit(nrm), uv=uv)

    def bar(self, colour, x0, x1, r0, r1):
        rows = np.linspace(r0, r1, max(int((r1 - r0) / 2), 2))
        self.lay(colour, [[(x * self.cx, self.z(r)) for x in np.linspace(x0, x1, 7)] for r in rows])

    def disc(self, colour, x, r, rad):
        c = np.array([x * self.cx, self.z(r)])
        t = np.linspace(0, 2 * np.pi, 33)
        self.lay(colour, [[c + rad * self.cx * q * np.array([np.cos(a), np.sin(a)]) for a in t] for q in (1e-3, .35, .7, 1)])

    def star(self, colour, x, r, rad):
        c = np.array([x * self.cx, self.z(r)])
        t = np.arange(11) * np.pi / 5
        k = np.where(np.arange(11) % 2, .40, 1.0) * rad * self.cx
        self.lay(colour, [[c + q * k[i] * np.array([np.sin(t[i]), -np.cos(t[i])]) for i in range(11)] for q in (1e-3, .5, 1)])

    def check(self, one, two, r0, r1, cols):
        size = 3.0 * self.cx
        z0, z1 = self.z(r0), self.z(r1)
        n = max(int(round((z1 - z0) / size)), 2)
        zs = np.linspace(z0, z1, n + 1)
        for i in range(n):
            for j in range(cols):
                x0 = (j - cols / 2) * size
                self.lay(one if (i + j) % 2 else two, [[(x, z) for x in np.linspace(x0, x0 + size, 3)] for z in np.linspace(zs[i], zs[i + 1], 3)])

    def life(self, red, cream, r, rad):
        """The star of life: six arms round a hexagon - no two of them share a face - and the serpent on it."""
        px, z0 = self.cx, self.z(r)
        w, a, R = 4.6 * px, 4.6 * px * 3 ** .5, rad * px
        for k in range(6):
            t = np.pi / 3 * k
            d, s = np.array([np.sin(t), np.cos(t)]), np.array([np.cos(t), -np.sin(t)])
            at = lambda q: (q[0], z0 + q[1])
            self.lay(red, [[at(d * f + s * (w * q)) for q in (-1, 0, 1)] for f in np.linspace(a, R, 4)])
            self.lay(red, [[at(d * (a * f) + s * (w * q * f)) for q in (-1, 0, 1)] for f in (1e-3, .5, 1)])
        self.lay(cream, [[(np.sin(q * 7) * 1.6 * px + b * px, z0 + q * R * .78) for b in (-1.1, 1.1)] for q in np.linspace(-1, 1, 25)], .0030)

    def _side(self, colour, y0, y1, za, zb):
        H = self.car.st["H"]
        for s in (1, -1):
            q = np.array([[self.car.hull.side(s, y * H, z) for y in (y0, (y0 + y1) / 2, y1)] for z in (za, (za + zb) / 2, zb)])
            g = q[:, :, 0] + q[:, :, 1] * LIFT
            c = g.mean((0, 1))
            d = self.car.door_at(c)
            self._put("car_paint_door_%d" % d["index"] if d else "car_paint", colour, g, q[:, :, 1])

    def belt(self, colour, y0, y1, r0, r1):
        """A line along the flank, broken where a door's edge is."""
        zs = np.linspace(self.z(r0), self.z(r1), 40)
        cuts = [q for d in self.car.doors for q in (d["z0"], d["z1"])]
        for a, b in zip(zs[:-1], zs[1:]):
            if not any(a - .003 < q < b + .003 for q in cuts):
                self._side(colour, y0, y1, a, b)

    def band(self, one, two, y0, y1, r0, r1):
        """Two rows of squares along the flank."""
        size = (y1 - y0) / 2 * self.car.st["H"]
        z0, z1 = self.z(r0), self.z(r1)
        zs = np.linspace(z0, z1, int((z1 - z0) / size) + 1)
        cuts = [q for d in self.car.doors for q in (d["z0"], d["z1"])]
        ym = (y0 + y1) / 2
        for i, (a, b) in enumerate(zip(zs[:-1], zs[1:])):
            if any(a - .002 < q < b + .002 for q in cuts):
                continue
            self._side(one if i % 2 else two, y0, ym, a, b)
            self._side(two if i % 2 else one, ym, y1, a, b)


def add(car):
    if car.st.get("wreck"):
        return
    layer = Layer(car)
    for kind, *rest in DECALS.get(car.spec["car"], ()):
        getattr(layer, kind)(*rest)
