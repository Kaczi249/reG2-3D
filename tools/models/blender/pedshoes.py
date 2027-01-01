"""The shoes of a pedestrian: a low lace-up shoe, a laced ankle boot, and the sole they share (build_ped.py draws one of the two).

Turn 1205. The shoes used to be a stack of horizontal ovals, and looked it: a block under the ankle, as wide at the arch as at the
ball, on a flat slab. They are now made the way a shoe is: over a last. Its plan is a footprint (narrow at the heel and the waist,
widest at the ball, the toe towards the other foot), and from every point of that plan a line runs up the wall of the shoe and over
the instep to the collar. `Last.at(t, v)` is the surface: t goes round the plan from the back of the heel by the outer side, v from
the sole (0) to the collar (1) and on up the boot's shaft. Everything sewn on (toe cap, heel counter, facings, laces, seams) is laid
on that surface, so nothing floats and nothing sinks.

Lengths are cells before the build's girth. Local axes: X away from the other foot, h above the ground, Z forward.
"""
import math

from mathutils import Vector

SIDES = 36
# The footprint, where the upper meets the sole: (X, Z), from the back of the heel round by the outer side.
PLAN = ((0.0000, -0.0185), (0.0062, -0.0170), (0.0099, -0.0122), (0.0109, -0.0040), (0.0111, 0.0060), (0.0126, 0.0170),
        (0.0141, 0.0275), (0.0125, 0.0382), (0.0078, 0.0465), (-0.0012, 0.0497), (-0.0086, 0.0470), (-0.0122, 0.0392),
        (-0.0133, 0.0290), (-0.0114, 0.0175), (-0.0094, 0.0070), (-0.0100, -0.0040), (-0.0095, -0.0122), (-0.0060, -0.0170))
TOE = 9.0 / len(PLAN)
# The way up at the toe: (v, how far towards the collar, height)
VAMP = ((0.00, 0.000, 0.0054), (0.10, 0.006, 0.0082), (0.20, 0.045, 0.0112), (0.30, 0.120, 0.0131), (0.42, 0.240, 0.0146),
        (0.58, 0.440, 0.0180), (0.74, 0.650, 0.0228), (0.88, 0.850, 0.0284), (1.00, 1.000, 0.0335))


def smooth(a, b, x):
    x = max(0.0, min(1.0, (x - a) / (b - a)))
    return x * x * (3.0 - 2.0 * x)


def spline(points, t):
    """Catmull-Rom round a closed ring of points, t from 0 to 1."""
    n = len(points)
    i, f = divmod((t % 1.0) * n, 1.0)
    i = int(i)
    p = [points[(i + k) % n] for k in (-1, 0, 1, 2)]
    return tuple(0.5 * (2.0 * p[1][a] + (p[2][a] - p[0][a]) * f + (2.0 * p[0][a] - 5.0 * p[1][a] + 4.0 * p[2][a] - p[3][a]) * f * f +
                        (3.0 * p[1][a] - p[0][a] - 3.0 * p[2][a] + p[3][a]) * f ** 3) for a in (0, 1))


def along(table, x):
    """A column of (x, a, b) rows at x, eased between them without overshoot."""
    if x <= table[0][0]:
        return table[0][1:]
    for i in range(len(table) - 1):
        r, s = table[i], table[i + 1]
        if x <= s[0]:
            d = s[0] - r[0]
            f = (x - r[0]) / d
            q, u = table[max(0, i - 1)], table[min(len(table) - 1, i + 2)]
            out = []
            for c in range(1, len(r)):
                m0 = (s[c] - q[c]) / (s[0] - q[0]) * d
                m1 = (u[c] - r[c]) / (u[0] - r[0]) * d
                out.append((2 * f ** 3 - 3 * f * f + 1) * r[c] + (f ** 3 - 2 * f * f + f) * m0 + (3 * f * f - 2 * f ** 3) * s[c] +
                           (f ** 3 - f * f) * m1)
            return tuple(out)
    return table[-1][1:]


def sole_top(z):
    """Where the upper sits on the sole: a little higher at the heel, and the toe is sprung off the ground."""
    return 0.0050 + 0.0014 * (1.0 - smooth(-0.002, 0.020, z)) + 0.0024 * smooth(0.030, 0.056, z)


def sole_under(z):
    """The underside of the slab: clear of the ground at the waist, on it at the ball, up again at the toe."""
    return 0.0011 + 0.0021 * (1.0 - smooth(0.003, 0.016, z)) + 0.0034 * smooth(0.032, 0.058, z)


class Last:
    def __init__(self, collar, dip, top=1.0):
        self.collar = collar        # half width, half length, middle
        self.dip = dip              # how far the top line is cut down at the sides
        self.top = top

    def at(self, t, v):
        x, z = spline(PLAN, t)
        w = smooth(-0.006, 0.030, z)
        toward, height = along(VAMP, min(v, 1.0))
        u = min(v, 1.0)
        back = 0.0054 + 0.0281 * u
        m = (1.0 - w) * smooth(0.0, 1.0, u) + w * toward
        h = (1.0 - w) * back + w * height
        h += (sole_top(z) - 0.0054) * (1.0 - u) ** 2
        a = math.atan2(x / 0.0135, (z - 0.0155) / 0.0340)
        half, length, middle = self.collar
        cx, cz = half * math.sin(a), middle + length * math.cos(a)
        px, pz = x + (cx - x) * m, z + (cz - z) * m
        # the heel is a cup: fullest a third of the way up, drawn in over it
        heel = 1.0 - smooth(-0.019, -0.006, z)
        pz -= heel * 0.0012 * math.sin(math.pi * min(1.0, u * 1.25)) * (1.0 if u < 0.8 else 0.0)
        side = abs(math.sin(a)) ** 3
        # the ankle bones
        px += math.copysign(0.0007, x) * side * math.exp(-((v - 0.95) / 0.22) ** 2) * (1.0 if abs(x) > 1e-5 else 0.0)
        h -= self.dip * side * smooth(0.55, 1.0, u)
        if v > 1.0:
            up = v - 1.0
            h += up * 0.0300
            k = 1.0 - 0.05 * smooth(0.0, 0.25, up) + 0.06 * smooth(0.25, 0.60, up)
            px, pz = px * k, middle + (pz - middle) * k
        return Vector((px, h, pz))

    def normal(self, t, v):
        e = 0.004
        d = (self.at(t + e, v) - self.at(t - e, v)).cross(self.at(t, min(self.top, v + e)) - self.at(t, max(0.0, v - e)))
        p = self.at(t, v)
        out = Vector((p.x, 0.35 * (p.y - 0.004), p.z - min(0.030, max(-0.002, p.z * 0.75))))
        d = d.normalized() if d.length > 1e-12 else out.normalized()
        return d if d.dot(out) > 0.0 else -d

    def over(self, t, v, lift):
        return self.at(t, v) + self.normal(t, v) * lift

    def across(self, x, v):
        """The t at which the front of the shoe is x off its middle line, at v."""
        mid = self.at(TOE, v).x
        lo, hi = (TOE - 0.34, TOE) if x > 0.0 else (TOE, TOE + 0.34)       # the outer side comes first
        for _ in range(26):
            m = 0.5 * (lo + hi)
            if (self.at(m, v).x - mid > x) == (x > 0.0):
                lo, hi = (m, hi) if x > 0.0 else (lo, m)
            else:
                lo, hi = (lo, m) if x > 0.0 else (m, hi)
        return 0.5 * (lo + hi)


class Cobbler:
    """One foot. `place(local point)` gives the game's point, `vert(point)` a skinned vertex, `face(vertices, material, outward)` a face,
    `tint(vertices, shade)` the shade laid on by hand, `thread(faces)` marks what throws no baked shade."""

    def __init__(self, place, vert, face, tint, thread):
        self.place, self._vert, self._face, self.tint, self.thread = place, vert, face, tint, thread
        self.zero = place(Vector((0.0, 0.0, 0.0)))

    def vert(self, q):
        return self._vert(self.place(q))

    def face(self, vs, material, out):
        vs = [v for i, v in enumerate(vs) if v not in vs[:i]]
        if len(vs) > 2:
            return self._face(vs, material, self.place(out) - self.zero)
        return None

    def grid(self, rows, material, out, closed=False):
        """`rows` of points; `out(i, k)` the way the face between row i and i + 1 looks."""
        vs = [[self.vert(q) for q in row] for row in rows]
        faces = []
        for i in range(len(rows) - 1):
            n = len(rows[i])
            for k in range(n if closed else n - 1):
                j = (k + 1) % n
                faces.append(self.face([vs[i][k], vs[i][j], vs[i + 1][j], vs[i + 1][k]], material, out(i, k)))
        return vs, faces

    def fan(self, ring, material, out):
        c = sum(ring, Vector((0.0, 0.0, 0.0))) / len(ring)
        cv, vs = self.vert(c), [self.vert(q) for q in ring]
        for k in range(len(vs)):
            self.face([cv, vs[k], vs[(k + 1) % len(vs)]], material, out)

    def cord(self, points, radius, material, shade=None, sides=4, ends=False):
        rows, mids = [], [Vector(p) for p in points]
        u = None
        for i, p in enumerate(mids):
            d = (mids[min(i + 1, len(mids) - 1)] - mids[max(i - 1, 0)]).normalized()
            if u is None:
                u = d.cross(Vector((0.0, 1.0, 0.0)) if abs(d.y) < 0.9 else Vector((1.0, 0.0, 0.0)))
            u = (u - d * u.dot(d)).normalized()
            w = d.cross(u)
            rows.append([p + (u * math.cos(2 * math.pi * k / sides) + w * math.sin(2 * math.pi * k / sides)) * radius for k in range(sides)])
        vs, faces = self.grid(rows, material, lambda i, k: rows[i][k] + rows[i][(k + 1) % sides] - mids[i] * 2.0, closed=True)
        if ends:
            self.fan(rows[0], material, mids[0] - mids[1])
            self.fan(rows[-1], material, mids[-1] - mids[-2])
        if shade is not None:
            self.tint([v for row in vs for v in row], shade)
        self.thread([f for f in faces if f is not None])

    def patch(self, last, where, cols, rows, thick, material, seam=True):
        """A piece of leather sewn on: `where(a, b)` gives its (t, v), a and b from 0 to 1. Its edge is turned down into the shoe."""
        grid = []
        for j in range(-1, rows + 2):
            line = []
            for i in range(-1, cols + 2):
                rim = i in (-1, cols + 1) or j in (-1, rows + 1)
                t, v = where(max(0, min(cols, i)) / cols, max(0, min(rows, j)) / rows)
                line.append(last.over(t, v, -0.0004 if rim else thick))
            grid.append(line)

        def out(j, i):
            t, v = where(max(0.0, min(1.0, (i - 0.5) / cols)), max(0.0, min(1.0, (j - 0.5) / rows)))
            n = last.normal(t, v)
            mid = last.at(*where(0.5, 0.5))
            here = (grid[j][i] + grid[j + 1][i + 1]) * 0.5
            edge = i in (0, cols + 1) or j in (0, rows + 1)
            return n * 0.3 + (here - mid).normalized() if edge else n
        self.grid(grid, material, out)

    def stitch(self, last, line, lift, material):
        self.cord([last.over(t, v, lift) for t, v in line], 0.00030, material, 0.66, sides=3, ends=False)

    def upper(self, last, material, rings, mouth):
        ts = [k / SIDES for k in range(SIDES)]
        rows = [[last.at(t, v) for t in ts] for v in rings]
        self.grid(rows, material, lambda i, k: last.normal(ts[k] + 0.5 / SIDES, 0.5 * (rings[i] + rings[i + 1])), closed=True)
        # the padded edge, and the lining that closes round the leg
        half, length, middle = last.collar
        edge = rows[-1]
        roll = [edge]
        for shrink, rise in ((0.985, 0.0008), (0.92, 0.0012), (0.84, 0.0007), (mouth, 0.0002)):
            roll.append([Vector((q.x * shrink, q.y + rise, middle + (q.z - middle) * shrink)) for q in edge])
        centre = Vector((0.0, 0.0, middle))
        self.grid(roll, material, lambda i, k: Vector((0.0, 1.0, 0.0)) if i else
                  (Vector((edge[k].x, 0.0, edge[k].z)) - centre).normalized() + Vector((0.0, 1.0, 0.0)), closed=True)
        self.fan(roll[-1], material, Vector((0.0, 1.0, 0.0)))

    def trim(self, last, material, throat, boot):
        """What both shoes have: toe cap, heel counter, the facings the laces run through, the laces."""
        def cap(a, b):
            s = 2.0 * a - 1.0
            return TOE + s * 0.215, b * (0.40 if boot else 0.36) * (1.0 - 0.80 * abs(s) ** 2.6) + 0.004
        self.patch(last, cap, 14, 4, 0.00055, material)
        self.stitch(last, [cap(0.05 + 0.90 * i / 14.0, 0.90) for i in range(15)], 0.00062, material)

        def counter(a, b):
            s = 2.0 * a - 1.0
            return s * 0.215, b * (0.60 - 0.22 * abs(s) ** 2.0) + 0.004
        self.patch(last, counter, 10, 4, 0.00050, material)
        self.stitch(last, [counter(0.04 + 0.92 * i / 10.0, 0.91) for i in range(11)], 0.00057, material)
        # the strip up the back seam
        back = 1.10 if boot else 0.98
        self.patch(last, lambda a, b: ((a - 0.5) * 0.075, 0.45 + (back - 0.45) * b), 2, 3, 0.00075, material)

        v0, v1 = throat
        for s in (1.0, -1.0):
            def facing(a, b, s=s):
                v = v0 + (v1 - v0) * b
                return last.across(s * (0.0026 + 0.0012 * b + 0.0052 * a), v - 0.05 * a * (1.0 - b)), v
            self.patch(last, facing, 2, 8 if boot else 5, 0.00070, material)
            self.stitch(last, [facing(0.86, 0.03 + 0.94 * i / 7.0) for i in range(8)], 0.00076, material)

        count = 7 if boot else 5
        def eyelet(i, s, lift=0.0011):
            b = 0.06 + 0.86 * i / (count - 1)
            v = v0 + (v1 - v0) * b
            return last.over(last.across(s * (0.0046 + 0.0012 * b), v), v, lift)

        def middle(i, lift=0.0013):
            v = v0 + (v1 - v0) * (0.06 + 0.86 * i / (count - 1))
            return last.over(TOE, v, lift)
        lace = 1.45
        for i in range(count):
            for s in (1.0, -1.0):
                e = eyelet(i, s, 0.0006)
                n = (eyelet(i, s, 0.0016) - e).normalized()
                self.cord([e, e + n * 0.0007], 0.00095, material, 0.55, sides=6, ends=True)
            if i + 1 < count:
                for s, up in ((1.0, 0.0), (-1.0, 0.0005)):
                    a, b = eyelet(i, s), eyelet(i + 1, -s)
                    c = middle(i + 0.5, 0.0013 + up)
                    self.cord([a, c, b], 0.00058, material, lace)
        self.cord([eyelet(0, 1.0), middle(0), eyelet(0, -1.0)], 0.00058, material, lace)
        # the bow: a knot, two loops and two ends lying on the instep
        knot = middle(count - 1, 0.0019)
        ahead = (middle(count - 2, 0.0019) - knot).normalized()
        out = (middle(count - 1, 0.0029) - knot).normalized()
        wide = ahead.cross(out).normalized()
        self.cord([eyelet(count - 1, 1.0), knot, eyelet(count - 1, -1.0)], 0.00058, material, lace)
        self.cord([knot - wide * 0.0011, knot + wide * 0.0011], 0.00105, material, lace, sides=6, ends=True)
        for s in (1.0, -1.0):
            path = ((0.0, 0.0, 0.0), (0.0026, 0.0000, 0.0005), (0.0054, 0.0014, 0.0001), (0.0066, 0.0034, -0.0010), (0.0052, 0.0042, -0.0008),
                    (0.0026, 0.0026, 0.0001), (0.0, 0.0006, 0.0003))
            self.cord([knot + wide * (s * a) + ahead * b + out * c for a, b, c in path], 0.00055, material, lace)
            path = ((0.0, 0.0003, 0.0), (0.0016, 0.0032, 0.0002), (0.0030, 0.0068, -0.0004))
            self.cord([knot + wide * (s * a) + ahead * b + out * c for a, b, c in path], 0.00050, material, lace)

    def outline(self, t, grow):
        x, z = spline(PLAN, t)
        e = 0.004
        (x0, z0), (x1, z1) = spline(PLAN, t - e), spline(PLAN, t + e)
        d = math.hypot(x1 - x0, z1 - z0)
        return x + (z1 - z0) / d * grow, z - (x1 - x0) / d * grow

    def sole(self, material):
        n = SIDES
        ts = [k / n for k in range(n)]

        def ring(grow, height):
            row = []
            for t in ts:
                x, z = self.outline(t, grow)
                row.append(Vector((x, height(z), z)))
            return row
        # the slab: its rounded lower edge, a groove between the outsole and the welt, the welt the upper is sewn to
        part = lambda f: (lambda z: sole_under(z) + (sole_top(z) + 0.0004 - sole_under(z)) * f)
        shape = ((0.0000, 0.00), (0.0012, 0.13), (0.0014, 0.52), (0.0006, 0.59), (0.0016, 0.66), (0.0016, 0.93), (0.0011, 1.0),
                 (-0.0006, 1.0))
        rows = [ring(grow, part(f)) for grow, f in shape]
        up = Vector((0.0, 1.0, 0.0))

        def out(i, k):
            x0, z0 = self.outline(ts[k] + 0.5 / n, 0.0)
            x1, z1 = self.outline(ts[k] + 0.5 / n, 1.0)
            side = Vector((x1 - x0, 0.0, z1 - z0))
            return side - up if i == 0 else (up if i == len(shape) - 2 else (up * 0.5 + side if i == len(shape) - 3 else side))
        vs, _ = self.grid(rows, material, out, closed=True)
        self.tint(vs[3], 0.45)
        under = vs[0]
        for k in range(n // 2):
            a, b, c, d = under[k], under[k + 1], under[(n - k - 1) % n], under[(n - k) % n]
            self.face([a, b, c, d], material, -up)
        # the heel: a block of its own, its breast cut straight, two lifts
        front = 0.0020
        edge = [self.outline(k / 40.0, 0.0012) for k in range(-11, 12)]
        edge = [q for q in edge if q[1] < front - 0.0004]
        edge = [(edge[0][0], front)] + edge + [(edge[-1][0], front)]
        mid = (0.0, -0.008)
        rows = []
        for h, k in ((0.0010, 0.95), (0.0014, 0.985), (0.0022, 0.985), (0.0024, 0.96), (0.0027, 0.99), (0.0036, 1.0)):
            rows.append([Vector((mid[0] + (x - mid[0]) * k, h, mid[1] + (z - mid[1]) * k)) for x, z in edge])
        self.grid(rows, material, lambda i, k: Vector((rows[i][k].x + rows[i][(k + 1) % len(edge)].x, 0.0,
                                                       rows[i][k].z + rows[i][(k + 1) % len(edge)].z - 2.0 * mid[1])), closed=True)
        self.fan(rows[0], material, -up)
        # the tread: bars across the ball and the heel, standing on the ground
        bars = [(0.0150 + 0.0046 * i, 0.0015, 0.0010) for i in range(7)] + [(-0.0148 + 0.0052 * i, 0.0017, -0.0002) for i in range(4)]
        for z, half, grow in bars:
            xs = [q[0] for q in (self.outline(k / 180.0, grow) for k in range(180)) if abs(q[1] - z) < 0.0016]
            right, left = [x for x in xs if x > 0.0], [x for x in xs if x < 0.0]
            lo, hi = max(left) * 0.97, min(right) * 0.97        # the narrower end of the bar's own width
            base = (lambda q: sole_under(q)) if z > 0.004 else (lambda q: 0.0011)
            low, high = [], []
            for i in range(3):
                x = lo + (hi - lo) * i / 2.0
                bow = 0.0016 * (1.0 - (abs(i - 1)) ** 2) if z > 0.004 else 0.0
                for store, drop, wide in ((low, 0.0010, 0.72), (high, -0.0003, 1.0)):
                    store.append([Vector((x, base(z) - drop, z + bow + s * half * wide)) for s in (1.0, -1.0)])
            strips = [[h[0] for h in high], [l[0] for l in low], [l[1] for l in low], [h[1] for h in high]]
            ways = (Vector((0.0, -0.3, 1.0)), -up, Vector((0.0, -0.3, -1.0)))
            self.grid(strips, material, lambda i, k: ways[i])
            for e, s in ((0, -1.0), (2, 1.0)):
                self.face([self.vert(q) for q in (high[e][0], low[e][0], low[e][1], high[e][1])], material, Vector((s, 0.0, 0.0)))


LOW = Last((0.0140, 0.0158, -0.0004), 0.0022)
BOOT = Last((0.0140, 0.0156, -0.0004), 0.0, top=1.56)


def build(cobbler, low, boot, sole):
    """The two shoes and their sole for one foot, in the three materials."""
    wall = [0.0, 0.08, 0.15, 0.22, 0.31, 0.42, 0.56, 0.71, 0.86, 1.0]
    cobbler.upper(LOW, low, wall, 0.70)
    cobbler.trim(LOW, low, (0.50, 0.97), False)
    cobbler.upper(BOOT, boot, wall + [1.10, 1.25, 1.41, 1.56], 0.74)
    cobbler.trim(BOOT, boot, (0.50, 1.50), True)
    cobbler.sole(sole)
