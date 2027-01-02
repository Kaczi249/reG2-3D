"""Heavy vehicles: a cab from the same hull as every car, and behind it whatever the sprite loads on the chassis.

`ROWS` are style rows like styles.CARS (measured in the art's rows and columns) with `cab_end` = the row the cab ends at
and `load` = the function that builds the rest. `WHOLE` are the vehicles without a cab: rail stock, trailers, the tank.
"""
import numpy as np

import extras as X
import parts as P
from car import Car, door_extras
from core import Mesh, circle, lathe, rounded_box, rrect, sweep, unit
from hull import Outline2D
from uv import Sheet

UP, FWD, BACK = P.UP, P.FWD, P.BACK
MOUTH = lambda w, y0, y1, bars=5: ("mouth", w, y0, y1, bars)
TALL = lambda w0, w1, s0=.004, s1=.13, bars=7, spine=.0: ("tall", w0, w1, s0, s1, bars, spine)


# ---------------------------------------------------------------- painted parts

def painted(car, draw, mat="car_paint", plan=False, up="plan"):
    """Run draw(mesh, name) and give what it drew the sheet's uvs by where each triangle faces."""
    t = Mesh()
    draw(t, "x")
    for p, n, _ in t.parts.get("x", []):
        p3, n3 = p.reshape(-1, 3, 3), n.reshape(-1, 3, 3).mean(1)
        top = np.ones(len(p3), bool) if plan else n3[:, 1] > .6
        for sel, role in ((top, up), (~top & (np.abs(n3[:, 0]) > .5), "flank"), (~top & (np.abs(n3[:, 0]) <= .5), "panel")):
            for s in (1, -1):
                k = sel & ((p3[:, :, 0].mean(1) >= 0) == (s > 0))
                if k.any():
                    q = p3[k].reshape(-1, 3)
                    car.m.tris(mat, q, n.reshape(-1, 3, 3)[k].reshape(-1, 3), car.sheet(role, q, side=s))


def pbox(car, z0, z1, half, y0, y1, r=.012, x=0.0, mat="car_paint", plan=False, up="plan"):
    c, s = (x, (y0 + y1) / 2, (z0 + z1) / 2), (2 * half, y1 - y0, z1 - z0)
    if "paint" in mat:
        painted(car, lambda m, k: rounded_box(m, k, c, s, r), mat, plan, up)
    else:
        rounded_box(car.m, mat, c, s, r)


def battens(car, zs, half, y0, y1, t=.006, w=.010, mat="car_paint", roof=False):
    """Pressed ribs up the sides of a box, over the roof when asked."""
    for z in zs:
        for s in (1, -1):
            pbox(car, z - w / 2, z + w / 2, t / 2 + .002, y0, y1, .0025, s * (half + t / 2 - .002), mat)
        if roof:
            pbox(car, z - w / 2, z + w / 2, half + t, y1 - .002, y1 + t * .7, .0025, 0, mat)


def rails(car, z0, z1, y=None, half=.075, h=.034):
    y = car.st["wheel"] + .012 if y is None else y
    for s in (1, -1):
        rounded_box(car.m, "car_trim", (s * half, y, (z0 + z1) / 2), (.020, h, z1 - z0), .004)
    for z in np.linspace(z0 + .03, z1 - .03, 4):
        rounded_box(car.m, "car_trim", (0, y, z), (half * 2, h * .6, .016), .003)


def mudguard(car, z, r, x0, x1, mat="car_paint", a0=5, a1=175, lift=.012, t=.004):
    """An arc over a wheel from x0 (inner) to x1 (outer)."""
    a = np.radians(np.linspace(a0, a1, 13))

    def draw(m, k):
        for s in (1, -1):
            rows = []
            for q in a:
                d = np.array([0, np.sin(q), np.cos(q)])
                c = np.array([0, r, z]) + d * (r + lift)
                rows.append([c + [s * x0, 0, 0] + d * t, c + [s * (x1 - .004), 0, 0] + d * t, c + [s * x1, 0, 0] - d * .001, c + [s * x1, 0, 0] - d * .010])
            g = np.array(rows)
            f = np.cross(g[6, 1] - g[5, 0], g[5, 1] - g[6, 0])
            m.grid(k, g, flip=f[1] < 0)
    if "paint" in mat:
        painted(car, draw, mat)
    else:
        draw(car.m, mat)


def apron(car, z0, z1, inner, mat="car_paint", y0=.115, lift=.050, top=None):
    """The low side of a load - lockers, steps and wings in one - whose outer edge is the sprite's outline itself."""
    r = car.st["wheel"]
    ra = r * 1.13
    z = np.unique(np.concatenate([np.linspace(z0, z1, max(8, int((z1 - z0) / .016)))]
                                 + [q + ra * np.cos(np.linspace(0, np.pi, 15)) for q in car.rear]))
    z = z[(z >= z0 - 1e-6) & (z <= z1 + 1e-6)]
    top = 2 * r + lift if top is None else top
    # A load is a box: its side is the outline's broad line, not its pixels. (Following them - the bank van's four
    # bolts a side are a pixel each - the skirt waved, and the handles on it hung in the air over the hollows.)
    from hull import gauss
    zf = np.linspace(z0, z1, 200)
    wf = car.o.width(zf)
    calm = gauss(wf, min(.08 / max(zf[1] - zf[0], 1e-6), 49.0))
    xo = np.interp(z, zf, np.minimum(calm, np.percentile(wf, 85))) - .001
    yb = np.full_like(z, y0)
    for q in car.rear:
        d = np.abs(z - q)
        yb = np.where(d < ra, np.maximum(yb, r + np.sqrt(np.maximum(ra * ra - d * d, 0))), yb)

    def draw(m, k):
        for s in (1, -1):
            xi = np.minimum(inner, xo - .012)
            rows = [(xi, yb), (xo - .004, yb), (xo, yb + .004), (xo, np.full_like(z, top - .012)), (xo - .004, np.full_like(z, top - .004)), (xo - .012, np.full_like(z, top)), (xi, np.full_like(z, top))]
            g = np.stack([np.stack([s * a, b, z], 1) for a, b in rows], 1)
            f = np.cross(g[1, 3] - g[0, 2], g[0, 3] - g[1, 2])[0] * s < 0
            m.grid(k, g, flip=f, crease=(1,))
            for i, d in ((0, FWD), (-1, BACK)):
                m.poly(k, g[i], d)
    # (its top is the last pixel or two of the sprite, half of them the outline: the flat paint, not the art)
    painted(car, draw, mat, up="panel") if "paint" in mat else draw(car.m, mat)
    for q in car.rear:
        for s in (1, -1):
            P.arch_liner(car.m, s, float(car.o.width(q)) - .012, inner - .05, r, q, ra + .001, y0)


def axle(car, z, r, half, w=None, rim="truck"):
    w = car.st["tyre"] if w is None else w
    for s in (1, -1):
        P.wheel(car.m, s * half, r, z, s, r, w, rim)
    sweep(car.m, "car_trim", [(-half + w, r, z), (half - w, r, z)], (0, 1, 0), circle(.010, 6), caps=False)


def tail_end(car, z, half, y=.085, lamp_y=None, bar=True, h=.024):
    """The rear bar, its lamps and the number plate."""
    lamp_y = y + .035 if lamp_y is None else lamp_y
    if bar:
        rounded_box(car.m, "car_bumper", (0, y, z - .008), (2 * half, h, .016), .005, uv=(.5, .5))
    for s in (1, -1):
        P.bar_lamp(car.m, (s * (half - .024), lamp_y, z - .002 if not bar else z - .012), BACK, .015, .010, "car_lamp_rear", bezel="car_trim", depth=.004)
    P.bar_lamp(car.m, (0, y, z - .001), BACK, .021, .0065, "car_lamp", bezel=None, depth=.002)


def rear_doors(car, z, half, y0, y1, kind):
    """Two swinging leaves or one ramp in the back wall, with a dark hold behind them."""
    m = car.m
    d = next((d for d in car.spec.get("door_art") or [] if d["side"] == "rear"), None)
    if d is None:
        return
    n = d["door"]
    m.poly("car_trim", [(-half + .004, y0, z + .0006), (half - .004, y0, z + .0006), (half - .004, y1, z + .0006), (-half + .004, y1, z + .0006)], BACK)
    leaves = [("L", -half / 2, half / 2 - .0015), ("R", half / 2, half / 2 - .0015)] if kind == "rear-swing" else [("L", 0, half)]
    for tag, x, w in leaves:
        name = "door_%d%s" % (n, tag)
        pbox(car, z + .001, z + .0105, w, y0, y1, .003, x, "car_paint_" + name)
        pbox(car, z + .0095, z + .0115, w * .78, y0 + (y1 - y0) * .10, y1 - (y1 - y0) * .10, .001, x, "car_paint_" + name)
        rounded_box(m, "car_chrome_" + name, (x - np.sign(x) * w * .72 if x else 0, y0 + (y1 - y0) * .42, z + .013), (.006 if x else .05, .040 if x else .007, .006), .002)
        e = {"motion": "ramp"} if kind == "ramp" else {"angle": {4: 115.0, 7: 115.0}.get(car.spec["car"], 90.0)}
        for k in ("paint", "chrome"):
            m.extras["car_%s_%s" % (k, name)] = e


def cylinder(car, c, axis, prof, sides=24, mat="car_paint", plan=False, sx=1, sy=1, crease=(), up="plan"):
    if "paint" in mat:
        painted(car, lambda m, k: lathe(m, k, c, axis, prof, sides, sx=sx, sy=sy, crease=crease), mat, plan, up)
    else:
        lathe(car.m, mat, c, axis, prof, sides, sx=sx, sy=sy, crease=crease)


def rod(car, a, b, r, mat="car_paint", n=8):
    a, b = np.asarray(a, float), np.asarray(b, float)
    up = (0, 1, 0) if abs(unit(b - a)[1]) < .9 else (1, 0, 0)
    if "paint" in mat:
        painted(car, lambda m, k: sweep(m, k, [a, b], up, circle(r, n)), mat)
    else:
        sweep(car.m, mat, [a, b], up, circle(r, n))


# ---------------------------------------------------------------- a cab and its load

class Truck(Car):
    def __init__(self, spec, st):
        Car.__init__(self, spec, st)
        r = st["wheel"]
        self.rear = [st["z"](q) for q in st["rear_rows"]] if st.get("rear_rows") else [st["zwr"]]
        st["axles"] = [(st["zwf"], r)]
        self.end = self.o.L / 2
        self.y0 = st["sill"] * st["H"]

    def flank_at(self, z, r):
        w = Car.flank_at(self, z, r)
        return max(w, self.o.W / 2 - .004) if self.st.get("open_wheels") else w

    def dress(self):
        # The tail of a cab carries nothing: lamps, bumper and plate belong to the load.
        st = self.st
        keep = st["tails"], st["plate"], st["exhaust"], st["bumper"]
        st["plate"], st["exhaust"], st["cab_only"] = False, 0, True
        real, P.bumper = P.bumper, lambda m, h, front, *a, **k: real(m, h, front, *a, **k) if front else None
        try:
            Car.dress(self)
        finally:
            P.bumper = real
        st["tails"], st["plate"], st["exhaust"], st["bumper"] = keep

    def lamps_rear(self):
        pass

    def more(self):
        for z in self.rear:
            half = float(self.o.width(z)) - .008 if not self.st.get("rear_half") else self.st["rear_half"] * self.st["cx"]
            axle(self, z, self.st["wheel"], half, self.st["tyre"] * 1.35)
        self.load_z = self.hull.ztl + self.st["tail_d"]
        self.m.load_z = self.load_z         # (belly.ease: behind it the sides are a box's, straight)
        self.st["load"](self)


def bank(c):
    z, cx, e = c.st["z"], c.st["cx"], c.end
    a, b, h, top = z(66), e - .030, 29 * cx, .54
    rails(c, z(60), e - .04)
    pbox(c, a, b, h, .13, top, .020, up="panel")
    pbox(c, a + .03, b - .03, h * .80, top - .004, top + .014, .008, up="load")
    for k, r in enumerate((83, 100, 116.5, 133)):
        for s in (1, -1):
            if abs(z(r) - c.rear[0]) > c.st["wheel"] + .02:
                pbox(c, z(r) - .022, z(r) + .022, .010, .14, .36, .005, s * (h + .006))
            cylinder(c, (s * (h - .004), .42, z(r)), (s, 0, 0), [(.017, 0), (.016, .010), (.010, .016), (.0003, .017)], 12, "car_chrome")
    for r in (90, 121):
        cylinder(c, (0, top + .012, z(r)), UP, [(.098, 0), (.096, .012), (.080, .030), (.045, .044), (.0004, .050)], 24, plan=True, up="dome")
        cylinder(c, (0, top + .012, z(r)), UP, [(.106, 0), (.106, .008), (.097, .009)], 24, "car_chrome")
    apron(c, a + .004, b - .002, h - .02)
    rear_doors(c, b, h * .86, .17, top - .06, "rear-swing")
    tail_end(c, e, c.o.W / 2 * .92, .095, .135)


def swat(c):
    z, cx, e = c.st["z"], c.st["cx"], c.end
    a, b, h, top = z(72.5), e - .028, 32 * cx, .54
    rails(c, z(66), e - .04)
    pbox(c, a, b, h, .13, top, .028, up="load")
    pbox(c, a + .02, b - .02, 8 * cx, top - .004, top + .010, .006, up="white")
    for s in (1, -1):
        pbox(c, a + .03, b - .03, 4.6 * cx, top - .004, top + .004, .002, s * 14.5 * cx, up="blue")
    battens(c, [z(84), z(100)], h, .16, top - .07)
    for s in (1, -1):
        for k, mat in ((120, "car_beacon_red"), (133, "car_beacon_blue")):
            pbox(c, z(k) - .020, z(k) + .020, .016, top - .010, top + .024, .008, s * 21 * cx, mat)
        rod(c, (s * 28 * cx, top + .008, z(80)), (s * 28 * cx, top + .008, z(112)), .004, "car_chrome")
        for k in (80, 112):
            rod(c, (s * 28 * cx, top - .004, z(k)), (s * 28 * cx, top + .008, z(k)), .003, "car_chrome")
    apron(c, a + .004, b - .002, h - .02)
    rear_doors(c, b, h * .84, .17, top - .07, "rear-swing")
    tail_end(c, e, c.o.W / 2 * .92, .095, .135)


def boxtruck(c):
    z, cx, e = c.st["z"], c.st["cx"], c.end
    a, b, h, top = z(88), e - .024, 30 * cx, .60
    rails(c, z(76), e - .03)
    pbox(c, a, b, h, .175, top, .012)
    battens(c, np.linspace(a + .05, b - .05, 8), h, .18, top - .012, t=.005, roof=False)
    for x in (-12, 0, 12):
        pbox(c, z(104), b - .01, .006, top - .003, top + .006, .003, x * cx)
    pbox(c, z(84.5), z(100), 17 * cx, top - .03, top + .022, .010)
    for s in (1, -1):
        cylinder(c, (s * 8 * cx, top + .020, z(97)), UP, [(.022, 0), (.020, .007), (.0003, .009)], 14, "car_trim")
    apron(c, a + .004, b - .002, h - .03, "car_trim", .13, .034)
    rear_doors(c, b, h * .90, .20, top - .03, "rear-swing")
    tail_end(c, e, h, .10, .14)


def fire(c):
    z, cx, e = c.st["z"], c.st["cx"], c.end
    m = c.m
    rails(c, z(66), e - .03)
    # pump: a narrower house with the monitor on top and gear at its sides
    pbox(c, z(75), z(123), 21 * cx, .12, .52, .020, up="panel")
    for s in (1, -1):
        for a, b in ((78, 94), (98, 122)):
            pbox(c, z(a), z(b), 7 * cx, .13, .40, .008, s * 24 * cx, "car_trim")
            pbox(c, z(a) + .012, z(b) - .012, .004, .29, .37, .002, s * 31 * cx, "car_chrome")
            for q in np.linspace(z(a) + .035, z(b) - .035, 2):
                cylinder(c, (s * 31.4 * cx, .33, q), (s, 0, 0), [(.018, 0), (.018, .006), (.012, .008), (.0003, .009)], 12, "car_chrome")
    p = np.array([0, .52, z(107)])
    cylinder(c, p, UP, [(.092, -.004), (.092, .014), (.074, .018), (.070, .006)], 24, "car_chrome", crease=(1, 2))
    cylinder(c, p, UP, [(.072, .007), (.0004, .007)], 24, "car_trim")
    cylinder(c, p, UP, [(.034, .006), (.034, .026), (.022, .034), (.020, .060), (.0004, .062)], 16, "car_paint_turret")
    sweep(m, "car_chrome_turret", [p + UP * .055 + [0, 0, .035], p + UP * .062, p + UP * .078 - [0, 0, .11]], UP, circle(.0105, 10), scale=[.9, 1.0, .62])
    # body
    a, b, h, top = z(127), e - .024, 31 * cx, .46
    pbox(c, a, b, h, .13, top, .014, up="panel")
    pbox(c, a + .01, b - .01, h + .001, top - .035, top - .025, .002, 0, "car_chrome")
    n = 5
    q = np.linspace(a + .02, b - .02, n + 1)
    for k in range(n):
        for s in (1, -1):
            zc = (q[k] + q[k + 1]) / 2
            y0 = .275
            pbox(c, q[k] + .006, q[k + 1] - .006, .003, y0, top - .055, .002, s * (h + .001), "car_paint")
            rounded_box(m, "car_chrome", (s * (h + .006), (y0 + top - .055) / 2, zc), (.005, .006, .030), .002)
    # ladder
    y = top + .040
    for s in (1, -1):
        for x in (18, 6.5):
            sweep(m, "car_chrome", [(s * x * cx, y, z(133)), (s * x * cx, y, b + .012)], UP, rrect(.005, .009, .002, 1))
        for k in (z(136), b - .06):
            rod(c, (s * 18 * cx, top - .005, k), (s * 18 * cx, y, k), .006, "car_trim")
    for k in np.linspace(z(136), b, 22):
        sweep(m, "car_chrome", [(-18 * cx, y, k), (18 * cx, y, k)], UP, circle(.0036, 5), caps=False)
    for s in (1, -1):
        for r in (130, 150):
            X_ = (s * 26 * cx, top - .002, z(r))
            cylinder(c, X_, UP, [(.018, 0), (.018, .014), (.012, .026), (.0003, .029)], 14, "car_beacon_amber")
        # the two great square lamps that fill the cab's roof, each with a bar across its middle
        y0 = min(c.hull.top_y(s * q * cx, z(r))[0][1] for q in (13, 27) for r in (43, 56))
        y1 = max(c.hull.top_y(s * 12 * cx, z(r))[0][1] for r in (43, 50, 56))
        pbox(c, z(40.5), z(58.5), 9.6 * cx, y0 - .010, y1 + .006, .006, s * 19.6 * cx, "car_trim")
        for a, b in ((41.5, 48.6), (50.4, 57.5)):
            pbox(c, z(a), z(b), 8.4 * cx, y0, y1 + .022, .010, s * 19.6 * cx, "car_beacon_red")
    apron(c, z(75), b - .002, 19 * cx, lift=.040)
    tail_end(c, e, h, .10, .17)


def garbage(c):
    z, cx, e = c.st["z"], c.st["cx"], c.end
    m = c.m
    rails(c, z(70), e - .04)
    h, a, b = 28 * cx, z(78), z(155)
    top = .60
    pbox(c, a, z(106), h, .15, top, .022)
    for x in (-13, 0, 13):       # the three pressed blisters on the front of the hopper
        painted(c, lambda M, k, x=x: sweep(M, k, [(x * cx, top - .012, z(83)), (x * cx, top + .008, z(92)), (x * cx, top + .008, z(101))], UP, rrect(4.6 * cx, .022, .018, 3), round_ends=3))
    for s in (1, -1):            # open tub behind it
        pbox(c, z(105), b, .014, .15, top - .02, .010, s * (h - .014))
        rod(c, (s * (h - .012), top - .016, z(104)), (s * (h - .012), top - .016, b), .013)
    pbox(c, z(105), b, h - .02, .15, .30, .006, 0, "car_trim")
    pbox(c, b - .02, b + .004, h, .15, .34, .008)
    for k in range(7):           # the packer's tines
        x = (k - 3) * h * .27
        sweep(m, "car_trim", [(x, top - .06, z(108)), (x, top - .02, z(119)), (x, .46, z(134)), (x * .93, .32, z(148))], UP, circle(.011, 6), scale=[1, 1.1, 1, .6])
    for s in (1, -1):
        rod(c, (s * h * .55, top - .05, z(105)), (s * h * .55, top - .03, z(120)), .014, "car_chrome")
    rod(c, (-h * .9, top - .03, z(118)), (h * .9, top - .03, z(118)), .016, "car_chrome")
    apron(c, a + .004, b - .002, h - .03)
    for x in np.linspace(-.8, .8, 9) * h:
        rod(c, (x, .115, b), (x, .115, e - .008), .004, "car_trim", 5)
    for q in np.linspace(b + .02, e - .01, 3):
        rod(c, (-h * .82, .115, q), (h * .82, .115, q), .005, "car_trim", 5)
    tail_end(c, z(158.5), h + .012, .125, .165)
    for s in (1, -1):
        cylinder(c, (s * 32 * cx, .16, z(162)), BACK, [(.026, -.05), (.030, .0), (.022, .006), (.0003, .006)], 14, "car_chrome")


def tow(c):
    z, cx, e = c.st["z"], c.st["cx"], c.end
    m = c.m
    rails(c, z(60), z(145), half=.060)
    h = 32 * cx
    for s in (1, -1):            # two decks with the gap for the wheels it lifts
        pbox(c, z(88), e - .020, 11.5 * cx, .19, .262, .008, s * 20.5 * cx)
        pbox(c, z(94), z(126), 9 * cx, .261, .264, .001, s * 21 * cx, "car_trim")
        rod(c, (s * 31.5 * cx, .27, z(90)), (s * 31.5 * cx, .27, e - .016), .007)
        cylinder(c, (s * 11 * cx, .155, z(77)), BACK, [(.0003, -.075), (.030, -.066), (.034, -.05), (.034, .05), (.030, .066), (.0003, .075)], 14, "car_paint")
        rod(c, (s * 20 * cx, .25, z(90)), (s * 8 * cx, .40, z(82)), .008)
        rod(c, (s * 18 * cx, .25, z(103)), (0, .42, z(118)), .009)
    pbox(c, z(84), z(92), 24 * cx, .15, .25, .010)
    pbox(c, z(94), z(112), 8 * cx, .24, .32, .010, 0, "car_trim")
    cylinder(c, (0, .33, z(102)), (1, 0, 0), [(.0004, -.045), (.028, -.045), (.028, .045), (.0004, .045)], 14, "car_chrome", crease=(1, 2))
    painted(c, lambda M, k: sweep(M, k, [(0, .30, z(72)), (0, .43, z(119))], UP, rrect(.012, .018, .004, 1)))
    cylinder(c, (0, .43, z(119)), (1, 0, 0), [(.0004, -.012), (.024, -.012), (.018, 0), (.024, .012), (.0004, .012)], 16, "car_chrome", crease=(1, 3))
    rod(c, (0, .425, z(121)), (0, .24, z(121)), .0035, "car_chrome", 5)
    sweep(m, "car_chrome", [(0, .245, z(121)), (.012, .232, z(121)), (.008, .215, z(121)), (-.008, .214, z(121)), (-.012, .226, z(121))], (0, 0, 1), circle(.0045, 6))
    pbox(c, z(128), z(146), .030, .11, .15, .006, 0, "car_trim")
    apron(c, z(84), z(140), 22 * cx, lift=.004)
    X.beacon(c, 0, z(50))
    for s in (1, -1):
        P.bar_lamp(m, (s * 20 * cx, .225, e - .020), BACK, .030, .009, "car_lamp_rear", bezel="car_trim", depth=.003)
    P.bar_lamp(m, (-20 * cx, .205, e - .020), BACK, .021, .0065, "car_lamp", bezel=None, depth=.002)


def tractor(c):
    z, cx, e = c.st["z"], c.st["cx"], c.end
    m, r = c.m, c.st["wheel"]
    rails(c, z(62), e - .012, half=.085, h=.045)
    h = c.o.W / 2
    pbox(c, z(76), z(82), 24 * cx, .12, .24, .010, 0, "car_trim")
    zc = z(106)
    cylinder(c, (0, .205, zc), UP, [(.0004, -.045), (.112, -.045), (.118, -.036), (.118, .0), (.110, .006), (.030, .006), (.026, .000), (.0004, .0)], 26, "car_trim", crease=(3, 5))
    rounded_box(m, "car_trim", (0, .212, zc + .075), (.026, .005, .085), .002)
    for k in (.055, .085):
        cylinder(c, (0, .211, zc), UP, [(k, 0), (k + .003, .002), (k + .006, 0)], 24, "car_chrome")
    apron(c, z(86), e - .020, h - .095, lift=.030)
    for s in (1, -1):
        # The stacks end just over the cab's roof, so that a ceiling clears them wherever it clears the cab, and stand
        # close to its back wall: the corner of a turning trailer sweeps .422 round the hitch (Car.cpp: 30/64 behind
        # the cab's middle), and they are .427 away from it.
        x, zs, top = s * 27 * cx, 30 / 64 - np.sqrt(.438 ** 2 - (27 * cx) ** 2), c.st["H"] + .020
        for y0, y1, rr in ((.18, top - .075, .011), (top - .075, top, .009)):
            rod(c, (x, y0, zs), (x, y1, zs), rr, "car_chrome", 10)
        rod(c, (x, top - .082, zs), (x, top - .070, zs), .0125, "car_chrome", 10)
        cylinder(c, (s * (float(c.o.width(z(80))) - .038), .13, z(80)), BACK, [(.0003, -.06), (.034, -.055), (.036, -.045), (.036, .045), (.034, .055), (.0003, .06)], 14, "car_chrome")
    tail_end(c, e, h * .80, .10, .135)


def food_body(c, prop):
    z, cx, e = c.st["z"], c.st["cx"], c.end
    a, b, h, top = z(65), e - .024, 39 * cx, .42
    rails(c, z(58), e - .03)
    pbox(c, a, b, h, .115, top, .014, up="roof")
    for s in (1, -1):            # the counter hatch with its striped awning
        pbox(c, z(80), z(134), .003, .25, .365, .002, s * (h + .001), "car_trim")
        pbox(c, z(79), z(135), .010, .235, .248, .003, s * (h + .006), "car_chrome")
        g = np.array([[(s * (h - .002), .390, q), (s * (c.o.W / 2 - .002), .352, q), (s * (c.o.W / 2 - .002), .339, q)] for q in np.linspace(z(76), z(138), 17)])
        flip = np.cross(g[1, 0] - g[0, 0], g[0, 1] - g[0, 0])[1] < 0
        for q in range(16):         # its stripes, as the sprite's edges show them
            p = g[q:q + 2]
            c.m.grid("car_paint", p, uv=c.sheet("awning" if q % 2 else "stripe", p.reshape(-1, 3)).reshape(2, 3, 2), flip=flip)
    apron(c, a + .004, b - .002, h - .03)
    tail_end(c, e, h * .94, .10, .15)
    if prop:
        prop(c, top)


def hotdog(c, top):
    z, cx = c.st["z"], c.st["cx"]
    m = 27

    def bun(M, n, pts, k):
        """The bun lies on the roof of the cab, not in it: its underside came through the ceiling over the driver."""
        t = Mesh()
        sweep(t, n, pts, UP, circle(.076, 24, .090), scale=k)
        for p, nn, u in t.parts[n]:
            p = p.copy()
            for q in np.where((p[:, 2] < c.hull.ztl + c.st["tail_d"]) & (p[:, 1] < top + .055))[0]:
                hit = c.hull.surface.cast((p[q, 0], 5.0, p[q, 2]), (0, -1, 0))
                if hit:
                    p[q, 1] = max(p[q, 1], hit[0][1] - .003)
            M.tris(n, p, nn, u)
    for s in (1, -1):            # the bun
        t = .5 - .5 * np.cos(np.linspace(0, np.pi, m))      # closer together at the round ends
        pts = np.stack([np.full(m, s * 17 * cx), np.full(m, top + .055), z(48) + (z(158) - z(48)) * t], 1)
        k = np.sqrt(np.clip(1 - np.abs(2 * t - 1) ** 6, .0004, 1))
        painted(c, lambda M, n: bun(M, n, pts, k), plan=True, up="bun")
    n = 31
    t = .5 - .5 * np.cos(np.linspace(0, np.pi, n))
    pts = np.stack([np.zeros(n), top + .110 + .018 * np.sin(np.pi * t), z(38) + (z(165) - z(38)) * t], 1)
    k = np.sqrt(np.clip(1 - np.abs(2 * t - 1) ** 7, .0004, 1))
    painted(c, lambda M, q: sweep(M, q, pts, UP, circle(.062, 24), scale=k), plan=True, up="sausage")
    f = np.linspace(0, 1, 81)
    x = 8.5 * cx * np.sin(f * np.pi * 4.6 + .9)
    y = top + .110 + .018 * np.sin(np.pi * np.clip(.1 + .8 * f, 0, 1)) + np.sqrt(np.maximum(.062 ** 2 - x ** 2, 0)) + .001
    must = np.stack([x, y, np.linspace(z(53), z(151), 81)], 1)
    painted(c, lambda M, q: sweep(M, q, must, UP, circle(.0105, 9), round_ends=2), plan=True, up="mustard")
    for s in (1, -1):
        pbox(c, z(90), z(96), .10, top - .004, top + .010, .004, s * .06, "car_trim")


def icecream(c, top):
    z, cx = c.st["z"], c.st["cx"]
    n = 15
    q = np.linspace(z(98), z(160), n)
    r = np.linspace(24.5, 6.5, n) * cx
    pts = np.stack([np.zeros(n), top + r * .62, q], 1)
    painted(c, lambda M, k: sweep(M, k, pts, UP, circle(1.0, 32, .80), scale=r), plan=True, up="cone")
    for zc, rr, up in ((84, 31, .53), (72, 25, .68), (60, 19, .78), (50, 10, .84)):
        a = rr * cx
        ball = [(max(a * np.sin(q), .0004), -a * .70 * np.cos(q)) for q in np.linspace(0, np.pi, 13)]
        painted(c, lambda M, k: lathe(M, k, (0, top + a * up, z(zc) + .01), UP, ball, 32, sy=.74, sx=1), plan=True, up="scoop")


ROWS = {}


def row(n, family, ws, cab, roof, hood, **kw):
    kw.update(family=family, ws=ws, rs=None, cab=cab, roof=roof, hood=hood)
    ROWS[n] = kw


CAB = dict(tail_from_sprite=False, tail_in=.0, tail_d=.016, tail_exp=.35, tail_c=.17, tail_glass=(.13, .68, .86, .010), quarter=False, rim="truck",
           glass_frame="car_trim", quarter_min=.10, wheel=.082, tyre=.050)
# A lorry's face in relief: a bonnet that stands out of lower, rounder wings, and a deep bumper clear of both.
FACE = dict(valley_f=.44, fend_nose=.41, fend_f=.49, fend_round=.032, hood_crown=.05, bumper=("car_chrome", .14, .050, .024), bumper_gap=.010)
BLIND = dict(CAB, tail_glass=None)      # the load stands right behind the cab: a rear window showed nothing but its dark front wall
row(4, "van", (22, 28, 6), 36, 32, (22, 30), cab_end=62.5, load=bank, H=.48, H_all=.61, split_front=.008, grille=MOUTH(.118, .215, .45, 6), **FACE, lamps=("round", .019, .36, .74), **BLIND)
row(52, "van", (28, 36, 5), 36, 32, (23, 31), cab_end=71.5, load=swat, H=.48, H_all=.60, split_front=.016, grille=MOUTH(.112, .215, .44, 6), **FACE, lamps=("round", .018, .34, .76), extras=("roof_pods",), **BLIND)
row(7, "van", (46.5, 51.5, 3), 27, 23, (9.5, 24), hood_rows=((20, 11), (30, 16.5), (38, 21.5)), cab_end=83, load=boxtruck, H=.50, H_all=.62, split_front=.005, grille=("shell", .068, .080, .69, 8, .20), nose_h=.62, cowl_h=.67,
    hood_crown=.10, nose_rake=.10, nose_in=.050, nose_d=.060, nose_exp=.80, valley_f=.36, valley_c=.50, fend_nose=.27, fend_f=.43, fend_m=.52, fend_round=.040, bumper=("car_chrome", .15, .050, .026), bumper_gap=.016, strips=((0, 19, 36, .007, .006),), plain_hood=True, lamps=("stand", .025, 15, 18.5), open_wheels=True, **dict(BLIND, wheel=.108, tyre=.058))
row(17, "van", (30.5, 35, 4), 33, 27, (20, 30), cab_end=72, load=fire, H=.56, H_all=.60, split_front=.006, grille=MOUTH(.115, .205, .44, 7), **FACE, lamps=("round", .021, .40, .74), **dict(BLIND, wheel=.108, tyre=.056))
row(21, "van", (40.5, 45, 3), 24, 19, (16, 24), cab_end=77, load=garbage, H=.52, H_all=.62, split_front=.005, grille=("shell", .078, .088, .68, 5, .19), nose_rake=.22, valley_f=.44, fend_nose=.40, fend_f=.49, fend_round=.035, bumper=("car_chrome", .15, .048, .024), bumper_gap=.010, lamps=("round", .026, .36, .78), nose_h=.60,
    cowl_h=.65, **dict(BLIND, wheel=.104, tyre=.056))
row(58, "van", (25, 28.5, 2), 32, 27, (20, 28), cab_end=66, load=tow, H=.48, H_all=.53, split_front=.005, grille=MOUTH(.120, .21, .47, 7), **FACE, lamps=("round", .020, .42, .74), nose_h=.58, cowl_h=.64, **CAB)
row(63, "van", (31.5, 36, 3), 31, 27, (18, 29), cab_end=72, load=tractor, H=.54, H_all=.70, split_front=.006, grille=("shell", .090, .100, .68, 9, .20), nose_rake=.24, valley_f=.44, fend_nose=.40, fend_f=.49, fend_round=.035, bumper=("car_chrome", .15, .052, .026), bumper_gap=.010, lamps=("round", .028, .36, .82), nose_h=.60,
    extras=("roof_domes",), kit=("hinges", "visor", "cowl", "bonnet_louvres", "rivets", "hooks", "grab", "west", "markers"), **dict(CAB, wheel=.092, tyre=.056))
row(64, "van", (27, 36, 3), 32, 28, (22, 30), cab_end=73.5, load=tractor, H=.56, H_all=.70, split_front=.014, grille=MOUTH(.120, .20, .47, 9), **FACE, lamps=("round", .026, .34, .80), nose_h=.60,
    extras=("roof_tanks",), kit=("hinges", "visor", "cowl", "bonnet_louvres", "rivets", "hooks", "grab", "west", "markers"), **dict(CAB, wheel=.092, tyre=.056))
for _n in (23, 24, 25, 26, 27, 85):
    row(_n, "van", (25.5, 30, 3), 38, 34, (21, 30), cab_end=63.5, load=(lambda f: lambda c: food_body(c, f))({27: icecream}.get(_n, hotdog)), H=.44, H_all=.58,
        split_front=.0125, grille=MOUTH(.122, .215, .45, 6), **FACE, lamps=("round", .019, .40, .74), **dict(BLIND, wheel=.080))
row(73, "van", (31, 36, 7), 31, 26, (17, 29), cab_end=72, load=tractor, H=.46, H_all=.50, wreck=True, wheel_rows=(26, 100), **dict(CAB, wheel=.092, tyre=.056))
row(79, "van", (46, 52, 4), 29, 25, (15, 25), cab_end=82, load=boxtruck, H=.46, H_all=.56, wreck=True, wheel_rows=(30, 160), open_wheels=True, **dict(CAB, wheel=.108, tyre=.058))


# ---------------------------------------------------------------- without a cab: rails, trailers, tracks

class Whole(object):
    """The little of a Car that the parts above ask for."""

    def __init__(self, spec, H, wheel=.095, tyre=.055, wreck=False):
        self.spec, self.m, self.o = spec, Mesh(), Outline2D(spec, slack=1.2)
        L, W = self.o.L, self.o.W
        aw, ah = spec["art_px"]
        self.st = dict(H=H, wheel=wheel, tyre=tyre, wreck=wreck, z=lambda r: -L / 2 + r * L / ah, cx=W / aw, cz=L / ah)
        self.sheet, self.end, self.load_z, self.rear = Sheet(spec["car"]), L / 2, -9.0, []
        self.half = W / 2

    def doors(self):
        import car
        return car.doors_of(self.spec)

    def done(self):
        if self.st["wreck"]:
            X.burn(self)
        Car.fit(self)
        return self.m


def tube(c, z0, z1, section, mat="car_paint", ends=.03, plan=False, up="plan"):
    """A closed section [(x, y)] run along the vehicle with rounded ends."""
    sec = np.asarray(section, float)
    mid = np.array([0, (sec[:, 1].min() + sec[:, 1].max()) / 2])
    t = np.linspace(0, np.pi / 2, 5)
    inset = [1 - ends * (1 - np.sin(a)) / np.abs(sec[:, 0]).max() for a in t]
    off = [ends * (1 - np.cos(a)) for a in t]
    zs = [z0 + d for d in off] + [z1 - d for d in off[::-1]]
    ks = inset + inset[::-1]
    def draw(m, k):
        g = np.array([[(mid[0] + (x - mid[0]) * q, mid[1] + (y - mid[1]) * q, z) for x, y in sec] for z, q in zip(zs, ks)])
        a, b = g[5, 1] - g[4, 0], g[4, 1] - g[5, 0]
        flip = np.cross(a, b) @ (g[4, 0] - [mid[0], mid[1], zs[4]]) < 0
        m.grid(k, g, close_v=True, flip=flip)
        m.poly(k, g[0], (0, 0, -1)); m.poly(k, g[-1], (0, 0, 1))
    if "paint" in mat:
        painted(c, draw, mat, plan, up)
    else:
        draw(c.m, mat)


def arch_section(half, y0, y1, rise, r=.03, n=12):
    """Straight sides under a bowed roof: y1 = the eaves, y1 + rise = the crown."""
    x = np.cos(np.linspace(0, np.pi, 2 * n + 1))        # closer together at the eaves, where the roof bends
    e = np.sqrt(np.clip(1 - np.abs(x) ** 2.6, 0, 1))
    pts = [(half * .94, y0), (half, y0 + .02), (half, (y0 + y1) / 2)] + [(half * q, y1 + rise * k) for q, k in zip(x, e)]
    return np.array(pts + [(-half, (y0 + y1) / 2), (-half, y0 + .02), (-half * .94, y0)])


def bogie(c, z, half, r=.075, gap=.095):
    for s in (1, -1):
        axle(c, z + s * gap, r, half, .035, "steel")
        rounded_box(c.m, "car_trim", (s * (half - .012), r + .012, z), (.022, .034, gap * 2 + .13), .008)
        for k in (-1, 1):
            cylinder(c, (s * (half - .003), r, z + k * gap), (s, 0, 0), [(.020, -.02), (.020, .004), (.014, .008), (.0003, .008)], 10, "car_trim")
    rounded_box(c.m, "car_trim", (0, r + .015, z), (half * 1.5, .030, .06), .006)


def buffers(c, z0, z1, xs, y=.16):
    for z, d in ((z0, FWD), (z1, BACK)):
        for s in (1, -1):
            cylinder(c, (s * xs, y, z), d, [(.016, -.06), (.016, -.012), (.040, -.010), (.042, -.004), (.034, 0), (.0003, .0)], 16, "car_trim", crease=(1, 2))
        rounded_box(c.m, "car_trim", (0, y - .012, z - d[2] * .04), (.034, .026, .08), .006)


def slide_doors(c, half, y0, y1, glass=True, colour="body"):
    """Leaves hung on the outside of the wall, over a dark doorway."""
    for d in c.doors():
        n, s, m = d["index"], d["side"], c.m
        a, b = d["z0"] + .004, d["z1"] - .004
        x = s * (half + .0045)
        m.poly("car_trim", [(s * (half + .0008), y0, a + .004), (s * (half + .0008), y0, b - .004), (s * (half + .0008), y1, b - .004), (s * (half + .0008), y1, a + .004)], (s, 0, 0))
        pbox(c, a, b, .0035, y0, y1, .002, x, "car_paint_door_%d" % n, plan=True, up=colour)
        if glass:
            k = max(1, int(round((b - a) / .16)))
            q = np.linspace(a, b, k + 1)
            yy = y0 + (y1 - y0) * .52
            for i in range(k):
                pbox(c, q[i] + .014, q[i + 1] - .014, .0012, yy, y1 - .024, .001, s * (half + .0082), "car_trim_door_%d" % n)
                pbox(c, q[i] + .018, q[i + 1] - .018, .0012, yy + .004, y1 - .028, .001, s * (half + .0090), "car_glass_door_%d" % n)
        rounded_box(m, "car_chrome_door_%d" % n, (s * (half + .011), y0 + (y1 - y0) * .42, b - .02), (.005, .034, .006), .002)
        for k in ("paint", "trim", "glass", "chrome"):
            if "car_%s_door_%d" % (k, n) in m.parts:
                m.extras["car_%s_door_%d" % (k, n)] = door_extras(d)
        rounded_box(m, "car_trim", (s * (half + .006), y1 + .006, (a + b) / 2), (.010, .008, (b - a) * 1.04), .002)


def end_face(c, z, d, half, y, lamps=True, rear=False, window=None):
    if window:
        x, y0, y1 = window
        for s in (1, -1):
            pbox(c, z - .003, z + .003, x * .47, y0, y1, .0025, s * x * .53, "car_trim")
            pbox(c, z + d[2] * .002 - .003, z + d[2] * .002 + .003, x * .43, y0 + .005, y1 - .005, .002, s * x * .53, "car_glass")
    for s in (1, -1):
        P.lamp(c.m, np.array([s * half, y, z]), d, .018, "car_lamp_rear" if rear else "car_lamp", back=.8)


def boxcar(spec):
    c = Whole(spec, .62)
    z, cx = c.st["z"], c.st["cx"]
    for o in (0, 126):
        a, b, h = z(o + 9), z(o + 119), 36 * cx
        tube(c, a, b, arch_section(h, .15, .47, .055), ends=.018, up="panel")
        apron(c, a + .004, b - .004, h - .06, y0=.16, top=.225)
        tube(c, z(o + 19), z(o + 111), arch_section(17 * cx, .50, .56, .035), ends=.02, up="ridge", plan=True)
        battens(c, np.linspace(a + .05, b - .05, 7), h, .16, .47, t=.008, w=.012)
        for r in (35, 56):
            for y in (.22, .40):
                pbox(c, z(o + r) - .010, z(o + r) + .010, c.half - .001, y - .008, y + .008, .003, 0, "car_trim")
            for s in (1, -1):
                rod(c, (s * (c.half - .008), .20, z(o + r)), (s * (c.half - .008), .42, z(o + r)), .007, "car_chrome")
        for s in (1, -1):
            pbox(c, (a + b) / 2 - .10, (a + b) / 2 + .10, .005, .17, .44, .003, s * (h + .006))
            rounded_box(c.m, "car_chrome", (s * (h + .013), .30, (a + b) / 2 + .075), (.006, .05, .008), .002)
        rounded_box(c.m, "car_trim", (0, .125, (a + b) / 2), (2 * h * .92, .05, b - a - .02), .008)
        for q in (z(o + 32), z(o + 97)):
            axle(c, q, .080, h - .012, .04, "steel")
        for k in (30, 48, 66, 84):
            cylinder(c, (0, .594, z(o + k + 8)), UP, [(.022, -.006), (.022, .006), (.0004, .009)], 12, "car_chrome")
        buffers(c, z(o + 2), z(min(o + 127, 254)), 25 * cx)
    end_face(c, z(8.6), FWD, 26 * cx, .34)
    end_face(c, z(245.4), BACK, 26 * cx, .34, rear=True)
    return c.done()


def loco(spec):
    c = Whole(spec, .64)
    z, cx = c.st["z"], c.st["cx"]
    a, b, h = z(12), z(243), 37 * cx
    tube(c, a, b, arch_section(h, .15, .45, .13), ends=.055, up="roof")
    tube(c, z(77), z(177), arch_section(8.5 * cx, .56, .60, .018), "car_chrome", ends=.02)
    for r in (54, 93, 159, 197):        # the hoops round the body
        sec = arch_section(h + .010, .17, .455, .135)[2:-2]
        for d in (-.009, .009):
            sweep(c.m, "car_trim", [(x, y, z(r) + d) for x, y in sec], (0, 0, 1), circle(.008, 6))
    for o in (0, 1):
        for k in range(5):
            q = z(26 + k * 5) if not o else z(229 - k * 5)
            rounded_box(c.m, "car_trim", (0, .574, q), (.10, .016, .014), .003)
        for s in (1, -1):
            for r in (109, 124, 141):
                if not o:
                    cylinder(c, (s * 12.5 * cx, .572, z(r)), UP, [(.014, -.01), (.014, .008), (.007, .013), (.0004, .014)], 12, "car_chrome")
    apron(c, z(7), z(249), h - .06, "car_trim", .135, top=.168)
    slide_doors(c, h, .17, .45)
    n = 4
    q = np.linspace(-.27, .24, n + 1)
    for s in (1, -1):
        for i in range(n):
            pbox(c, q[i] + .010, q[i + 1] - .010, .002, .31, .42, .001, s * (h + .001), "car_trim")
            pbox(c, q[i] + .015, q[i + 1] - .015, .002, .315, .415, .001, s * (h + .002), "car_glass")
    rounded_box(c.m, "car_trim", (0, .13, 0), (2 * h * .9, .05, b - a - .06), .01)
    bogie(c, z(64), h - .010); bogie(c, z(192), h - .010)
    end_face(c, a - .001, FWD, 24 * cx, .24, window=(.15, .34, .46))
    end_face(c, b + .001, BACK, 24 * cx, .24, rear=True, window=(.15, .34, .46))
    buffers(c, z(3), z(252), 25 * cx)
    return c.done()


def coach(spec):
    """The engine with its driver behind a long bonnet."""
    c = Whole(spec, .64)
    z, cx = c.st["z"], c.st["cx"]
    h = 35.5 * cx
    tube(c, z(6), z(243), arch_section(h, .15, .27, .04), ends=.04)
    tube(c, z(16), z(84), arch_section(17 * cx, .25, .40, .09), ends=.045, up="bonnet", plan=True)
    apron(c, z(10), z(240), h - .06, "car_trim", .150, top=.185)
    ch = 23.5 * cx
    tube(c, z(74), z(233), arch_section(ch, .26, .48, .13), ends=.06, up="cab", plan=True)
    for k in range(5):
        rounded_box(c.m, "car_trim", (0, .489, z(42 + k * 5)), (.10, .012, .014), .003)
    for s in (1, -1):
        pbox(c, z(74) - .003, z(74) + .008, .050, .47, .56, .003, s * .060, "car_trim")
        pbox(c, z(74) - .005, z(74) + .006, .046, .475, .555, .003, s * .060, "car_glass")
        q = np.linspace(z(86), z(152), 5)
        for i in range(4):
            pbox(c, q[i] + .010, q[i + 1] - .010, .002, .35, .46, .001, s * (ch + .001), "car_trim")
            pbox(c, q[i] + .014, q[i + 1] - .014, .002, .354, .456, .001, s * (ch + .002), "car_glass")
        for r in np.linspace(24, 170, 9):
            cylinder(c, (s * (h - .004), .235, z(r)), (s, 0, 0), [(.012, 0), (.012, .010), (.006, .014), (.0003, .015)], 10, "car_chrome")
        rod(c, (s * 13 * cx, .345, z(12)), (s * 13 * cx, .345, z(17)), .012, "car_chrome")
        for r in (104, 126, 150, 172, 196):
            cylinder(c, (s * 7 * cx, .602, z(r)), UP, [(.008, -.008), (.008, .008), (.0004, .010)], 8, "car_chrome")
    slide_doors(c, ch, .28, .49, colour="cab")
    tube(c, z(92), z(230), arch_section(3 * cx, .600, .612, .006), "car_chrome", ends=.01)
    rounded_box(c.m, "car_trim", (0, .13, 0), (2 * h * .9, .05, z(236) - z(12)), .01)
    pbox(c, z(3), z(14), 26 * cx, .10, .24, .012, 0, "car_trim")
    bogie(c, z(64), h - .010); bogie(c, z(192), h - .010)
    end_face(c, z(15.5), FWD, 11 * cx, .36)
    end_face(c, z(5.6), FWD, 28 * cx, .23)
    end_face(c, z(243.4), BACK, 28 * cx, .22, rear=True)
    buffers(c, z(1.5), z(253), 25 * cx)
    return c.done()


def flatbed(spec):
    c = Whole(spec, .40)
    z, cx = c.st["z"], c.st["cx"]
    h = float(np.median(c.o.half)) - .004
    a, b = z(9), z(247)
    h -= .012
    pbox(c, a, b, h, .175, .225, .010)
    apron(c, z(4), z(252), h - .05, y0=.180, top=.232)
    pbox(c, a + .02, b - .02, h - .03, .222, .229, .002, 0, "car_trim")
    for s in (1, -1):
        rounded_box(c.m, "car_trim", (s * .09, .145, 0), (.03, .06, b - a - .1), .006)
        for r in np.linspace(20, 236, 8):
            rounded_box(c.m, "car_trim", (s * (h - .008), .26, z(r)), (.012, .10, .016), .003)
        rod(c, (s * (h - .008), .305, z(20)), (s * (h - .008), .305, z(236)), .006, "car_chrome")
    for q in (a + .012, b - .012):
        pbox(c, q - .008, q + .008, h - .02, .22, .34, .005)
    bogie(c, z(64), h - .02); bogie(c, z(192), h - .02)
    end_face(c, a - .001, FWD, h - .05, .20)
    end_face(c, b + .001, BACK, h - .05, .20, rear=True)
    buffers(c, z(2), z(254), 25 * cx)
    return c.done()


def undercarriage(c, h):
    """A semitrailer's rear axles, its landing legs and its king pin plate."""
    r = c.st["wheel"]
    zr = -c.spec["table"]["rear_wheel"] / 64.0
    zf = -c.spec["table"]["front_wheel"] / 64.0
    for d in (-r * 1.08, r * 1.08):
        axle(c, zr + d, r, h - .004, .085)
        mudguard(c, zr + d, r, h - .09, h - .001, "car_trim", 25, 155, lift=.008)
    for s in (1, -1):
        rounded_box(c.m, "car_trim", (s * .075, r * 2 + .008, 0), (.022, .034, c.end * 2 - .10), .004)
        rounded_box(c.m, "car_trim", (s * .13, .10, zf + .17), (.022, .19, .022), .004)
        rounded_box(c.m, "car_trim", (s * .13, .006, zf + .17), (.050, .012, .050), .004)
    rounded_box(c.m, "car_trim", (0, r * 2 - .004, zf), (.20, .012, .24), .004)


def tanker(spec):
    c = Whole(spec, .68, .085, .05)
    z, cx = c.st["z"], c.st["cx"]
    h = c.half - .006
    y0, y1 = .195, .64
    a = np.linspace(0, 2 * np.pi, 48, endpoint=False)
    sec = np.stack([h * np.sign(np.cos(a)) * np.abs(np.cos(a)) ** .8, (y0 + y1) / 2 + (y1 - y0) / 2 * np.sign(np.sin(a)) * np.abs(np.sin(a)) ** .85], 1)
    tube(c, z(5), z(249), sec, ends=.075)
    for r in (62, 183):
        cylinder(c, (0, .628, z(r)), UP, [(.150, -.02), (.150, .010), (.128, .014), (.124, .006), (.100, .010), (.085, .024), (.0004, .034)], 26, crease=(1, 3))
        cylinder(c, (0, .638, z(r)), UP, [(.152, 0), (.146, .006), (.136, .006)], 26, "car_chrome")
        for s in (1, -1):
            rod(c, (s * .040, .665, z(r) - .11), (s * .040, .665, z(r) + .11), .006, "car_chrome")
    pbox(c, z(90), z(158), 8 * cx, .632, .646, .004, 0, "car_trim")
    for s in (1, -1):
        rod(c, (s * 27 * cx, .592, z(12)), (s * 27 * cx, .592, z(232)), .006, "car_chrome")
        sweep(c.m, "car_trim", [(s * (h - .001), .34, z(16)), (s * (h - .001), .34, z(240))], UP, rrect(.004, .012, .002, 1))
        rod(c, (s * .060, .18, z(248)), (s * .060, .62, z(243)), .006, "car_chrome")
    for y in np.linspace(.20, .60, 9):
        rod(c, (-.060, y, z(248) - (y - .18) * .09), (.060, y, z(248) - (y - .18) * .09), .004, "car_chrome", 5)
    for r in (40, 124, 206):
        sweep(c.m, "car_chrome", np.array([(x * 1.004, y0 + (y - y0) * 1.004, z(r)) for x, y in sec]), (0, 0, 1), circle(.005, 5), closed=True)
    apron(c, z(8), z(246), h - .10, "car_trim", .190, top=.235)
    undercarriage(c, h)
    tail_end(c, c.end - .002, h * .9, .125, .160)
    return c.done()


def container(spec):
    c = Whole(spec, .64, .085, .05)
    z, cx = c.st["z"], c.st["cx"]
    h, y0, y1 = 36 * cx, .20, .60
    a, b = z(5), z(248)
    pbox(c, a, b, h, y0, y1, .010)
    rows = np.linspace(20, 217, 7)
    for r in rows:
        pbox(c, z(r) - .040, z(r) + .040, h + .016, y0 - .004, y1 + .006, .008)
        for s in (1, -1):
            for q in (-1, 1):
                cylinder(c, (s * (h - .02), y1 + .004, z(r) + q * .018), UP, [(.012, 0), (.011, .010), (.0004, .012)], 10, "car_chrome")
    for r, q in zip(rows, rows[1:]):         # the roof's bracing and the pipes between the frames
        for s in (1, -1):
            painted(c, lambda M, k: sweep(M, k, [(s * .035, y1 + .004, z((r + q) / 2)), (s * (h - .03), y1 + .004, z(r) + .035)], UP, rrect(.008, .007, .002, 1)))
            painted(c, lambda M, k: sweep(M, k, [(s * .035, y1 + .004, z((r + q) / 2)), (s * (h - .03), y1 + .004, z(q) - .035)], UP, rrect(.008, .007, .002, 1)))
            for y in (.30, .37, .52):
                rod(c, (s * (h + .010), y, z(r) + .03), (s * (h + .010), y, z(q) - .03), .009, "car_bumper", 7)
    tube(c, z(4), z(246), arch_section(6 * cx, y1 - .01, y1 + .012, .012), ends=.01)
    pbox(c, b - .004, b + .006, h - .02, y0 + .02, y1 - .02, .003, 0, "car_trim")
    for s in (1, -1):
        pbox(c, b, b + .010, h * .46, y0 + .02, y1 - .02, .003, s * h * .48)
        for x in (.25, .75):
            rod(c, (s * h * x, y0 + .02, b + .014), (s * h * x, y1 - .02, b + .014), .005, "car_chrome")
    apron(c, a + .01, b - .01, h - .05, "car_trim", y0 - .025, top=y0 + .012)
    undercarriage(c, h)
    tail_end(c, c.end - .004, h, .125, .160)
    return c.done()


def transporter(spec):
    c = Whole(spec, .34, .075, .045)
    z, cx = c.st["z"], c.st["cx"]
    h = c.half - .006
    for s in (1, -1):            # two runways, raised towers fore and aft
        pbox(c, z(66), z(206), 8.5 * cx, .185, .215, .005, s * 21 * cx, "car_trim")
        for r in np.linspace(72, 200, 15):
            rounded_box(c.m, "car_trim", (s * 21 * cx, .218, z(r)), (15 * cx, .008, .012), .002)
        rod(c, (s * (h - .010), .225, z(66)), (s * (h - .010), .225, z(208)), .009)
        for r in (77, 97, 114, 131, 148, 165, 182, 199):
            pbox(c, z(r) - .016, z(r) + .016, .045, .180, .236, .006, s * (h - .046))
        pbox(c, z(3), z(66), 11 * cx, .165, .28, .012, s * 26 * cx)
        rod(c, (s * 26 * cx, .295, z(6)), (s * 26 * cx, .295, z(44)), .014, "car_chrome", 10)
        for x in (22, 32):
            rod(c, (s * x * cx, .285, z(44)), (s * x * cx, .235, z(68)), .009, "car_chrome")
        pbox(c, z(208), z(250), 10 * cx, .165, .27, .012, s * 26 * cx)
        cylinder(c, (s * 26 * cx, .268, z(219)), UP, [(.055, 0), (.055, .010), (.045, .014), (.0004, .016)], 18, "car_chrome", crease=(1,))
        for x in (22, 32):
            rod(c, (s * x * cx, .272, z(226)), (s * x * cx, .262, z(250)), .008, "car_chrome")
        rod(c, (s * 16 * cx, .20, z(18)), (0, .20, z(36)), .010, "car_trim")
    pbox(c, z(54), z(70), h - .01, .165, .235, .010)
    pbox(c, z(206), z(247), h - .06, .165, .225, .010)
    rounded_box(c.m, "car_trim", (0, .25, z(4)), (.32, .030, .018), .006)
    cylinder(c, (0, .22, z(38)), UP, [(.050, 0), (.050, .02), (.020, .026), (.018, .05), (.0004, .052)], 16, "car_trim", crease=(1, 3))
    apron(c, z(4), z(250), h - .07, y0=.158, top=.182)
    undercarriage(c, h - .01)
    tail_end(c, c.end - .002, h * .92, .125, .160)
    return c.done()


def track(c, x, w, z0, z1, h, r):
    """One caterpillar: a belt over its wheels, with cleats."""
    n = 10
    a = np.linspace(-np.pi / 2, np.pi / 2, n)
    y = h / 2
    pts = [(y + y * np.sin(q), z1 - y + y * np.cos(q)) for q in a] + [(y + y * np.sin(q), z0 + y - y * np.cos(q)) for q in a[::-1]]
    P_ = np.array([(x, p, q) for p, q in pts])
    mid = P_.mean(0)
    up = unit((P_ - mid) * [0, 1, .25])
    d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(np.concatenate([P_, P_[:1]]), axis=0), axis=1))])
    ring = np.stack([P_ + [w / 2, 0, 0], P_ - [w / 2, 0, 0]], 1)
    ring = np.concatenate([ring, ring[:1]])
    nn = np.concatenate([up, up[:1]])
    tex = np.stack([np.stack([d / .10, d * 0], 1), np.stack([d / .10, d * 0 + 1], 1)], 1)
    c.m.grid("car_tyre", ring, np.stack([nn, nn], 1), tex)
    m = int(d[-1] / .034)
    for k in range(m):
        s = d[-1] * k / m
        i = min(int(np.searchsorted(d, s, "right")) - 1, len(P_) - 1)
        q0, q1 = P_[i], P_[(i + 1) % len(P_)]
        t = (s - d[i]) / max(d[i + 1] - d[i], 1e-6)
        p, f = q0 + (q1 - q0) * t, unit(q1 - q0)
        u = unit(np.cross(f, (1, 0, 0))); u = u if u @ (p - mid) > 0 else -u
        rounded_box(c.m, "car_trim", p - u * .001, (w * .98, .012, .013), .002, np.stack([np.array([1.0, 0, 0]), u, f], 1) if np.linalg.det(np.stack([np.array([1.0, 0, 0]), u, f], 1)) > 0 else np.stack([np.array([1.0, 0, 0]), u, -f], 1))
    k = max(3, int((z1 - z0) / (r * 2.15)))
    for s in (np.sign(x),):
        c.m.poly("car_trim", P_ + [s * w * .36, 0, 0], (s, 0, 0))
        for q in np.linspace(z0 + y, z1 - y, k):
            cylinder(c, (x + s * w * .36, y, q), (s, 0, 0), [(r, 0), (r, w * .10), (r * .72, w * .10), (r * .62, w * .04), (r * .25, w * .05), (r * .22, w * .13), (.0003, w * .13)], 14, "car_rim", crease=(1, 2, 3))


def tank(spec, wreck=False):
    c = Whole(spec, .58, .09, .05, wreck)
    z, cx = c.st["z"], c.st["cx"]
    m, h = c.m, c.half
    x, w = 28 * cx, 16 * cx
    for s in (1, -1):
        track(c, s * x, w, z(5), z(159), .200, .066)
        pbox(c, z(14), z(30), 8 * cx, .240, .275, .008, s * 26 * cx)
        for k in (-.012, .012):
            rod(c, (s * 34 * cx, .262, z(22) + k), (s * 44 * cx, .262, z(22) + k), .005, "car_trim")
        P.lamp(m, np.array([s * 34 * cx, .222, z(3.5)]), FWD, .016)
        P.lamp(m, np.array([s * 34 * cx, .222, z(159.5)]), BACK, .012, "car_lamp_rear")
        cylinder(c, (s * 19 * cx, .27, z(117)), unit(np.array([s * .5, 0, 1.0])), [(.026, -.07), (.028, .04), (.022, .042), (.020, .02), (.0003, .02)], 14, "car_trim", crease=(1, 2, 3))
    apron(c, z(1.5), z(160.5), 22 * cx, y0=.190, top=.240)
    pbox(c, z(20), z(150), 20 * cx, .09, .245, .020)
    # the glacis, sloping down between the tracks
    painted(c, lambda M, k: rounded_box(M, k, (0, .20, z(24)), (46 * cx, .035, .22), .008, np.array([[1, 0, 0], [0, np.cos(.45), np.sin(.45)], [0, -np.sin(.45), np.cos(.45)]])))
    pbox(c, z(50), z(128), 27 * cx, .235, .30, .022)
    for k in range(5):
        rounded_box(m, "car_trim", (0, .252, z(134 + k * 4)), (22 * cx, .014, .014), .003)
    # turret: a wedge, wide in front, a flat hatch on it and a window of armoured glass beside the gun (turn 1222; a dark dome
    # stood there). Seen from its driver's eyes only the gun and its mantlet are drawn (turret.py): the rest ends in `_lid`.
    zt = z(88)
    out = np.array([(27, 54), (29, 74), (27, 92), (12, 118), (0, 121), (-12, 118), (-27, 92), (-29, 74), (-27, 54), (0, 51)], float)
    base = np.array([(a * cx, 0, z(b)) for a, b in out])
    ctr = np.array([0, 0, zt])
    lv = [(1.0, .300), (1.03, .338), (.985, .452), (.80, .470), (.0, .474)]
    g = np.stack([ctr + (base - ctr) * [k, 0, k] + [0, y, 0] for k, y in lv], 1)
    f = np.cross(g[1, 1] - g[0, 0], g[0, 1] - g[1, 0]) @ ((g[0, 0] - ctr) * [1, 0, 1]) < 0
    painted(c, lambda M, k: M.grid(k, g, close_u=True, flip=f, crease=(1, 2, 3)), "car_paint_turret_lid")
    cylinder(c, (0, .466, zt), UP, [(.132, 0), (.128, .010), (.0004, .0105)], 28, "car_trim_turret_lid", crease=(1,))
    for s in (1, -1):           # the two leaves of the hatch, their hinges and grips
        half = np.linspace(-np.pi / 2, np.pi / 2, 15)
        leaf = np.stack([s * (.0025 + .078 * np.cos(half)), 0 * half, zt + .080 * np.sin(half)], 1)
        m.grid("car_trim_turret_lid", np.stack([leaf + [0, .474, 0], leaf + [0, .484, 0]], 1), flip=s < 0)
        m.poly("car_trim_turret_lid", leaf + [0, .484, 0], UP)
        sweep(m, "car_rim_turret_lid", [(s * .020, .483, zt - .012), (s * .020, .492, zt - .012), (s * .020, .492, zt + .012), (s * .020, .483, zt + .012)], (1, 0, 0), circle(.0026, 6))
        for q in (-.030, .030):
            rounded_box(m, "car_rim_turret_lid", (s * .084, .480, zt + q), (.016, .010, .014), .002)

    def front(x, y, off=0.0):
        """A point of the turret's front at x, y, `off` ahead of the steel."""
        k = float(np.interp(y, [.338, .452], [1.03, .985]))
        u = abs(x) / k / (27 * cx)
        n = unit(np.array([np.sign(x) * 3 * (z(1) - z(0)) / (27 * cx) * -1, .33, -1.0]))
        return np.array([x, y, zt + (z(51) + (z(54) - z(51)) * u - zt) * k]) + n * off, n
    x0, x1, y0, y1 = .050, .168, .380, .442
    loop = [(x0 + .012, y0), (x1 - .012, y0), (x1, y0 + .012), (x1, y1 - .012), (x1 - .012, y1), (x0 + .012, y1), (x0, y1 - .012), (x0, y0 + .012)]
    n = front(.1, .41)[1]          # (+x is the car's left: the driver sits on that side of the gun)
    m.poly("car_glass_turret" if not wreck else "car_trim_turret_lid", [front(x, y, .0015)[0] for x, y in loop], n)
    sweep(m, "car_trim_turret_lid", [front(x, y, .002)[0] for x, y in loop], n, circle(.0075, 7), closed=True)
    for x in (x0 + .006, (x0 + x1) / 2, x1 - .006):
        for y in (y0 - .0005, y1 + .0005):
            p = front(x, y, .008)[0]
            lathe(m, "car_rim_turret_lid", p, n, [(.0042, -.002), (.0042, .0012), (.0026, .0024), (.0002, .0024)], 6)
    eaves = np.array([front(x0 - .010, y1 + .010, .0)[0], front(x1 + .010, y1 + .010, .0)[0]])      # a rain edge over it
    sweep(m, "car_paint_turret_lid", [eaves[0] + n * .008, eaves[1] + n * .008], UP, circle(.0065, 6), round_ends=2)
    rounded_box(m, "car_trim_turret", (0, .338, z(50)), (.096, .060, .070), .014)
    lathe(m, "car_trim_turret", (0, .340, z(46)), FWD, [(.030, -.02), (.030, .05), (.021, .055), (.019, z(46) - z(10)), (.029, z(46) - z(9.5)), (.029, z(46) - z(3)), (.016, z(46) - z(3)), (.014, z(46) - z(6)), (.0003, z(46) - z(6))], 14, crease=(1, 2, 3, 4, 5, 6))
    for s in (1, -1):
        cylinder(c, (s * 15 * cx, .462, z(62)), UP, [(.045, -.01), (.045, .008), (.036, .012), (.0004, .013)], 18, "car_trim_turret_lid", crease=(1,))
    return c.done()


WHOLE = {6: boxcar, 54: tank, 55: tanker, 59: loco, 60: coach, 61: flatbed, 65: container, 66: transporter, 81: lambda s: tank(s, True)}
