"""The hardware: wheels, lamps, grilles, bumpers, mirrors. Every part is seated by asking the hull where it is."""
import numpy as np

from core import Outline, circle, frame, lathe, rounded_box, rrect, smoothstep, sweep, unit

FWD, BACK, UP = np.array([0, 0, -1.0]), np.array([0, 0, 1.0]), np.array([0, 1.0, 0])


class Rider(object):
    """Lines that follow the top of the body at a fixed distance from the centre line, measured from either end."""

    def __init__(self, hull):
        s = hull.surface
        self.h = hull
        a, b = hull.k_crest, hull.m
        self.p, self.n = s.p[:, a:b], s.n[:, a:b].mean((2, 3))

    def line(self, x):
        ax = abs(x)
        n = self.p.shape[0]
        P, N = np.zeros((n, 3)), np.zeros((n, 3))
        for i in range(n):
            xs = self.p[i, ::-1, 0]
            for c in range(3):
                P[i, c] = np.interp(ax, xs, self.p[i, ::-1, c])
                N[i, c] = np.interp(ax, xs, self.n[i, ::-1, c])
        P[:, 0], N[:, 0] = x, N[:, 0] * (1 if x >= 0 else -1)
        return P, unit(N)

    def along(self, x, s, tail=False):
        """Points at arc lengths `s` from the front (or tail) end of the line at x."""
        P, N = self.line(x)
        if tail:
            P, N = P[::-1], N[::-1]
        d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))])
        s = np.atleast_1d(s)
        return (np.stack([np.interp(s, d, P[:, c]) for c in range(3)], 1),
                unit(np.stack([np.interp(s, d, N[:, c]) for c in range(3)], 1)))

    def at_z(self, x, z):
        P, N = self.line(x)
        nc = self.h.nc
        P, N = P[nc:len(P) - nc], N[nc:len(N) - nc]
        z = np.atleast_1d(z)
        o = np.argsort(P[:, 2])
        return (np.stack([np.interp(z, P[o, 2], P[o, c]) if c != 2 else z for c in range(3)], 1),
                unit(np.stack([np.interp(z, P[o, 2], N[o, c]) for c in range(3)], 1)))


def wheel(m, x, y, z, side, r, w, kind="cap", sides=24):
    """x = the outer face. The profile runs from the inner bead over the tread to the outer bead."""
    ax = np.array([side, 0, 0.0])
    c = np.array([x, y, z], float)
    sh = 0.16 * w
    lathe(m, "car_tyre", c, ax, [(r * .62, -w), (r * .90, -w), (r * .985, -w + sh), (r, -w * .5), (r * .985, -sh), (r * .90, 0),
                                 (r * .72, .002), (r * .64, -w * .06)], sides, tread=5.0)
    a = np.arange(8) * np.pi / 4
    rr = r * .64
    dish = w * .22
    if kind in ("cap", "steel", "truck"):
        k = {"cap": .40, "steel": .30, "truck": .26}[kind]
        lathe(m, "car_rim", c, ax, [(rr, -w * .06), (rr * .90, -w * .10), (rr * .84, -dish), (r * k * 1.02, -dish * .9)], sides, crease=(1,))
        if kind == "truck":
            lathe(m, "car_chrome", c, ax, [(r * k, -dish), (r * k, w * .02), (r * k * .75, w * .10), (.0005, w * .12)], 12, crease=(1,))
            for q in a:         # the nuts round the hub
                lathe(m, "car_chrome", c + np.array([0, np.sin(q), np.cos(q)]) * r * .37 - ax * dish, ax, [(r * .045, -.001), (r * .045, .0035), (.0003, .0038)], 6, crease=(1,))
        else:
            lathe(m, "car_chrome", c, ax, [(r * k * 1.04, -dish), (r * k, -w * .06), (r * k * .72, w * .03), (r * k * .30, w * .07), (.0005, w * .075)], 14)
        if kind != "cap":       # holes in the disc
            for q in a:
                d, t = np.array([0, np.sin(q), np.cos(q)]), np.array([0, np.cos(q), -np.sin(q)])
                m.poly("car_trim", [c + d * r * (.435 + .055 * u) + t * r * .055 * v - ax * (dish * .94 - .0010) for u, v in ((-1, -.7), (-.6, -1), (.6, -1.1), (1, -.8), (1, .8), (.6, 1.1), (-.6, 1), (-1, .7))], ax)
    elif kind == "moon":        # a full disc of spun metal: one step at the rim, then a flat dome
        lathe(m, "car_rim", c, ax, [(rr, -w * .06), (rr * .93, -w * .03), (rr * .88, -w * .12)], sides, crease=(1,))
        lathe(m, "car_chrome", c, ax, [(rr * .90, -w * .13), (rr * .80, -w * .02), (rr * .52, w * .05), (rr * .22, w * .075), (.0005, w * .08)], sides)
    elif kind == "turbine":     # a cover with twelve vanes round a pointed hub
        lathe(m, "car_rim", c, ax, [(rr, -w * .06), (rr * .92, -w * .02), (rr * .86, -dish), (rr * .34, -dish * .7)], sides, crease=(1, 2))
        for k in range(12):
            q = np.radians(30 * k)
            d, t = np.array([0, np.sin(q), np.cos(q)]), np.array([0, np.cos(q), -np.sin(q)])
            sweep(m, "car_chrome", [c + d * rr * .34 - ax * dish * .55, c + (d + t * .10) * rr * .84 - ax * dish * .75], ax, rrect(r * .034, w * .050, w * .01, 1), caps=False)
        lathe(m, "car_chrome", c, ax, [(rr * .36, -dish), (rr * .33, w * .00), (rr * .18, w * .07), (.0005, w * .12)], 12, crease=(1,))
    elif kind == "spoke":
        lathe(m, "car_rim", c, ax, [(rr, -w * .06), (rr * .90, -w * .10), (rr * .86, -w * .4)], sides, crease=(1,))
        lathe(m, "car_trim", c, ax, [(rr * .88, -w * .42), (.0005, -w * .42)], 10)
        for k in range(5):
            a = np.radians(90 + 72 * k)
            d = np.array([0, np.sin(a), np.cos(a)])
            p = [c + d * rr * .12 - ax * w * .12, c + d * rr * .55 - ax * w * .14, c + d * rr * .90 - ax * w * .16]
            sweep(m, "car_rim", p, ax, rrect(r * .085, w * .05, w * .02, 1), scale=[1.15, .95, 1.1], caps=False)
        lathe(m, "car_chrome", c, ax, [(r * .15, -w * .16), (r * .13, -w * .06), (.0005, -w * .04)], 10)
    elif kind == "wire":
        lathe(m, "car_rim", c, ax, [(rr, -w * .06), (rr * .92, -w * .10), (rr * .88, -w * .4)], sides, crease=(1,))
        lathe(m, "car_trim", c, ax, [(rr * .9, -w * .42), (.0005, -w * .42)], 12)
        for k in range(12):
            a = np.radians(30 * k)
            d = np.array([0, np.sin(a), np.cos(a)])
            sweep(m, "car_chrome", [c + d * rr * .1 - ax * w * .08, c + d * rr * .92 - ax * w * .20], ax, circle(r * .016, 3), caps=False)
        lathe(m, "car_chrome", c, ax, [(r * .13, -w * .14), (r * .10, w * .02), (.0005, w * .04)], 10)


def arch_liner(m, side, x_out, x_in, y, z, r, y0, n=14):
    """The dark drum over a tyre: open towards the road, closed inboard. `x_out`: where it ends, a number or f(y, z)."""
    a = np.linspace(np.arcsin(np.clip((y0 - y) / r, -1, 1)), np.pi - np.arcsin(np.clip((y0 - y) / r, -1, 1)), n)
    ring = np.stack([np.zeros(n), y + np.sin(a) * r, z + np.cos(a) * r], 1)
    A, B = ring.copy(), ring.copy()
    A[:, 0], B[:, 0] = side * (x_out(ring[:, 1], ring[:, 2]) if callable(x_out) else x_out), side * x_in
    nn = np.stack([np.zeros(n), -np.sin(a), -np.cos(a)], 1)
    m.grid("car_trim", np.stack([A, B], 1), np.stack([nn, nn], 1))
    m.poly("car_trim", B, (side, 0, 0))


def lamp(m, p, axis, r, mat="car_lamp", sx=1.0, sy=1.0, depth=.45, bezel="car_chrome", sides=14, back=1.2, pod=None, shell="car_paint", deep=False, tail=None):
    """A round or oval lens in a rim, its body buried in the panel behind it. `deep` = a heavy stepped barrel with the lens
    sunk in it, as the game's official renders draw them. `tail` = the teardrop's length in radii (4.2)."""
    if pod is not None or shell != "car_paint":         # a teardrop running back into the wing; painted: `pod` = its uv
        t = (tail or 4.2) / 4.2
        lathe(m, shell, p, axis, [(r * (.25 if t <= 1 else .45), -r * 4.2 * t), (r * .72, -r * 2.8 * t), (r * 1.08, -r * 1.3 * min(t, 1.6)), (r * 1.20, -r * .3), (r * 1.18, r * .02)],
              sides, sx=sx, sy=sy, uv=pod)
        back = .3
    if bezel and deep:
        lathe(m, bezel, p, axis, [(r * 1.14, -r * back), (r * 1.26, -r * .30), (r * 1.27, r * .10), (r * 1.20, r * .30), (r * 1.09, r * .34), (r * 1.00, r * .20), (r * .96, -r * .02)],
              sides, sx=sx, sy=sy, crease=(2,))
    elif bezel:
        lathe(m, bezel, p, axis, [(r * 1.02, -r * back), (r * 1.16, -r * .12), (r * 1.18, r * .06), (r * 1.08, r * .16), (r * .97, r * .08)],
              sides, sx=sx, sy=sy)
    q = np.linspace(0, np.pi / 2, 5)
    prof = [(r * np.cos(a) + .0002, r * (.05 + depth * np.sin(a))) for a in q]
    if not bezel:
        prof = [(r, -r * back)] + prof
    lathe(m, mat, p, axis, prof, sides, sx=sx, sy=sy)


def bar_lamp(m, p, axis, w, h, mat, bezel="car_chrome", r=.35, up=UP, depth=.006):
    """A rectangular lens standing on the panel, square to `axis`."""
    ax = unit(axis)
    s = unit(np.cross(up, ax))
    u = np.cross(ax, s)
    def ring(k, d):
        o = rrect(w * k, h * k if h * k > .001 else .001, min(w, h) * r, 3)
        return np.asarray(p) + s * o[:, :1] + u * o[:, 1:] + ax * d
    if bezel:
        R = [ring(1.0 + .0035 / max(h, .004), -.012), ring(1.0 + .0035 / max(h, .004), depth * .8), ring(1.0, depth * .8)]
        m.grid(bezel, np.stack(R, 1), close_u=True, crease=(1,), flip=_inward(np.stack(R, 1), np.asarray(p)))
    R = [ring(1.0, -.012), ring(1.0, depth * .7), ring(.82, depth * 1.15)]
    g = np.stack(R, 1)
    m.grid(mat, g, close_u=True, flip=_inward(g, np.asarray(p)))
    m.poly(mat, R[-1], ax)


def _inward(g, c):
    f = np.cross(g[1, 1] - g[0, 0], g[0, 1] - g[1, 0])
    return f @ (g[0, 0] - c) < 0


def hood_patch(m, ride, half_at, s0, s1, mat="car_trim", lift=.0012, nu=10, nv=8, tail=False):
    """A patch lying on the body's nose from arc length s0 to s1, `half_at(t)` wide: a grille's opening."""
    s = np.linspace(s0, s1, nu + 1)
    P, N = np.zeros((nu + 1, nv + 1, 3)), np.zeros((nu + 1, nv + 1, 3))
    hw = np.array([half_at(t) for t in np.linspace(0, 1, nu + 1)])
    for j, k in enumerate(np.linspace(-1, 1, nv + 1)):
        for i in range(nu + 1):
            p, n = ride.along(k * hw[i], s[i], tail)
            P[i, j], N[i, j] = p[0] + n[0] * lift, n[0]
    m.grid(mat, P, N)
    return P, N


def grille(m, ride, half_at, s0, s1, bars=9, across=False, frame_r=.0066, bar_r=.0027, spine=0, frame_mat="car_chrome", bar_mat="car_chrome", bow=.0):
    """Dark opening, chrome surround and bars. `across` = horizontal bars; `spine` = radius of a centre rib."""
    # (one that climbs over the edge of the nose needs more rows and more air there, or the paint comes through it in patches)
    long_ = s1 - s0 > .12
    nu, nv = (26, 12) if long_ else (10, 8)
    P, N = hood_patch(m, ride, half_at, s0, s1, nu=nu, nv=nv, lift=.0026 if long_ else .0012)
    if bow:         # the opening stands proud towards the middle, like a prow
        pass
    rim = np.concatenate([P[0, :], P[1:, -1], P[-1, -2::-1], P[-2:0:-1, 0]])
    rn = np.concatenate([N[0, :], N[1:, -1], N[-1, -2::-1], N[-2:0:-1, 0]])
    if frame_r:
        sweep(m, frame_mat, rim, unit(rn), circle(frame_r, 6), closed=True)
    f = np.linspace(-1, 1, bars + 2)[1:-1]
    for k in f:
        if across:
            i = (k + 1) / 2 * nu
            a = int(i)
            w = i - a
            pts = P[a] * (1 - w) + P[min(a + 1, nu)] * w
            nn = N[a]
        else:
            j = (k + 1) / 2 * nv
            a = int(j)
            w = j - a
            pts = P[:, a] * (1 - w) + P[:, min(a + 1, nv)] * w
            nn = N[:, a]
        r = bar_r
        if spine and abs(k) < 1e-6:
            r = spine
        sweep(m, bar_mat, pts + nn * r * .5, nn, circle(r, 4, r * 1.3, np.pi / 4), caps=False)
    return P, N


def shell_grille(m, hull, foot, w0, w1, z_mid, z_side, bars=11, bar_r=.0036, rim_r=.0078, drop=(.002, .034), nu=26):
    """A radiator that bends over the edge of the nose and runs on along the bonnet, its rear edge swept back at the sides:
    dark opening, upright bars, a heavy chrome shell. It is a body of its own, bent along the bonnet's middle line and a
    little round across (`drop`: at the foot, on the bonnet), with side walls down to the sheet metal: laid on the sheet metal it fell into the valleys
    beside the wings. `w0`, `w1` = half widths at the foot and at the rear edge, cells."""
    mid, nn, y = [], [], foot
    while y < foot + .30:                   # up the face as long as it is a face, then along the bonnet
        hit = hull.front(0, y)
        if hit is None or unit(hit[1])[1] > .72 or (mid and hit[0][2] > mid[-1][2] + .012):
            break
        mid.append(hit[0]); nn.append(unit(hit[1])); y += .004
    lip = len(mid)
    for z in np.arange(mid[-1][2] + .004, z_side + .006, .004):
        p, n = hull.top_y(0, z)
        mid.append(p); nn.append(unit(n))
    mid, nn = np.array(mid), np.array(nn)
    for _ in range(6):
        mid[1:-1] = (mid[:-2] + 2 * mid[1:-1] + mid[2:]) / 4
        nn[1:-1] = (nn[:-2] + 2 * nn[1:-1] + nn[2:]) / 4
    d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(mid, axis=0), axis=1))])
    nn = unit(nn)
    at = lambda s: (np.array([np.interp(s, d, mid[:, c]) for c in range(3)]), unit(np.array([np.interp(s, d, nn[:, c]) for c in range(3)])))
    s_mid, s_side = (float(np.interp(z, mid[lip:, 2], d[lip:])) for z in (z_mid, z_side))
    nv = 2 * (bars + 1)
    P, N = np.zeros((nu + 1, nv + 1, 3)), np.zeros((nu + 1, nv + 1, 3))
    for j, u in enumerate(np.linspace(-1, 1, nv + 1)):
        for i, s in enumerate(np.linspace(0, s_mid + (s_side - s_mid) * abs(u) ** 1.3, nu + 1)):
            p, n = at(s)
            w = w0 + (w1 - w0) * smoothstep(0, s_mid * .8, s)
            fall = drop[0] + (drop[1] - drop[0]) * smoothstep(s_mid * .30, s_mid * .75, s)
            P[i, j] = p + n * (.0070 - fall * abs(u) ** 2.4) + np.array([u * w, 0, 0])
            N[i, j] = unit(n + np.array([2.4 * fall * np.sign(u) * abs(u) ** 1.4 / w, 0, 0]))
    m.grid("car_trim", P, N)
    for j in range(2, nv - 1, 2):
        sweep(m, "car_chrome", P[:, j] + N[:, j] * bar_r * .5, N[:, j], circle(bar_r * (1.5 if j == nv // 2 else 1), 5), caps=False)
    rim = np.concatenate([P[0, :], P[1:, -1], P[-1, -2::-1], P[-2:0:-1, 0]])
    rn = np.concatenate([N[0, :], N[1:, -1], N[-1, -2::-1], N[-2:0:-1, 0]])
    sweep(m, "car_chrome", rim, unit(rn), circle(rim_r, 8), closed=True)
    for j, side in ((0, -1), (nv, 1)):      # the walls: a chrome edge, then sheet metal towards one point inside the nose
        inner = np.array([side * w0 * .9, foot + .02, P[-1, j, 2]])
        reach = inner - P[:, j]
        far = np.linalg.norm(reach, axis=1, keepdims=True)
        edge = P[:, j] + reach / far * np.minimum(.018, far)
        out = lambda q: np.broadcast_to(np.array([side, .12, 0.0]) / np.hypot(1, .12), q.shape).copy()
        wall = np.stack([P[:, j], edge], 1)
        m.grid("car_chrome", wall, out(wall))
        wall = np.stack([edge + (inner - edge) * k for k in (.0, .33, .66, .97)], 1)
        m.grid("car_paint", wall, out(wall))
    back = np.stack([P[-1] - N[-1] * k for k in (.0, .014, .030)], 1)
    m.grid("car_chrome", back, np.broadcast_to(np.array([0, .3, .95]), back.shape).copy())
    return P, N


def strip(m, ride, x, z0, z1, w0, w1, mat="car_chrome", h=.004, n=14):
    """A raised rib along the bonnet, roof or boot."""
    p, nn = ride.at_z(x, np.linspace(z0, z1, n))
    sweep(m, mat, p, nn, [(-1, -.3), (-.7, h / max(w0, 1e-4) * .8), (0, h / max(w0, 1e-4)), (.7, h / max(w0, 1e-4) * .8), (1, -.3)],
          scale=np.linspace(w0, w1, n))


def bumper(m, hull, front, y, h, d, wrap=.030, mat="car_chrome", gap=.006, width=1.0, guards=0, guard_x=.0, dip=0.0, split=0.0, limit=None, ends=2, ram="box"):
    """A bar bent round the end of the body at height y, standing `gap` off it and wrapped round the corners."""
    We = (hull.We0 if front else hull.We1) * width
    xs = np.linspace(0, We, 13)
    sg = -1 if front else 1
    zs = []
    yq = max(y, hull.st["nose_c" if front else "tail_c"] * hull.H + .012)       # the face ends there: below it a ray sees the far end
    for x in xs:
        hit = hull.front(min(x, We * .97), yq) if front else hull.back(min(x, We * .97), yq)
        z = hit[0][2] if hit is not None else np.inf
        # A ray that slips past the corner into the wheel arch says nothing about the face.
        if not zs:
            zs.append(z if np.isfinite(z) else (hull.zn if front else hull.ztl))
        else:
            zs.append(z if np.isfinite(z) and (zs[-1] - z) * sg < .035 else zs[-1] - sg * .008)
    zs = np.array(zs)
    # The bar bridges what the face behind it does in detail: a plain bow through its middle and its corner.
    out = np.minimum.accumulate(zs[::-1])[::-1] if front else np.maximum.accumulate(zs[::-1])[::-1]
    q = np.polyfit(xs, out, 4)
    line = np.polyval(q, xs)
    off = np.max((line - out) * -sg) if True else 0
    line = line + sg * (max(off, 0) * .6 + gap + d / 2)
    lim = (-hull.o.L / 2 if front else hull.o.L / 2)
    if limit is not None:
        lim = limit
    line = np.maximum(line, lim + d / 2) if front else np.minimum(line, lim - d / 2)
    ys = y - dip * (1 - (xs / We) ** 2)
    half = np.stack([xs, ys, line], 1)
    if wrap > 0:
        hits = [hull.side(1, y, (hull.zn if front else hull.ztl) - sg * k)[0][0] for k in (.0, .02, .04)]
        x_side = min(max(hits) + gap * .5 + d * .5, hull.o.W / 2 - d * .5)
        # A round corner that starts where it has room, then straight back along the flank. (Bent from the end of the bar
        # whatever its width, the path turned back on itself on the cars whose flank stands inside `We`, and the bar had
        # a hole there.)
        o = hull.o
        far = np.linspace(0, .11, 56)       # as round as the picture's own corner
        full = o.width(sg * (o.L / 2 - far)) > x_side - .012
        r = float(np.clip(far[np.argmax(full)] if full.any() else 0, max(d * .75, .014), .100))
        rz, r = r, min(r, .036)
        keep = half[half[:, 0] < x_side - r - .004]
        zc = np.interp(x_side - r, xs, line)
        b = np.linspace(0, np.pi / 2, 5)
        co = np.stack([x_side - r + r * np.sin(b), np.full(5, half[-1, 1]), zc - sg * rz * (1 - np.cos(b))], 1)
        half = np.concatenate([keep, co, [co[-1] - [0, 0, sg * max(wrap - max(rz - r, 0), .004)]]])
    paths = []
    if split > 0:
        keep = half[half[:, 0] > split]
        keep = np.concatenate([[[split, y, np.interp(split, half[:, 0], half[:, 2])]], keep])
        paths = [keep, keep * [-1, 1, 1]]
    else:
        paths = [np.concatenate([(half * [-1, 1, 1])[:0:-1], half])]
    sec = np.array([(h * .5 * np.cos(a), d * .5 * np.sin(a)) for a in np.linspace(0, 2 * np.pi, 10, endpoint=False)])
    sec = np.sign(sec) * np.abs(sec / [h * .5, d * .5]) ** .42 * [h * .5, d * .5]
    for p in paths:
        # section x = across the path (up), y = away from the car
        outw = np.zeros_like(p)
        t = np.gradient(p, axis=0)
        outw[:, 0], outw[:, 2] = -t[:, 2], t[:, 0]
        outw *= np.sign(outw[len(p) // 2, 2] * sg + 1e-9)
        sweep(m, mat, p, unit(outw), sec, uv=(mat == "car_bumper"), round_ends=ends)
    for k in range(guards):
        for s in (1, -1):
            z = np.interp(guard_x, half[:, 0], half[:, 2])
            had = len(m.parts.get(mat, ()))
            own = (.5, .5) if mat == "car_bumper" else None
            if ram == "bullet":         # the pointed bosses of the fifties
                R = h * .50
                lathe(m, mat, (s * guard_x, y + h * .10, z), (0, 0, sg), [(R * .96, -d * .4), (R, d * .30), (R * .84, d * .62), (R * .50, d * .92), (.0004, d * 1.06)], 14, uv=own)
            else:                       # "box": a block; "post": a tall ram
                hi = {"box": 1.95, "post": 2.3}[ram]
                rounded_box(m, mat, (s * guard_x, y + h * (.15 if ram == "box" else .40), z + sg * d * .25), (h * .62, h * hi, d * 1.25), h * .16, uv=own)
            m.shy += [(mat, k) for k in range(had, len(m.parts[mat]))]
    if guards and ram == "post":        # the rail from post to post over the bar
        z = np.interp(guard_x, half[:, 0], half[:, 2])
        x = np.linspace(-guard_x, guard_x, 9)
        had = len(m.parts.get(mat, ()))
        sweep(m, mat, np.stack([x, np.full(9, y + h * 1.25), np.interp(np.abs(x), half[:, 0], half[:, 2]) + sg * d * .10], 1), UP, circle(h * .15, 6), uv=(mat == "car_bumper"), caps=False)
        m.shy += [(mat, k) for k in range(had, len(m.parts[mat]))]
    return half


def mirror(m, p, side, size, mat="car_chrome", stalk=.02):
    """A round head on a stalk."""
    a = np.asarray(p, float)
    b = a + np.array([side * stalk, stalk * .9, -.002])
    sweep(m, mat, [a - np.array([side * .004, .002, 0]), (a + b) / 2 + np.array([0, stalk * .1, 0]), b], (0, 0, 1), circle(size * .16, 5))
    lathe(m, mat, b + np.array([side * size * .3, size * .2, 0]), (0, 0, -1),
          [(size * .98, -size * .30), (size * 1.0, -.0005), (size * .8, size * .35), (size * .4, size * .58), (.0003, size * .64)], 12)
    lathe(m, "car_trim", b + np.array([side * size * .3, size * .2, 0]), (0, 0, 1), [(size * .98, size * .29), (.0003, size * .29)], 12)


def handle(m, hull, side, y, z, w=.022, mat="car_chrome", lift=.0045):
    pts, nn = [], []
    for k in np.linspace(-.5, .5, 5):
        p, n = hull.side(side, y, z + k * w)
        pts.append(p + n * (lift if abs(k) < .4 else .0005))
        nn.append(n)
    sweep(m, mat, pts, unit(np.array(nn)), rrect(.0028, .0016, .001, 1))


def side_line(m, hull, side, zs, ys, mat="car_chrome", w=.003, t=.0022, taper=True):
    """A moulding along the flank."""
    pts, nn = [], []
    for z, y in zip(zs, np.broadcast_to(ys, np.shape(zs))):
        p, n = hull.side(side, y, z)
        pts.append(p)
        nn.append(n)
    s = np.clip(np.minimum(np.linspace(0, 6, len(pts)), np.linspace(6, 0, len(pts))) + .25, 0, 1) if taper else None
    sweep(m, mat, pts, unit(np.array(nn)), [(-w, -.0008), (-w * .6, t), (w * .6, t), (w, -.0008)], scale=s)


def exhaust(m, x, y, z, r=.006, n=1):
    lathe(m, "car_chrome", (x, y, z), (0, 0, 1), [(r, -.05), (r, 0), (r * .72, 0), (r * .70, -.012)], 10, crease=(1, 2))
    lathe(m, "car_trim", (x, y, z), (0, 0, 1), [(r * .72, -.010), (.0003, -.010)], 10)
