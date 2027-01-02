"""What only some cars carry: light bars, taxi signs, scoops, louvres, fins, wings, bare engines, a gun."""
import numpy as np

import parts as P
from core import circle, lathe, rounded_box, rrect, smoothstep, sweep, unit
from hull import TOP

UP = np.array([0, 1.0, 0])


def grid_on(car, x0, half, z0, z1, nz, nx, lift=0.0, ends=0.0):
    """A lattice lying on the body, rows front to rear, columns across, in points and normals."""
    zs, us = np.linspace(z0, z1, nz + 1), np.linspace(-1, 1, nx + 1)
    pts, nrm = np.zeros((nz + 1, nx + 1, 3)), np.zeros((nz + 1, nx + 1, 3))
    for i, z in enumerate(zs):
        for j, u in enumerate(us):
            p, n = car.hull.top_y(x0 + u * half, z)
            pts[i, j], nrm[i, j] = p + n * lift, n
    return pts, nrm


def blister(car, x0, half, z0, z1, height, open_front=True):
    """A scoop pressed out of the bonnet: its mouth at z0, fading into the panel at z1."""
    pts, nrm = grid_on(car, x0, half, z0, z1, 7, 8)
    u, v = np.linspace(0, 1, 8)[:, None], np.linspace(-1, 1, 9)[None]
    rise = height * (1 - np.abs(v) ** 4) * ((1 - u ** 2) if open_front else np.sin(np.pi * u))
    top = pts + UP * (rise - .0005)[..., None]
    car.m.grid("car_paint", top, uv=car.sheet("plan", top.reshape(-1, 3)).reshape(8, 9, 2), flip=_down(top))
    if open_front:
        face = np.stack([pts[0] - UP * .002, top[0] - UP * .0008], 0)
        car.m.grid("car_trim", face, np.broadcast_to((0, 0, -1.0), face.shape))
        sweep(car.m, "car_chrome", top[0], (0, 0, -1), circle(.0016, 5))


def dome(car, x0, half, z0, z1, height):
    """A long closed bulge pressed in the bonnet: level along the middle, run out at both ends."""
    pts, nrm = grid_on(car, x0, half, z0, z1, 14, 10)
    u, v = np.linspace(0, 1, 15)[:, None], np.linspace(-1, 1, 11)[None]
    rise = height * (1 - np.abs(v) ** 3.2) * (1 - np.abs(2 * u - 1) ** 7)
    top = pts + UP * (rise - .0005)[..., None]
    car.m.grid("car_paint", top, uv=car.sheet("hood", top.reshape(-1, 3)).reshape(15, 11, 2), flip=_down(top))


def roof_panel(car, half, z0, z1, height, x0=0, role="roof", r=.011):
    """A field of the roof (or the bonnet), pressed up by a step: level on top, its four edges short and round."""
    pts, _ = grid_on(car, x0, half, z0, z1, 40, 40)
    k = np.array([0, 1, 2, 3, 5, 9, 14, 20, 26, 31, 35, 37, 38, 39, 40])
    pts = pts[k][:, k]
    edge = lambda x: smoothstep(0, r, x)
    rise = height * edge(half - np.abs(pts[..., 0] - x0)) * edge(np.minimum(pts[..., 2] - pts[:1, :, 2], pts[-1:, :, 2] - pts[..., 2]))
    top = pts + UP * (rise - .0008)[..., None]
    car.m.grid("car_paint", top, uv=car.sheet(role, top.reshape(-1, 3)).reshape(len(k), len(k), 2), flip=_down(top))


def roof_lamps(car, x, z, up, r=.0085):
    """Two small lamps on the front of the roof, `up` above its sheet, looking ahead and a little up."""
    for s in (1, -1):
        p, _ = car.hull.top_y(s * x, z)
        had = car.m.counts()
        P.lamp(car.m, p + UP * (up + r * .75), unit(P.FWD + UP * .45), r, shell="car_chrome", depth=.6)
        car.m.whole(had)


def nose_badge(car, share):
    """A round badge between the two halves of a grille, at `share` of the height."""
    hit = car.hull.front(0, share * car.st["H"])
    if hit is None:
        return
    p, n = hit[0], unit(hit[1] + np.array([0, 0, -1.0]))
    lathe(car.m, "car_chrome", p, n, [(.0165, -.004), (.0165, .0040), (.0135, .0062), (.0120, .0046)], 18, crease=(1, 2))
    lathe(car.m, "car_trim", p, n, [(.0122, .0044), (.0004, .0048)], 18)
    side = unit(np.cross(UP, n))
    up = np.cross(n, side)
    for a, b in (((-.0085, .0048), (-.0040, -.0048)), ((-.0040, -.0048), (.0, .0048)), ((.0, .0048), (.0040, -.0048)), ((.0040, -.0048), (.0085, .0048))):
        sweep(car.m, "car_chrome", [p + n * .0056 + side * q[0] + up * q[1] for q in (a, b)], n, circle(.0012, 4))


# The strokes of the letters in the name under the Z, on a field one wide and one high.
LETTERS = {"Z": [[(0, 1), (1, 1), (0, 0), (1, 0)]], "A": [[(0, 0), (.5, 1), (1, 0)], [(.2, .38), (.8, .38)]], "I": [[(.5, 0), (.5, 1)]],
           "B": [[(0, 0), (0, 1), (.8, .9), (.8, .6), (0, .52), (1, .4), (1, .1), (0, 0)]], "T": [[(0, 1), (1, 1)], [(.5, 1), (.5, 0)]],
           "S": [[(1, .9), (.2, 1), (0, .75), (1, .3), (.8, 0), (0, .1)]], "U": [[(0, 1), (0, .15), (.5, 0), (1, .15), (1, 1)]]}
GOLD = "car_chrome_gold"


def mascot_z(car):
    """The Zaibatsu's Z in gold over a bar with the name, on a stand on the head of the radiator (the official render)."""
    m = car.m
    m.tints[GOLD] = (.83, .60, .20)
    p = car.shell_top
    lathe(m, "car_chrome", p, UP, [(.0075, -.004), (.0070, .0030), (.0032, .0052), (.0028, .0120)], 12, crease=(1,))
    bar = p + UP * .0150
    w, h, d = .0400, .0076, .0066
    rounded_box(m, "car_trim", bar, (w, h, d), .0010)
    step = (w - .004) / 8
    for side in (-1, 1):                    # read from ahead of the car, and from the seat
        for k, letter in enumerate("ZAIBATSU"):
            for line in LETTERS[letter]:
                q = [bar + np.array([side * (-w / 2 + .002 + (k + .14 + .72 * x) * step), (y - .5) * h * .62, side * d / 2]) for x, y in line]
                sweep(m, GOLD, q, (0, 0, side), circle(.00042, 4))
    for s in (-1, 1):
        rounded_box(m, GOLD, bar + UP * s * h * .5, (w + .0010, .0012, d + .0010), .0004)
    # The letter itself: two bars and the stroke between them, one thickness.
    c, a, b, t = bar + UP * .0215, .0190, .0150, .0080
    o = np.array([(-a, b), (a, b), (a, b - t * .9), (-a + t * 1.45, -b + t), (a, -b + t), (a, -b), (-a, -b), (-a, -b + t * .9), (a - t * 1.45, b - t), (-a, b - t)])
    o[:, 0] *= -1                           # the nose looks to -z: seen from ahead, +x is on the left
    f = .0050
    turn = np.sign(np.sum(o[:, 0] * np.roll(o[:, 1], -1) - np.roll(o[:, 0], -1) * o[:, 1]))
    inner = o * (1 - .0016 / np.array([a, b]))
    for s in (-1, 1):
        v = np.array([c + np.array([x, y, s * f]) for x, y in inner])
        for tri in ((0, 1, 2), (0, 2, 8), (0, 8, 9), (2, 3, 8), (3, 7, 8), (3, 6, 7), (3, 4, 6), (4, 5, 6)):
            m.tris(GOLD, v[list(tri)], np.tile([0, 0, float(s)], (3, 1)))
    for i in range(len(o)):
        j = (i + 1) % len(o)
        e = o[j] - o[i]
        n = unit(np.array([e[1], -e[0], 0.0])) * turn
        rows = [(inner, -f), (o, -f + .0016), (o, f - .0016), (inner, f)]
        g = np.array([[c + np.array([*r[i], z]), c + np.array([*r[j], z])] for r, z in rows])
        nz = (-.7, 0, 0, .7)
        m.grid(GOLD, g, np.array([[unit(n + np.array([0, 0, k]))] * 2 for k in nz]))


def _down(g):
    f = np.cross(g[1, 0] - g[0, 0], g[0, 1] - g[0, 0])
    return f[1] < 0 if abs(f[1]) > 1e-12 else np.cross(g[-1, 0] - g[0, 0], g[0, -1] - g[0, 0])[1] < 0


def slats(car, x0, half, z0, z1, count, height=.007, base="car_trim", mat="car_paint", taper=0.0, role="plan"):
    """Louvres: a dark panel with raised blades across it, each open to the rear."""
    m = car.m
    # As many rows as the panel's length asks for: over a bend (the Miara's roof into its tail) three let the paint through.
    rows = max(3, count // 2, int(np.ceil((z1 - z0) / .02)))
    pts, nrm = grid_on(car, x0, half, z0, z1, rows, 8 if rows > 4 else 4, .0012)
    m.grid(base, pts, nrm)
    d = (z1 - z0) / count
    for k in range(count):
        z = z0 + (k + .5) * d
        w = half * (1 - taper * (k + .5) / count)
        rows = []
        for u in np.linspace(-1, 1, 7):
            p, n = car.hull.top_y(x0 + u * w, z)
            t = unit(np.cross(n, (1.0, 0, 0)) * [0, 1, 1])
            t = t if t[2] > 0 else -t
            rows.append([p - t * d * .42 + n * .001, p + t * d * .10 + n * height, p + t * d * .22 + n * height * .92])
        g = np.array(rows)
        uv = car.sheet(role, g.reshape(-1, 3)).reshape(7, 3, 2) if mat == "car_paint" else None
        m.grid(mat, g, uv=uv, flip=_down(g))


def outline_on(car, x0, half, z0, z1, mat="car_chrome", r=.0022):
    pts, nrm = grid_on(car, x0, half, z0, z1, 6, 4, .001)
    rim = np.concatenate([pts[0], pts[1:, -1], pts[-1, -2::-1], pts[-2:0:-1, 0]])
    n = np.concatenate([nrm[0], nrm[1:, -1], nrm[-1, -2::-1], nrm[-2:0:-1, 0]])
    sweep(car.m, mat, rim, unit(n), circle(r, 5), closed=True)


def fins(car, height):
    """Blades growing out of the rear wings."""
    st, h = car.st, car.hull
    z = np.linspace(st["zr"] + .02, h.ztl + st["tail_d"] * .2, 12)
    for s in (1, -1):
        g = []
        for k, a in enumerate(z):
            t = k / 11.0
            zq = min(a, h.ztl)
            x = float(h.W(zq)) - st["fend_round"] * .75
            y = float(h.F(zq))
            up = height * st["H"] * smoothstep(0, 1, t) * (1.0 if t < 1 else .9)
            w = .012
            g.append([(s * (x + w), y - .012, a), (s * (x + w * .55), y + up * .55, a), (s * (x + .0025), y + up, a + up * .10),
                      (s * (x - .0025), y + up, a + up * .10), (s * (x - w * .7), y + up * .5, a), (s * (x - w * 1.3), y - .012, a)])
        g = np.array(g)
        c = g.mean(1, keepdims=True)
        f = np.cross(g[6, 1] - g[5, 0], g[5, 1] - g[6, 0]) @ (g[5, 0] - c[5, 0]) < 0
        uv = car.sheet("panel", g.reshape(-1, 3), side=s).reshape(12, 6, 2)
        car.m.grid("car_paint", g, uv=uv, flip=f)
        car.m.poly("car_paint", g[-1], (0, 0, 1), uv[-1])
        sweep(car.m, "car_chrome", (g[:, 2] + g[:, 3]) / 2, (0, 1, 0), circle(.0022, 5))


def slot(car, x0, half, z0, z1, lip=.0042):
    """An opening let into a panel: a dark ground in a raised painted rim."""
    pts, nrm = grid_on(car, x0, half, z0, z1, 6, 10, .0022)
    car.m.grid("car_trim", pts, nrm)
    rim = np.concatenate([pts[0], pts[1:, -1], pts[-1, -2::-1], pts[-2:0:-1, 0]])
    n = np.concatenate([nrm[0], nrm[1:, -1], nrm[-1, -2::-1], nrm[-2:0:-1, 0]])
    had = len(car.m.parts.get("car_paint", ()))
    sweep(car.m, "car_paint", rim, unit(n), circle(lip, 6), closed=True)
    v = car.m.parts["car_paint"]
    for i in range(had, len(v)):
        p, q, _ = v[i]
        v[i] = (p, q, car.sheet("plan", p))


def roof_pods(car):
    """The SWAT van's cab: on either side a red light with a blue one behind it, on one dark foot."""
    st, h, m = car.st, car.hull, car.m
    for s in (1, -1):
        x = s * 9 * st["cx"]
        y = h.top_y(x, st["z"](56))[0][1]
        rounded_box(m, "car_trim", (x, y + .002, st["z"](56)), (10 * st["cx"], .014, 18.5 * st["cz"]), .004)
        for r, c in ((51.7, "red"), (60.3, "blue")):
            rounded_box(m, "car_beacon_" + c, (x, y + .018, st["z"](r)), (8 * st["cx"], .026, 7.6 * st["cz"]), .008)


def roof_domes(car):
    """Two polished domes in dark rings on a tractor's cab."""
    st, h, m = car.st, car.hull, car.m
    for s in (1, -1):
        p, _ = h.top_y(s * 13 * st["cx"], st["z"](53))
        r = 6.6 * st["cz"]
        lathe(m, "car_trim", p, UP, [(r * 1.10, -.014), (r * 1.10, .005), (r * .90, .007)], 20, crease=(1,))
        lathe(m, "car_chrome", p, UP, [(r * .92, .002), (r * .88, .012), (r * .66, .024), (r * .34, .031), (.0004, .033)], 20)


def roof_tanks(car):
    """Two long polished air cylinders lying along a tractor's roof."""
    st, h, m = car.st, car.hull, car.m
    a, b, r = st["z"](41), st["z"](65), 3.6 * st["cx"]
    for s in (1, -1):
        x = s * 19 * st["cx"]
        y = max(h.top_y(x, z)[0][1] for z in np.linspace(a + .02, b - .02, 7)) + r * .72
        ln = b - a
        lathe(m, "car_chrome", (x, y, a), (0, 0, 1), [(.0004, 0), (r * .55, .004), (r * .92, .014), (r, .026), (r, ln - .026), (r * .92, ln - .014), (r * .55, ln - .004), (.0004, ln)], 16)
        for t in (.25, .75):
            rounded_box(m, "car_trim", (x, y - r * .55, a + ln * t), (r * 2.15, r * 1.3, .012), .003)


def nostrils(car, r0, r1, c0, c1):
    """Two broad openings across the bonnet, rows and columns as the sprite has them."""
    st = car.st
    for s in (1, -1):
        slot(car, s * (c0 + c1) / 2 * st["cx"], (c1 - c0) / 2 * st["cx"], st["z"](r0), st["z"](r1))


def wing(car, r0, r1):
    st, h = car.st, car.hull
    z0, z1 = st["z"](r0), min(st["z"](r1), car.o.L / 2 - .002)
    half = car.o.W / 2 * .93
    y = float(h.C(min(z0, h.ztl))) + .045
    c, zc = (z1 - z0) / 2, (z0 + z1) / 2
    sec = [(c, .0012), (c * .4, .0052), (-c * .4, .0060), (-c, .0010), (-c, -.0010), (0, -.0030)]
    x = np.linspace(-half, half, 9)
    pts = np.stack([x, np.full(9, y), np.full(9, zc)], 1)
    ring = np.stack([pts + np.array([0, b + .003 * 0, a]) for a, b in sec], 1)
    ctr = ring.mean(1)
    f = np.cross(ring[1, 1] - ring[0, 0], ring[0, 1] - ring[1, 0]) @ (ring[0, 0] - ctr[0]) < 0
    uv = car.sheet("panel", ring.reshape(-1, 3), side=1).reshape(9, 6, 2)
    uv = np.concatenate([uv, uv[:, :1]], 1)
    car.m.grid("car_paint", np.concatenate([ring, ring[:, :1]], 1), uv=uv, flip=f)
    for s in (1, -1):
        rounded_box(car.m, "car_paint", (s * half, y, zc), (.006, .026, 2 * c), .0025, uv=car.sheet("panel", [(half, y, zc)], side=s)[0])
        a = np.array([s * half * .62, y - .002, zc])
        b, _ = h.top_y(s * half * .58, min(zc - .012, h.ztl - .01))
        sweep(car.m, "car_trim", [b - UP * .008, a], (0, 0, 1), rrect(.003, .010, .002, 1))


def engine(car, r0, r1, deck=None):
    """A bare vee engine standing in its bay."""
    st, h, m = car.st, car.hull, car.m
    z0, z1 = st["z"](r0), st["z"](r1)
    zc, L = (z0 + z1) / 2, abs(z1 - z0)
    w = min(L * .40, .075)
    slats_h, _ = grid_on(car, 0, w * 1.25, z0, z1, 16, 14, .0022)      # (as fine as the bonnet, or its swell comes through)
    m.grid("car_trim", slats_h, np.broadcast_to(UP, slats_h.shape))
    outline_on(car, 0, w * 1.25, z0, z1, r=.0026)
    y = float(max(h.C(min(max(z0, h.zn), h.ztl)), h.C(min(z1, h.ztl))))
    rounded_box(m, "car_trim", (0, y + .004, zc), (w * 1.1, .026, L * .78), .006)
    lean = np.radians(32)
    for s in (1, -1):
        c, q = np.cos(lean), np.sin(lean) * s
        R = np.array([[c, q, 0], [-q, c, 0], [0, 0, 1]])
        rounded_box(m, "car_chrome", (s * w * .52, y + .016, zc), (w * .42, .015, L * .70), .006, R)
        for k in np.linspace(-.28, .28, 4):
            a = np.array([s * w * .72, y + .008, zc + k * L])
            sweep(m, "car_chrome", [a, a + [s * w * .22, .004, .004], a + [s * w * .36, -.012, .012]], (0, 0, 1), circle(.0042, 6))
    lathe(m, "car_chrome", (0, y + .012, zc), UP, [(w * .30, 0), (w * .34, .008), (w * .34, .020), (w * .28, .025), (.0004, .026)], 16, crease=(1, 2))


def lightbar(car, z=None, half=None, colours=("beacon_red", "beacon_blue")):
    st, h, m = car.st, car.hull, car.m
    z = (st["zh"] * .55 + st["zr"] * .45) if z is None else z
    half = st["roof_w"] * .82 if half is None else half
    if st["roof_light"]:        # the game's own patch says where the siren is and how wide
        z, half = st["roof_light"][0], min(st["roof_light"][1], st["roof_w"] * .95)
    p, n = h.top_y(0, z)
    if st.get("siren_pods"):    # as the sprite draws it: four square lamps about a dark box, red left and blue right
        cx, cz = st["cx"], st["cz"]
        y = min(h.top_y(half * .72, z + d * cz)[0][1] for d in (-10, 0, 10))
        top = max(p[1], y) + .009
        rounded_box(m, "car_trim", (0, (y + top) / 2, z), (11 * cx, top - y + .010, 24 * cz), .005)
        rounded_box(m, "car_chrome", (0, top + .003, z), (4 * cx, .010, 20 * cz), .003)
        for s in (1, -1):
            rounded_box(m, "car_trim", (s * half * .52, y + .002, z), (half * .90, .014, 7 * cz), .003)
            for dr in (-7.4, 7.4):
                c = np.array([s * half * .72, y, z + dr * cz])
                rounded_box(m, "car_trim", c + UP * .001, (9.6 * cx, .016, 9.6 * cz), .003)
                rounded_box(m, "car_" + colours[0 if s < 0 else 1], c + UP * .020, (8.4 * cx, .028, 8.4 * cz), .008)
        return
    y = p[1] + .010
    rounded_box(m, "car_trim", (0, y - .002, z), (half * 2, .008, .036), .003)
    for s in (1, -1):
        q, _ = h.top_y(s * half * .7, z)
        rounded_box(m, "car_trim", (s * half * .7, (q[1] + y) / 2, z), (.012, max(y - q[1], .004) + .006, .022), .003)
        rounded_box(m, "car_" + colours[0 if s < 0 else 1], (s * half * .56, y + .012, z), (half * .80, .024, .032), .009)
    rounded_box(m, "car_chrome", (0, y + .010, z), (half * .26, .019, .030), .006)


def beacon(car, x, z, colour="car_beacon_amber", r=.014, base=True):
    p, n = car.hull.top_y(x, z)
    if base:
        lathe(car.m, "car_chrome", p, UP, [(r * 1.25, -.008), (r * 1.25, .004), (r * 1.0, .005)], 14, crease=(1,))
    lathe(car.m, colour, p + UP * .004, UP, [(r, 0), (r, r * .8), (r * .75, r * 1.45), (r * .35, r * 1.7), (.0004, r * 1.75)], 14)


def taxi(car):
    """The sign of the official render: a dark housing with sloped ends on two feet, lit panes let in front and back."""
    st, h, m = car.st, car.hull, car.m
    z = st["roof_light"][0] if st["roof_light"] else st["zh"] + (st["zr"] - st["zh"]) * .16
    p, _ = h.top_y(0, z)
    y = p[1] + .006
    W, D, T = st.get("taxi_sign") or (.056, .024, .037)     # half width, half depth, height
    for s in (1, -1):
        q, _ = h.top_y(s * W * .61, z)
        rounded_box(m, "car_trim", (s * W * .61, (q[1] + y) / 2, z), (.016, abs(y - q[1]) + .012, D * 1.67), .002)
    ring = lambda w, d, v: [(a * w, y + v, z + b * d) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    low, mid, top = ring(W, D, 0), ring(W, D, .009), ring(W * .75, D - .011, T)
    for a, b in ((low, mid), (mid, top)):
        for k in range(4):
            g = np.array([a[k], a[(k + 1) % 4], b[(k + 1) % 4], b[k]])
            n = np.cross(g[1] - g[0], g[3] - g[0])
            m.poly("car_trim", g, unit(n if n @ (g.mean(0) - [0, y + .01, z]) > 0 else -n))
    m.poly("car_trim", top, UP)
    m.poly("car_trim", low, -UP)
    for s in (1, -1):       # each pane lies on the sloped face
        n = unit(np.array([0, .011, s * (T - .009)]))
        f = lambda x, t: np.array([x, y + .009 + (T - .009) * t, z + s * (D - .011 * t)])
        g = np.array([f(-W, .14), f(W, .14), f(W, .86), f(-W, .86)])
        rounded_box(m, "car_roofsign", g.mean(0), (W * 1.36, (T - .009) * .72, .006), .0015, np.stack([np.array([1.0, 0, 0]), np.cross(n, [1.0, 0, 0]), n], 1))


def aerial(car, x=None, z=None, h_=.085):
    st, h = car.st, car.hull
    x = st["cab_w"] * .8 if x is None else x
    z = min(st["zt"] + .03, h.ztl - .02) if z is None else z
    p, _ = h.top_y(x, z)
    lathe(car.m, "car_chrome", p, UP, [(.005, -.003), (.004, .005), (.0004, .007)], 8)
    sweep(car.m, "car_chrome", [p, p + UP * h_ * .5 + [0, 0, .003], p + UP * h_ + [0, 0, .010]], (1, 0, 0), circle(.0011, 4))


def medic(car):
    st = car.st
    lightbar(car, st["zh"] + .045, st["roof_w"] * .75, ("beacon_red", "beacon_red"))
    for s in (1, -1):       # two small lamps over the tail door
        beacon(car, s * 14 * st["cx"], st["z"](165), "car_beacon_red", .010)


def ribs(car, count):
    st = car.st
    z0, z1 = st["zh"] + .05, car.hull.ztl - .03
    for k in range(count):
        z = z0 + (z1 - z0) * (k + .5) / count
        xs = np.linspace(-.93, .93, 13) * float(car.hull.R(z))
        hit = [car.hull.top_y(x, z) for x in xs]
        p, n = np.array([q[0] for q in hit]), unit(np.array([q[1] for q in hit]))
        prof = [(-.011, -.001), (-.007, .0045), (.007, .0045), (.011, -.001)]
        g = np.stack([p + n * b + [0, 0, a] for a, b in prof], 1)
        car.m.grid("car_paint", g, uv=car.sheet("roof", g.reshape(-1, 3)).reshape(len(xs), 4, 2), flip=_down(g))


def long_ribs(car, rows):
    """Pressings that run along the roof, as the vans' sprites draw them: (column, half width, row, row, height) each, a pair
    of them off the middle line. Their ends run out into the sheet."""
    st = car.st
    for x, w, a, b, up in rows:
        n = max(8, int((b - a) * st["cz"] / .03))
        q = np.linspace(st["z"](a), st["z"](b), n + 1)
        rise = up * smoothstep(0, .030, np.minimum(q - q[0], q[-1] - q))
        for s in (1, -1) if x else (1,):
            line = []
            for k, h in ((-1, 0), (-.72, 1), (0, 1.15), (.72, 1), (1, 0)):
                hit = [car.hull.top_y((s * x + k * w) * st["cx"], v) for v in q]
                line.append(np.array([p for p, _ in hit]) + UP * (rise * h - .0006)[:, None])
            g = np.stack(line, 1)
            car.m.grid("car_paint", g, uv=car.sheet("roof", g.reshape(-1, 3)).reshape(n + 1, 5, 2), flip=_down(g))


def _flat_paint(car, role):
    """Give paint laid without a sheet uv the sheet's own colour at that place."""
    v = car.m.parts["car_paint"]
    for i, (p, n, u) in enumerate(v):
        if (u < -.5).all():
            v[i] = (p, n, car.sheet(role, p))


def gun(car):
    """A pintle-mounted machine gun over the load bed; everything named `turret` turns with the mount."""
    st, h, m = car.st, car.hull, car.m
    z = h.ztl - .055
    p, _ = h.top_y(0, z)
    low = st["sill"] * st["H"] + .055 - p[1]        # the mount stands on the floor of the open bed
    lathe(m, "car_trim", p, UP, [(.034, low), (.034, low + .008), (.015, low + .014), (.008, st["H"] * 1.0 - p[1] - .010)], 14, crease=(1,))
    for a in (90, 210, 330):
        d = np.array([np.cos(np.radians(a)), 0, np.sin(np.radians(a))])
        sweep(m, "car_trim", [p + d * .046 + UP * (low + .002), p + d * .006 + UP * (low + .110)], UP, circle(.0042, 6))
    y = st["H"] * 1.0        # over the cloth: at rest the barrel lies along the roof
    rounded_box(m, "car_paint_turret", (0, y, z), (.020, .024, .066), .004, uv=car.sheet("panel", [(0, y, z)], side=1)[0])
    lathe(m, "car_trim_turret", (0, y + .002, z - .033), (0, 0, -1), [(.0065, 0), (.0065, .045), (.0035, .046), (.0035, .095), (.005, .096), (.005, .104), (.0003, .104)], 10)
    rounded_box(m, "car_trim_turret", (.020, y - .004, z), (.018, .020, .030), .003)
    for s in (1, -1):
        sweep(m, "car_trim_turret", [(s * .006, y, z + .030), (s * .012, y + .002, z + .050)], UP, circle(.003, 6))
    shield = np.array([[(x, y + dy, z - .036 + abs(x) * .25) for dy in (-.030, .030)] for x in np.linspace(-.045, .045, 5)])
    for a, b in ((0, 2), (2, 4)):
        g = shield[a:b + 1] + [(-.004 if a == 0 else .004), 0, 0]
        m.grid("car_paint_turret", g, np.broadcast_to((0, 0, -1.0), g.shape), car.sheet("panel", g.reshape(-1, 3), side=1).reshape(3, 2, 2))


def spare(car):
    """The spare wheel on the tailgate: the round dark thing behind the body in the sprite."""
    st, m = car.st, car.m
    r, y, z = st["wheel"] * .86, st["H"] * .40, car.o.L / 2 - .036
    lathe(m, "car_tyre", (0, y, z), (0, 0, 1), [(r * .62, 0), (r * .92, .001), (r, .008), (r, .026), (r * .92, .034), (r * .64, .036)], 22, tread=8)
    lathe(m, "car_rim", (0, y, z), (0, 0, 1), [(r * .66, .034), (r * .60, .030), (r * .30, .026), (r * .26, .033), (.0004, .034)], 18)


def dish(car):
    """The TV van's dish on its turning foot."""
    m = car.m
    z = car.hull.ztl - .30
    p, _ = car.hull.top_y(0, z)
    lathe(m, "car_trim_turret", p, UP, [(.040, -.004), (.040, .008), (.014, .012), (.012, .050)], 16, crease=(1,))
    lathe(m, "car_paint_turret", p + UP * .046, UP, [(.0004, 0), (.020, 0), (.020, .008), (.0004, .008)], 14, uv=car.sheet("plan", p)[0])
    ax = unit(np.array([0, .75, -.65]))
    c = p + UP * .060
    lathe(m, "car_chrome_turret", c, ax, [(.012, -.016), (.050, -.004), (.085, .022), (.090, .030), (.084, .026), (.048, .003), (.0004, -.006)], 20, crease=(3,))
    sweep(m, "car_trim_turret", [c, c + ax * .055], (1, 0, 0), circle(.0025, 5))
    lathe(m, "car_trim_turret", c + ax * .052, ax, [(.003, 0), (.008, .004), (.006, .012), (.0003, .013)], 10)


def bed(car):
    """The tub of a pickup: walls down from the cut in the body, a ribbed floor."""
    m, h, st = car.m, car.hull, car.st
    z0, z1, half = car.bed
    ol = rrect(half, (z1 - z0) / 2, .016, 3)
    zc, yf = (z0 + z1) / 2, st["sill"] * st["H"] + .055
    n = len(ol)
    top = np.array([[x, h.top_y(x, zc + dz)[0][1] + .001, zc + dz] for x, dz in ol])
    low = top * [1, 0, 1] + [0, yf, 0]
    out = unit(np.stack([ol[:, 0] / half ** 6 * np.abs(ol[:, 0]) ** 4, np.zeros(n), ol[:, 1] / ((z1 - z0) / 2) ** 6 * np.abs(ol[:, 1]) ** 4], 1))
    g = np.stack([top, low], 1)
    car.m.grid("car_trim", np.concatenate([g, g[:1]]), np.concatenate([np.stack([-out, -out], 1), np.stack([-out, -out], 1)[:1]]))
    m.poly("car_trim", low, UP)
    rim = np.stack([top + out * a + UP * b for a, b in ((.010, -.002), (.008, .005), (-.001, .005), (-.002, -.006))], 1)
    f = np.concatenate([rim, rim[:1]])
    m.grid("car_paint", f, uv=car.sheet("panel", f.reshape(-1, 3), side=1).reshape(n + 1, 4, 2), flip=_down(f[:3]))
    for x in np.linspace(-.8, .8, 7) * half:
        rounded_box(m, "car_trim", (x, yf + .003, zc), (.012, .007, z1 - z0 - .02), .002)
    r = car.arch_r
    for s in (1, -1):          # the boxes over the wheels
        rounded_box(m, "car_trim", (s * (half - .020), yf + .014, st["zwr"]), (.045, .050, r * 1.7), .010)


def hatches(car):
    for r, hl in car.st["hatches"]:
        z = car.st["z"](r)
        p, _ = car.hull.top_y(0, z)
        d = hl * car.st["cz"]
        rounded_box(car.m, "car_paint", (0, p[1] + .001, z), (.125, .014, 2 * d + .02), .004, uv=car.sheet("roof", p)[0])
        rounded_box(car.m, "car_trim", (0, p[1] + .007, z), (.100, .008, 2 * d), .003)


def rear_doors(car):
    import trucks
    kind = next((d["kind"] for d in car.spec.get("door_art") or [] if d["side"] == "rear"), None)
    if kind and not car.st.get("wreck"):
        half, y0, y1 = car.st["back"]
        trucks.rear_doors(car, car.o.L / 2 - car.st["tail_in"] - .001, half if half < .3 else car.st["cab_w"] * .80, y0, y1, kind)


def apc(car):
    """Two roof hatches, twin cannon trailing over the stern, armour battens."""
    m, z, cx = car.m, car.st["z"], car.st["cx"]
    for s in (1, -1):
        p, _ = car.hull.top_y(s * 16 * cx, z(92))
        lathe(m, "car_paint", p, UP, [(.080, -.006), (.080, .008), (.072, .010), (.066, .004), (.050, .004), (.044, .014), (.0004, .018)], 22, uv=car.sheet("plan", p)[0], crease=(1, 4))
        q, _ = car.hull.top_y(s * 16 * cx, z(119))
        rounded_box(m, "car_trim", (q[0], q[1] + .020, z(119)), (.075, .052, .100), .010)
        for k in (-.017, .017):
            lathe(m, "car_trim", (q[0] + k, q[1] + .026, z(124)), (0, 0, 1), [(.012, 0), (.012, .10), (.007, .105), (.007, .24), (.010, .245), (.010, .27), (.0004, .27)], 10, crease=(1, 2, 3, 4))
        for r in (62, 70):
            q, _ = car.hull.top_y(s * 12 * cx, z(66))
        rounded_box(m, "car_trim", (s * 12 * cx, q[1] + .003, z(66)), (.110, .008, .050), .003)
    q, _ = car.hull.top_y(0, z(119))
    for k in (114, 122):
        rounded_box(m, "car_trim", (0, q[1] + .016, z(k)), (.14, .014, .016), .004)


def airhorns(car):
    st = car.st
    for s in (1, -1):
        for k, ln in ((.55, .11), (.38, .085)):
            x = s * k * st["roof_w"]
            p, _ = car.hull.top_y(x, st["zh"] + .05)
            c = p + UP * .013
            lathe(car.m, "car_chrome", c, (0, 0, -1), [(.0004, -ln * .6), (.006, -ln * .55), (.006, ln * .15), (.013, ln * .4), (.010, ln * .39), (.0004, ln * .2)], 12)
            rounded_box(car.m, "car_chrome", (x, p[1] + .004, st["zh"] + .07), (.006, .014, .012), .002)


def burn(car):
    """A burnt-out shell: no glass, no lenses, everything bright gone to soot, the panels buckled."""
    m = car.m
    new = {}
    for k, v in m.parts.items():
        if "glass" in k or "lamp" in k:
            continue
        soot = any(q in k for q in ("chrome", "bumper", "car_rim", "beacon"))
        new.setdefault("car_trim" if soot else k, []).extend((p, n, u * 0 - 1 if soot else u) for p, n, u in v)
    m.parts = new
    r = np.random.RandomState(car.spec["car"])
    K, ph, A = r.uniform(-26, 26, (7, 3)), r.uniform(0, 6.28, 7), r.uniform(-1, 1, (7, 3)) * .0026

    def bend(p):
        w = np.clip(p[:, 1:2] / .12, 0, 1)
        d = (np.sin(p @ K.T + ph)) @ A
        sag = -.030 * np.exp(-((p[:, 2] - .04) / .16) ** 2 - (p[:, 0] / .13) ** 2) * np.clip((p[:, 1] / car.st["H"] - .75) / .25, 0, 1)
        q = p + d * w
        q[:, 1] += sag
        return q
    m.map_points(bend)


def add(car):
    st, h = car.st, car.hull
    z, cx = st["z"], st["cx"]
    if st.get("hoodscoop"):
        w, a, b = st["hoodscoop"]
        blister(car, 0, w, z(a), z(b) + .02, .013)
    for x, w, a, b, up in st.get("blisters", ()):
        for s in (1, -1):
            blister(car, s * x, w, a, b, up)
    for x, w, a, b, up in st.get("panels", ()):     # likewise, but level on top with a short round edge
        for s in (1, -1):
            roof_panel(car, w * cx, z(a), z(b), up, s * x * cx, "hood", .016)
    for x, w, a, b in st.get("slots", ()):
        slot(car, x * cx, w * cx, z(a), z(b), .003)
    for x, w, a, b, up in st.get("domes", ()):      # columns, half width, rows
        for s in (1, -1):
            dome(car, s * x * cx, w * cx, z(a), z(b), up)
    if st.get("roof_panel"):        # half width, rows, height
        w, a, b, up = st["roof_panel"]
        roof_panel(car, w * cx, z(a), z(b), up)
    for w, a, b, up in st.get("roof_fields", ()):
        roof_panel(car, w * cx, z(a), z(b), up, r=.009)
    if st.get("roof_lamps"):        # column, row
        x, a = st["roof_lamps"]
        roof_lamps(car, x * cx, z(a), st["roof_panel"][3] if st.get("roof_panel") else 0)
    if st.get("nose_badge"):
        nose_badge(car, st["nose_badge"])
    if st.get("mascot_z"):
        mascot_z(car)
    for a, b, col in tuple(st.get("vents", ())) + ((st["mid_vents"],) if st.get("mid_vents") else ()):
        for s in (1, -1):
            slats(car, s * col * cx, .016, z(a), z(b), max(3, int((b - a) / 3)), .005)
    if st.get("louvres"):
        a, b = st["louvres"]
        for s in (1, -1):
            slats(car, s * st["hood_wc"] * .55, .016, z(a), z(b), 6, .004)
    if st.get("rear_louvre"):
        slats(car, 0, st["roof_w"] * .92, st["zr"] + .006, st["zt"] - .004, 5, .010)
    if st.get("mid_louvre"):
        a, b, col = st["mid_louvre"]
        slats(car, 0, col * cx, z(a), z(b), 4, .008)
    if st.get("fins"):
        fins(car, st["fins"])
    if st.get("nostrils"):
        nostrils(car, *st["nostrils"])
    for k in ("engine_front", "engine_rear"):
        if st.get(k):
            engine(car, *st[k])
    if st.get("wing"):
        wing(car, *st["wing"])
    if st.get("spine"):
        z1 = h.ztl - .01
        P.strip(car.m, car.ride, 0, st["zh"] + .012, st["zr"] - .012, .005, .005, h=.004, n=12)
    if st.get("ribs"):
        ribs(car, st["ribs"])
    if st.get("long_ribs"):
        long_ribs(car, st["long_ribs"])
    if st.get("gun"):
        gun(car)
    for k in st["extras"]:
        {"lightbar": lightbar, "taxi": taxi, "aerial": aerial, "medic": medic, "dish": dish, "bed": bed, "hatches": hatches, "apc": apc, "rear_doors": rear_doors, "airhorns": airhorns, "spare": spare,
         "roof_pods": roof_pods, "roof_domes": roof_domes, "roof_tanks": roof_tanks}[k](car)
