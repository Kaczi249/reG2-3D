"""What is behind the glass: lining, seats, dashboard, steering wheel, gear lever, handbrake, pedals, door panels.

Everything is placed from the car's own drawing (hull, doors, style row), in cells: 1 cell = 4.15 m, so a steering wheel
of 37 cm has a radius of .044. Every material starts with `car_trim_cabin`: damage.py refines only lining and roof, the renderer
leaves them out when the car is too far away to look into (extras `enclosed`). The colours are the material's own
(`Mesh.tints`), picked per car in `look`.

Parts that move are materials of their own: `_wheel` (the steering wheel and nothing else, about `extras.cockpit.wheel`),
`_brake` (the handbrake's lever and nothing else, about the first point of `extras.cockpit.brake`),
`_needle` (the gauges; `_needle_speed` and `_needle_state` turn), everything that ends in `_set` (tubes.py) and everything with `_door_<n>`, which goes with the door.
"""
import numpy as np

import tubes
from core import circle, frame, lathe, rounded_box, rrect, sweep, unit
from hull import BOOT, DECK, FLANK, HOOD, NOSE, REAR, ROOF, SCREEN, TOP, WALL

C = "car_trim_cabin"
LINING, ROOFING, CARPET = C + "_lining", C + "_roof", C + "_carpet"
SEAT, SEAT2 = C + "_seat", C + "_seat2"
DASH, PANEL, WHEEL, METAL = C + "_dash", C + "_panel", C + "_wheel", C + "_metal"
DIAL, MARK, NEEDLE, RUBBER = C + "_dial", C + "_mark", C + "_needle", C + "_rubber"
BRAKE = C + "_brake"

EYE = .160                                      # cells from the cushion to the eyes of somebody sitting on it
WHEEL_R = .044
HEAD = .066                                     # his eyes are this far from the wall beside him (.012 of it are its lining): nearer, his head was in the door
HIGHER = {11: .040, 69: .012, 86: .030}         # cabs where he sits high over the dashboard: the wheel comes up to his hands
ARM = .092                                      # the wheel is no farther ahead of the seat's middle: his hands have to reach round it
BRAKE_TURN = .45                                # how far the handbrake is pulled, radians
THICK = .0105                                   # how far the lining stands inside the metal
AXIS = unit(np.array([0, .50, .87]))            # of the steering column, towards the driver
X, Y = np.array([1.0, 0, 0]), np.array([0, 1.0, 0])

# seat, its second colour, dash, panel (the instrument board), roof lining, carpet
SETS = {
    "tan": ((.42, .27, .15), (.30, .18, .10), (.10, .075, .055), (.26, .135, .060), (.62, .56, .46), (.13, .095, .070)),
    "red": ((.38, .045, .040), (.60, .54, .46), (.050, .046, .046), (.42, .41, .40), (.58, .55, .50), (.10, .035, .032)),
    "black": ((.075, .072, .074), (.20, .196, .198), (.040, .040, .042), (.11, .11, .115), (.24, .24, .25), (.035, .035, .037)),
    "cream": ((.62, .54, .41), (.36, .25, .16), (.16, .115, .080), (.30, .155, .070), (.66, .62, .54), (.20, .15, .11)),
    "blue": ((.11, .17, .28), (.50, .52, .52), (.055, .070, .10), (.36, .38, .40), (.52, .54, .55), (.055, .070, .10)),
    "green": ((.12, .19, .13), (.44, .42, .34), (.055, .075, .060), (.28, .29, .24), (.50, .50, .44), (.055, .070, .055)),
    "grey": ((.21, .21, .22), (.13, .13, .14), (.075, .077, .082), (.17, .175, .18), (.45, .45, .45), (.080, .080, .085)),
    "work": ((.19, .155, .12), (.27, .245, .205), (.070, .072, .072), (.20, .205, .20), (.40, .39, .36), (.055, .053, .050)),
    "army": ((.17, .18, .11), (.12, .125, .080), (.090, .095, .065), (.13, .14, .090), (.20, .21, .14), (.060, .062, .045)),
}
FAMILY = {"forties": "tan", "fifties": "red", "sport": "black", "bubble": "cream", "van": "work", "jeep": "army"}
CAR = {0: "blue", 2: "cream", 5: "black", 8: "red", 10: "tan", 12: "black", 13: "tan", 14: "red", 84: "black", 16: "green", 18: "red", 19: "red",
       28: "black", 29: "blue", 31: "cream", 32: "cream", 33: "tan", 34: "grey", 35: "red", 36: "blue", 37: "tan", 38: "green", 39: "green",
       40: "tan", 41: "work", 42: "cream", 44: "black", 45: "tan", 46: "black", 47: "red", 48: "black", 49: "cream", 50: "green", 51: "black",
       53: "red", 56: "black", 57: "black", 62: "tan", 69: "work", 70: "red", 71: "black", 82: "green", 83: "cream", 11: "green", 86: "tan",
       3: "army", 52: "black", 4: "grey", 17: "red"}
WOOD = (10, 28, 32, 33, 42, 50, 70, 82)         # a wooden instrument board
FIXED = {METAL: (.70, .71, .73), DIAL: (.80, .77, .66), MARK: (.030, .030, .032), NEEDLE: (.75, .060, .035), RUBBER: (.030, .030, .031), WHEEL: (.050, .046, .044),
         BRAKE: (.034, .032, .032), BRAKE + "_metal": (.70, .71, .73)}
IVORY = ("blue", "cream", "red", "green")       # these sets have a light steering wheel in the fifties


def tints(car):
    n, fam = car.spec["car"], car.st["family"]
    kind = CAR.get(n, FAMILY[fam])
    seat, second, dash, panel, roof, carpet = SETS[kind]
    out = {SEAT: seat, SEAT2: second, DASH: dash, PANEL: (.20, .085, .032) if n in WOOD else panel, ROOFING: roof,
           LINING: tuple(.55 * a + .45 * b for a, b in zip(second, dash)), CARPET: carpet, **FIXED}
    if fam == "fifties" and kind in IVORY:
        out[WHEEL] = (.60, .55, .44)
    out[NEEDLE + "_speed"] = out[NEEDLE + "_state"] = FIXED[NEEDLE]
    if fam == "sport":
        out[DIAL], out[MARK] = (.025, .026, .030), (.78, .78, .74)
    out.update(tubes.tints(n, out))
    return out


def tilt(a):
    """A turn about the car's cross axis: a > 0 leans the top back (+z)."""
    c, s = np.cos(a), np.sin(a)
    return np.array([[1, 0, 0], [0, c, -s], [0, s, c]])


# ---------------------------------------------------------------- upholstery

def pad(m, mat, centre, size, rot=None, pleats=0, along="x", sag=0.0, deep=.0026, power=5.0, n=(14, 7)):
    """A stuffed cushion: `size` = (width, thickness, length), the upper side with `pleats` seams running along it."""
    w, h, l = np.asarray(size, float) / 2
    R = np.eye(3) if rot is None else rot
    nu = max(n[0], pleats * 5) if along == "x" else n[0]
    nv = n[1] if along == "x" else max(n[1], pleats * 5)

    def line(k):
        t = np.linspace(-1, 1, k + 1)
        return np.sign(t) * (1 - (1 - np.abs(t)) ** 1.45)       # closer together at the rounded edges
    even = lambda k: np.concatenate([[-1, -.985, -.95], np.linspace(-.88, .88, k - 5), [.95, .985, 1]])
    u = even(nu) if pleats and along == "x" else line(nu)
    v = even(nv) if pleats and along != "x" else line(nv)
    for top in (1, -1):
        # (the underside is never looked at: it only closes the cushion, with a handful of cells)
        U, V = np.meshgrid(u if top > 0 else line(6), v if top > 0 else line(4), indexing="ij")
        k = np.clip((1 - np.abs(U) ** power) * (1 - np.abs(V) ** power), 0, 1) ** .36
        y = h * k * top
        if top > 0:
            if pleats:
                q = U if along == "x" else V
                y = y - deep * np.abs(np.cos(np.pi * (q + 1) / 2 * pleats)) ** 5 * smooth(np.abs(q), .96, .80) * k
            y = y - sag * (1 - U ** 2) * (1 - V ** 2)
        P = np.stack([U * w, y, V * l], -1) @ R.T + np.asarray(centre)
        m.grid(mat, P, flip=top < 0)
    edge = [(a, -1) for a in np.linspace(-1, 1, 9)] + [(1, b) for b in np.linspace(-1, 1, 5)[1:]]
    edge = np.array(edge + [(-a, -b) for a, b in edge[1:-1]] + [(-1, 1)])[:-1]
    q = np.stack([edge[:, 0] * w, 0 * edge[:, 0], edge[:, 1] * l], 1) @ R.T + np.asarray(centre)
    sweep(m, mat, q, R @ Y, circle(.0011, 4), closed=True)      # the piping along the seam


def smooth(x, a, b):
    """1 below b, 0 above a (a > b)."""
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def chair(m, x, y, z, w, style, top):
    """One seat; (x, y, z) = the middle of its cushion's upper side, `top` = where its back ends."""
    long_, lean = .112, .24
    bucket = style in ("sport", "bubble", "van", "jeep")
    pl = max(3, int(round(w / .021)))
    inner = w * (.66 if style == "sport" else 1.0)
    base = tilt(-.09)
    pad(m, SEAT, (x, y - .014, z - .004), (inner, .032, long_), base, pl if style != "van" else 0, sag=.0015)
    h = max(top - y + .006, .07)
    R = tilt(lean)
    foot = np.array([x, y - .010, z + long_ * .44])
    mid = foot + R @ np.array([0, h / 2, 0])
    back = R @ np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]]) @ np.diag([1.0, 1, 1])      # its upper side looks ahead
    back = np.stack([X, R @ np.array([0, 0, -1.0]), R @ np.array([0, 1.0, 0])], 1)
    pad(m, SEAT, mid, (inner, .026, h), back, pl if style != "van" else 0, sag=.001)
    if style == "sport":        # the bolsters that hold you in a bend, in the second colour
        for s in (1, -1):
            pad(m, SEAT2, (x + s * (inner / 2 + w * .075), y - .008, z - .004), (w * .20, .040, long_ * .96), base, n=(8, 8))
            pad(m, SEAT2, mid + X * s * (inner / 2 + w * .075) + back[:, 1] * .006, (w * .20, .038, h * .94), back, n=(8, 8))
    # The shell behind the back, the plinth and its rails.
    rounded_box(m, SEAT2, mid - back[:, 1] * .0125, (w * .97, .010, h * .96), .005, back)
    rounded_box(m, SEAT2 if bucket else CARPET, (x, y - .036, z), (w * .90, .020, long_ * .90), .004)
    for s in (1, -1):
        rounded_box(m, METAL, (x + s * w * .36, y - .0475, z), (.006, .004, long_ * 1.15), .001)
    if style in ("sport", "van"):
        c = foot + R @ np.array([0, h + .020, 0])
        pad(m, SEAT2, c, (w * .52, .022, .036), back, n=(8, 7))
        for s in (1, -1):
            a = np.array([s * w * .13, 0, 0])
            sweep(m, METAL, [c + a - R @ (Y * .034), c + a], X, circle(.0014, 5))


def bench(m, x, y, z, w, top, style, l=.112):
    """A seat right across, with an armrest's fold in the middle; x = its middle."""
    pl = max(5, int(round(w / .026)))
    lean, h = .24, max(top - y + .006, .06)
    R = tilt(lean)
    back = np.stack([X, R @ np.array([0, 0, -1.0]), R @ np.array([0, 1.0, 0])], 1)
    mid = np.array([x, y - .010, z + l * .44]) + R @ np.array([0, h / 2, 0])
    pad(m, SEAT, (x, y - .014, z - .004), (w, .034, l), tilt(-.09), pl, n=(18, 8))
    if style == "fifties":      # two tones: a light upper part of the back
        k = .30 * h
        pad(m, SEAT, mid - R @ (Y * k / 2), (w, .026, h - k), back, pl, n=(18, 7))
        pad(m, SEAT2, mid + R @ (Y * (h - k) / 2) + back[:, 1] * .001, (w, .028, k), back, n=(14, 6))
    else:
        pad(m, SEAT, mid, (w, .028, h), back, pl, n=(18, 8))
    rounded_box(m, SEAT2, mid - back[:, 1] * .0130, (w * .985, .010, h * .97), .005, back)
    rounded_box(m, CARPET, (x, y - .036, z), (w * .96, .024, l * .90), .004)


# ---------------------------------------------------------------- the driver's place

def dial(m, c, n, r, at=.35, marks=9, rim=True, live=""):
    """A round instrument on the board: face, chrome ring, marks and a needle at `at` of its travel. `live` names a needle the
    renderer turns (NEEDLE_speed, NEEDLE_state): it is built at the start of its travel."""
    n = unit(n)
    u = X
    v = np.cross(n, u)
    c = np.asarray(c, float)
    lathe(m, DIAL, c, n, [(r, .0004), (.0002, .0004)], 18)
    if rim:
        lathe(m, METAL, c, n, [(r * 1.16, -.001), (r * 1.16, .0018), (r * 1.06, .0030), (r * .97, .0018), (r * .97, .0004)], 18, crease=(1, 3))
    turn = lambda t: np.radians(225 - 270 * t)
    for k in range(marks):
        a = turn(k / (marks - 1.0))
        d = np.cos(a) * u + np.sin(a) * v
        s = np.cross(n, d)
        lng = .22 if k % 2 == 0 else .13
        q = [c + d * r * .90 + s * r * .035, c + d * r * (.90 - lng) + s * r * .035, c + d * r * (.90 - lng) - s * r * .035, c + d * r * .90 - s * r * .035]
        m.poly(MARK, [p + n * .0010 for p in q], n)
    a = turn(0 if live else at)
    d = np.cos(a) * u + np.sin(a) * v
    s = np.cross(n, d)
    m.poly(NEEDLE + live, [c + n * .0016 + q for q in (d * r * .80, -d * r * .16 + s * r * .06, -d * r * .16 - s * r * .06)], n)
    lathe(m, METAL, c, n, [(r * .12, .0012), (r * .10, .0026), (.0002, .0028)], 8)


def rim_radius(style):
    return WHEEL_R * (1.06 if style == "forties" else .92 if style == "sport" else 1.0)


def steering(m, c, style, k=1.0):
    c = np.asarray(c, float)
    u, v = X, np.cross(AXIS, X)
    r, thick = rim_radius(style) * k, .0032 if style == "sport" else .0026
    a = np.linspace(0, 2 * np.pi, 32, endpoint=False)
    sweep(m, WHEEL, c + np.cos(a)[:, None] * u * r + np.sin(a)[:, None] * v * r, AXIS, circle(thick, 7), closed=True)
    hub = c - AXIS * .010
    spokes = {"sport": (90, 210, 330), "forties": (90, 210, 330), "fifties": (0, 180), "bubble": (20, 160), "van": (30, 150, 270), "jeep": (90, 210, 330)}[style]
    for g in np.radians(spokes):
        d = np.cos(g) * u - np.sin(g) * v
        for off in ((-.0032, .0032) if style in ("forties", "fifties") else (0,)):
            s = np.cross(AXIS, d) * off
            wide = .0055 if style == "sport" else .0016 if off else .0036
            sweep(m, WHEEL + "_metal" if style != "van" else WHEEL, [hub + d * .008 + s, c + d * r * .55 - AXIS * .004 + s, c + d * (r - .001) + s], AXIS, rrect(wide, .0011, .0006, 1))
    lathe(m, WHEEL, hub, AXIS, [(.0002, -.010), (.0105, -.010), (.0120, .001), (.0095, .0055), (.0002, .0065)], 16, crease=(1,))
    lathe(m, WHEEL + "_metal", hub, AXIS, [(.0058, .0055), (.0050, .0078), (.0002, .0084)], 12)
    if style in ("fifties", "forties"):         # the horn ring
        b = np.linspace(np.pi * 1.08, np.pi * 1.92, 12)
        sweep(m, WHEEL + "_metal", c - AXIS * .003 + np.cos(b)[:, None] * u * r * .62 + np.sin(b)[:, None] * v * r * .62, AXIS, circle(.0011, 5))


def column(m, c, end, style, shifter):
    """What the wheel is mounted on, the stalk of the indicator and, on the big saloons, the gear lever."""
    hub = np.asarray(c, float) - AXIS * .020
    run = max((hub[2] - end) / AXIS[2], .02)
    sweep(m, DASH, [hub, hub - AXIS * min(run, .10)], X, circle(.0085, 10))
    v = np.cross(AXIS, X)
    a = hub - AXIS * .004
    sweep(m, METAL, [a - X * .006, a - X * .030 - v * -.004], AXIS, circle(.0011, 5))
    rounded_box(m, RUBBER, a - X * .032 + v * .0042, (.007, .0036, .0036), .0016)
    if shifter:
        sweep(m, METAL, [a + X * .006, a + X * .026 + v * .004, a + X * .041 + v * .010 + AXIS * .006], AXIS, circle(.0014, 6))
        lathe(m, RUBBER, a + X * .042 + v * .0104 + AXIS * .0064, X, [(.0002, -.0045), (.0034, -.003), (.0042, 0), (.0034, .003), (.0002, .0045)], 10)


def pedals(m, x, y, z):
    R = tilt(-.55)
    for dx, w, h, kind in ((-.030, .013, .015, "c"), (-.006, .016, .014, "b"), (.020, .010, .026, "a")):
        c = np.array([x + dx, y + .024, z])
        rounded_box(m, RUBBER, c, (w, h, .004), .0015, R)
        rounded_box(m, METAL, c - R @ np.array([0, 0, .003]), (w + .002, h + .002, .0024), .001, R)
        if kind != "a":
            sweep(m, METAL, [c - R @ np.array([0, 0, .003]), c + np.array([0, .030, -.018]), c + np.array([0, .060, -.020])], X, circle(.0016, 5))


def gears(m, x, y, z, style):
    """The lever on the tunnel in its leather boot, a round knob on it."""
    tall = .078 if style in ("van", "jeep") else .046
    lathe(m, METAL, (x, y, z), Y, [(.0165, 0), (.0165, .0016), (.0125, .0022)], 14)
    lathe(m, RUBBER, (x, y, z), Y, [(.0125, .001), (.0110, .005), (.0088, .0062), (.0082, .0095), (.0058, .0108), (.0050, .0140), (.0024, .0160)], 12)
    top = np.array([x - .004, y + tall, z + (.020 if tall > .06 else .008)])
    sweep(m, METAL, [(x, y + .012, z), (x - .001, y + tall * .55, z + .003), top], X, circle(.0018, 6))
    lathe(m, RUBBER, top, Y, [(.0002, -.0050), (.0040, -.0042), (.0062, 0), (.0050, .0040), (.0002, .0060)], 12)


def handbrake(m, x, y, z, reach, rise, upright=False):
    """The handbrake: a lever about a pin at (x, y, z), its grip's end `reach` ahead of the pin and `rise` over it. Lying between
    two seats it has a leather sleeve, `upright` (in front of a bench, and in the tank) it stands in a slotted plate. The lever alone is
    BRAKE; the plate, the ratchet and the boot stand still. Returns the pin and the middle of the grip, where a hand takes it."""
    pin = np.array([x, y, z])
    tip = pin + np.array([0, rise, -reach])
    d = unit(tip - pin)
    long_ = float(np.linalg.norm(tip - pin))
    over = np.cross(d, X)                               # out of the lever, to the side it is pulled to
    over = over if over @ (np.array([0, reach, rise])) > 0 else -over
    grip = min(.034, long_ * .60)                       # 14 cm
    at = lambda s, o=0.0: pin + d * s + over * o
    # What stands still: two cheeks with the ratchet between them, the plate they are bolted to, a boot round the slot.
    rounded_box(m, METAL, pin - Y * .0030, (.0200, .0022, .0300), .0009)
    for s in (1, -1):
        for e in (1, -1):
            lathe(m, METAL, pin + np.array([s * .0076, -.0019, e * .0115]), Y, [(.0019, 0), (.0017, .0010), (.0002, .0013)], 6, crease=(1,))
        cheek = [pin + X * s * .0046 + np.array([0, h, b]) for h, b in ((-.0025, .0085), (.0020, .0080), (.0062, .0040), (.0070, 0), (.0062, -.0040), (.0020, -.0080), (-.0025, -.0085))]
        m.poly(METAL, cheek if s > 0 else cheek[::-1], X * s)
        m.poly(METAL, cheek[::-1] if s > 0 else cheek, X * -s)
        lathe(m, METAL, pin + X * s * .0046, X * s, [(.0026, 0), (.0024, .0012), (.0002, .0016)], 8, crease=(1,))
    arc = np.linspace(-.9, .9, 10)
    sweep(m, RUBBER, [pin + np.array([0, np.cos(q) * .0058, np.sin(q) * .0070]) for q in arc], X, rrect(.0030, .0010, .0004, 1))
    # The lever: a pressed steel arm, the sleeve on it, the ring at its mouth and the button in its end.
    neck = long_ - grip
    sweep(m, BRAKE + "_metal", [at(-.0030), at(neck * .5, .0004), at(neck + .004)], X, rrect(.0024, .0030, .0010, 2), round_ends=1)
    lathe(m, BRAKE + "_metal", at(neck - .0008), d, [(.0002, -.0006), (.0037, -.0004), (.0040, .0008), (.0037, .0020), (.0030, .0022)], 14)
    if upright:
        profile = [(.0028, 0), (.0033, .0030), (.0031, grip * .5), (.0034, grip - .0060), (.0044, grip - .0030), (.0040, grip - .0004), (.0022, grip)]
    else:               # waisted, with a seam underneath and a swell before the button
        profile = [(.0028, 0), (.0033, .0020), (.0031, grip * .32), (.0033, grip * .62), (.0037, grip - .0045), (.0034, grip - .0010), (.0022, grip)]
    lathe(m, BRAKE, at(neck), d, profile, 16)
    for k in range(4):  # rings for the fingers
        s = neck + grip * (.24 + .15 * k)
        a = np.linspace(0, 2 * np.pi, 16, endpoint=False)
        sweep(m, BRAKE, at(s) + .0031 * (np.cos(a)[:, None] * X + np.sin(a)[:, None] * over), d, circle(.0005, 4), closed=True)
    lathe(m, BRAKE + "_metal", at(long_ - .0004), d, [(.0021, 0), (.0021, .0030), (.0016, .0038), (.0002, .0040)], 10, crease=(1,))
    return pin, at(long_ - grip * .5)


# ---------------------------------------------------------------- the whole room

class Room(object):
    """The measures everything is placed by."""

    def __init__(self, car):
        st, h = car.st, car.hull
        self.car, self.st, self.h, self.m = car, st, h, car.m
        self.fam = st["family"]
        self.floor = st["sill"] * st["H"] + .0075
        self.belt = st["belt_h"] * st["H"]
        right = sorted([d for d in car.doors if d["side"] > 0], key=lambda d: d["z0"])
        left = sorted([d for d in car.doors if d["side"] < 0], key=lambda d: d["z0"])
        ds = right or left
        rows = sorted({round((d["z0"] + d["z1"]) / 2, 3) for d in ds})
        if st["seat_rows"]:
            rows = [st["z"](r) for r in st["seat_rows"]]
        self.rows = rows
        self.back = min(st["zr"], h.ztl - .02) if not st["box"] else h.ztl - .016
        if st.get("bed"):
            self.back = min(self.back, st["z"](st["bed"][0]) - .012)

    def half(self, z, y=None):
        """Half the room's width at a station (at height y, or at the belt)."""
        g = float(self.h.G(z)) - THICK - .002
        if y is None or y < self.belt:
            return g
        t = np.clip((y - self.belt) / max(float(self.h.E(z)) - self.belt, 1e-3), 0, 1)
        return g + (float(self.h.R(z)) - THICK - .002 - g) * t

    def screen(self, x):
        """Where the foot of the windscreen stands, x from the middle."""
        s = np.clip(np.abs(x) / max(float(self.h.G(self.st["zh"])), 1e-3), 0, 1)
        return self.st["zc"] + self.st["bow"] * s ** self.st["bow_exp"]


def furnish(car):
    """Everything inside; True when the car has a room to furnish."""
    st = car.st
    if not st["interior"] or st.get("wreck"):
        return False
    room = Room(car)
    if not room.rows:
        return False
    m = car.m
    before = set(m.parts)
    lining(car, room)
    places(car, room)
    trim_outside(car, [k for k in m.parts if k not in before])
    m.tints.update(tints(car))
    m.tints[WHEEL + "_metal"] = FIXED[METAL]
    import car as body
    ways = {"_door_%d" % d["index"]: body.door_extras(d) for d in car.doors}
    shut = not st["canvas"] and not st["side_open"]
    for name in set(m.parts) - before:
        base = name.split("_door_")[0]
        if base != name:
            m.tints[name] = m.tints[base]
            m.extras[name] = dict(ways["_door_" + name.split("_door_")[1]])
        if shut:
            m.extras.setdefault(name, {})["enclosed"] = 1
    return True


def shell_test(car):
    """A test of points against the shell: outside(v, air) is true where a point is less than `air` inside it, or out of it."""
    h = car.hull
    p = h.surface.p[:, :h.m]
    lo, hi = np.array([0, p[..., 1].min(), p[..., 2].min()]), np.array([np.abs(p[..., 0]).max(), p[..., 1].max(), p[..., 2].max()])
    step = np.array([.0025, .0025, .0060])
    dim = np.ceil((hi - lo) / step).astype(int) + 2
    # Two height fields of the shell, sampled where it really is (its stations bend round the ends and the windscreen):
    # how high it stands at (z, x), and how wide at (z, y).
    t = np.linspace(0, 1, 9)
    a, b = t[:, None, None, None, None], t[None, :, None, None, None]
    d = ((p[None, None, :-1, :-1] * (1 - a) + p[None, None, 1:, :-1] * a) * (1 - b) + (p[None, None, :-1, 1:] * (1 - a) + p[None, None, 1:, 1:] * a) * b).reshape(-1, 3)
    d[:, 0] = np.abs(d[:, 0])
    c = np.round((d - lo) / step).astype(int)
    top, wide = np.full((dim[2], dim[0]), -np.inf), np.full((dim[2], dim[1]), -np.inf)
    np.maximum.at(top, (c[:, 2], c[:, 0]), d[:, 1])
    np.maximum.at(wide, (c[:, 2], c[:, 1]), d[:, 0])
    for tab in (top, wide):
        for row in tab:
            ok = np.where(np.isfinite(row))[0]
            row[:] = np.interp(np.arange(len(row)), ok, row[ok]) if len(ok) else 0

    def outside(v, air):
        v = np.stack([np.abs(v[:, 0]), np.maximum(v[:, 1], lo[1] + .004), np.clip(v[:, 2], lo[2], hi[2])], 1)
        c = np.round((v - lo) / step).astype(int)
        over = np.minimum(c[:, 0], dim[0] - 1), np.minimum(c[:, 1], dim[1] - 1)
        return (v[:, 1] > top[c[:, 2], over[0]] - air) | (v[:, 0] > wide[c[:, 2], over[1]] - air)
    return outside


def settle_under(car, g, air=.0026, most=.016):
    """The grid `g` with the points that would stand out of the shell let down until they are under it. (`trim_outside` drops
    every face with such a point: along the windscreen's foot, where the shell dips, that left holes in the dashboard.)"""
    outside, v = shell_test(car), g.reshape(-1, 3).copy()
    for _ in range(int(most / .0005)):
        out = outside(v, air)
        if not out.any():
            break
        v[out, 1] -= .0005
    still = outside(v, air)
    v[still] = g.reshape(-1, 3)[still]
    return v.reshape(g.shape)


def shell_half(car, air=.004):
    """-> f(y, z): half the width between the shell's sides at each height and station, less `air`; 0 over the roof."""
    outside, x = shell_test(car), np.arange(0, car.o.W / 2 + .01, .001)

    def half(y, z):
        y, z = np.broadcast_arrays(np.atleast_1d(np.asarray(y, float)), np.asarray(z, float))
        v = np.stack([np.tile(x, len(y)), np.repeat(y, len(x)), np.repeat(z, len(x))], 1)
        out = outside(v, air).reshape(len(y), len(x))
        return x[np.where(out.any(1), np.maximum(out.argmax(1) - 1, 0), len(x) - 1)]
    return half


def back_wall(car, z, y0):
    """The wall behind the crew of a cab, from side to side and floor to roof, round the rear window if there is one. (The
    linings of the sides and of the tail do not meet: past a wall that ended short of them one looked into the dark.)"""
    st, m = car.st, car.m
    half = shell_half(car)
    y = np.arange(y0, car.hull.surface.p[..., 1].max(), .004)
    w = half(y, z)
    y, w = y[w > .010], w[w > .010]
    row = lambda a, b, k: np.stack([np.stack([a, y[k], 0 * a + z], 1), np.stack([b, y[k], 0 * a + z], 1)], 1)
    parts = []
    if st["tail_glass"]:
        gw, g0, g1 = st["tail_glass"][0] + .006, st["tail_glass"][1] * st["H"] - .006, st["tail_glass"][2] * st["H"] + .006
        k = np.searchsorted(y, (g0, g1))
        y[k[0]] = g0
        low, mid, high = np.arange(k[0] + 1), np.arange(k[0], min(k[1] + 1, len(y))), np.arange(k[1], len(y))
        parts += [row(-w[q], w[q], q) for q in (low, high) if len(q) > 1]
        parts += [row(s * np.minimum(w[mid], gw), s * w[mid], mid) for s in (1, -1)]
    else:
        parts.append(row(-w, w, np.arange(len(y))))
    for g in parts:
        m.grid(LINING, g, np.broadcast_to((0, 0, -1.0), g.shape))


def trim_outside(car, names, air=.0018):
    """Drops what would stand out of the body: in a crease of the shell a lining set inwards comes out on the other side.
    Not the steering wheel: `wheel_place` finds it a place where all of it is inside, and a wheel with a piece cut out of
    its rim is worse than one that touches."""
    m, outside = car.m, shell_test(car)
    for k in names:
        if "_metal" in k and "_door_" in k or k.startswith(WHEEL):
            continue
        for n, (v, nn, u) in enumerate(m.parts[k]):
            keep = np.repeat(~outside(v, air).reshape(-1, 3).any(1), 3)
            m.parts[k][n] = v[keep], nn[keep], u[keep]


def lining(car, room):
    """The inside of the shell, cut by the same lines as the outside: pillars, roof, flanks, and the reveals of the panes."""
    st, h, m = car.st, car.hull, car.m
    a, b = st["zc"] - .030, (min(st["zt"], h.ztl) + .010 if not st["box"] else h.ztl + .02)
    for name, items in car.polys.items():
        if name not in ("paint", "door"):
            continue
        for p, n, tag in items:
            c = p.mean(0)
            zone, part = tag // 10, tag % 10
            if not a < c[2] < b or car._open_side(c, tag):
                continue
            if st["canvas"] and name == "paint" and zone in (ROOF, REAR) and part in (WALL, TOP):
                m.poly(ROOFING, p - n * .0040, -n)
                continue
            suffix = ""
            if name == "door":
                d = car.door_at(c)
                suffix = "_door_%d" % d["index"] if d else ""
            if part == FLANK:
                if c[2] > room.back + .03 or p[:, 1].max() < room.floor:
                    continue
            elif part == DECK and zone in (HOOD, NOSE, SCREEN) or part == WALL and zone in (HOOD, NOSE):       # (in the crease beside the bonnet it would show outside)
                continue
            elif c[2] > room.back + .03 and zone == BOOT and not st["box"]:
                continue
            m.poly((DASH if zone in (HOOD, NOSE) else ROOFING if part == TOP else LINING) + suffix, p - n * THICK, -n)
    # Where the wall of the glass house meets the shoulder the two linings leave a slot: a rail runs over it.
    cuts = sorted({st["zc"] + .5 * st["bow"] + .010, min(room.back, st["zt"] - max(st["rbow"], 0) - .015)} | {d[k] for d in car.doors for k in ("z0", "z1")})
    cuts = [z for z in cuts if cuts[0] <= z <= min(room.back, st["zt"])]
    for s in (1, -1):
        for u, v in zip(cuts, cuts[1:]):
            if v - u < .008 or car._open_side(np.array([s, 0, (u + v) / 2])):
                continue
            d = next((d for d in car.doors if d["side"] == s and d["z0"] - .001 < (u + v) / 2 < d["z1"] + .001), None)
            zz = np.linspace(u + .001, v - .001, max(3, int((v - u) / .02)))
            g = np.array([[(s * (float(h.G(z)) - THICK - q), float(h.B(z)) + y, z) for q, y in ((-.0004, .0060), (.0022, .0040), (.0022, -.0150), (-.0040, -.0190))] for z in zz])
            m.grid(DASH + ("_door_%d" % d["index"] if d else ""), g, np.broadcast_to((-s, 0, 0.0), g.shape))
    for (name, inside), outs in car.lines[1].items():       # a lip behind the doors' shut lines: no daylight through them
        for ln in outs:
            if ln.length() > .02 and name == "paint":
                frame(m, LINING, ln, [(-.0030, -.0118), (.0085, -.0146)])
    for r in range(3, len(car.lines)):
        for (name, inside), outs in car.lines[r].items():
            if name not in ("glass", "doorglass", "canopy") or not inside:
                continue
            for ln in outs:
                if ln.length() < .03:
                    continue
                d = car.door_at(ln.p.mean(0)) if name == "doorglass" else None
                frame(m, LINING + ("_door_%d" % d["index"] if d else ""), ln, [(-.0004, -.0032), (0, -THICK - .0006), (.0030, -THICK - .0010)])
                # and a lip from there to the sheet metal: between the two one looked under the skin along the pane's edge. (Of the
                # body's trim, which trim_outside leaves alone.)
                frame(m, "car_trim" + ("_door_%d" % d["index"] if d else ""), ln, [(-.0004, -.0008), (-.0002, -THICK - .0008)])


def pane_foot(car, z, belt):
    """How high the side windows beside a seat at `z` start, and how tall they are."""
    low = [(ln.p[:, 1].min(), ln.p[:, 1].max()) for r in range(1, len(car.lines)) for (name, inside), outs in car.lines[r].items()
           if name in ("glass", "doorglass") and inside for ln in outs if ln.length() > .06 and np.abs(ln.p[:, 2] - z).min() < .06]
    if not low:
        return belt, .1
    foot = float(min(low)[0])
    return foot, float(max(k[1] for k in low)) - foot


def settle(car, seats, z0):
    """Where people can sit (the game puts a body on every one of these, pedclips.py `seated`): behind the first row the
    roof and the rear window come down, so they lean forward and slouch as far as their heads need, and a seat where
    that is not enough stays empty."""
    h, out = car.hull, []
    for k, (x, y, z) in enumerate(seats):
        if k:       # elbows stay inside a narrow body
            x = np.sign(x) * min(abs(x), max(float(h.G(z)) - .074, .040))
        if z < z0 + .10 or car.st["canvas"] or car.st["box"]:
            out.append((x, y, z))
            continue
        spot = None
        for down in (0, .012, .024):
            for on in np.arange(0, .061, .010):
                room = lambda back, up: float(h.top_y(abs(x) + .022, z - on + back)[0][1]) - .010 > y - down + up
                if spot is None and z - on - z0 > .130 and room(.030, .200) and room(.074, .162) and room(.060, .100):
                    spot = (x, y - down, z - on)
        if spot:
            out.append(spot)
    return out


def places(car, room):
    st, h, m, fam = car.st, car.hull, car.m, room.fam
    n = car.spec["car"]
    fy, belt = room.floor, room.belt
    cushion = fy + (.066 if fam == "van" else .044)
    seat_x = st["cab_w"] * .47
    z0 = room.rows[0] + .012
    if st["box"]:
        z0 = min(z0, room.back - .085)
    dash_y = belt - .010
    # The dashboard: as far ahead of the seat as legs need, but behind the foot of the windscreen.
    zd = min(max(z0 - .165, st["zc"] + .030), z0 - .100)
    zw = zd + .036
    if z0 - zw < .085:
        z0 = min(zw + .085, room.back - .075)
    # ---- floor, tunnel, bulkheads
    zz = np.linspace(st["zc"] + .006, room.back + .02, 25)
    wide = np.array([min(float(h.Wlow(z)) - st["tuck"] - .003, float(h.W(z)) - .006) for z in zz])
    for a, r in car.axles:
        wide = np.where(np.abs(zz - a) < r * 1.2, np.minimum(wide, float(h.Wlow(a)) - st["tuck"] - st["tyre"] - .034), wide)
    g = np.stack([np.stack([s * wide, np.full(len(zz), fy), zz], 1) for s in (-1, 1)], 1)
    m.grid(CARPET, g, np.broadcast_to(Y, g.shape))
    for s in (1, -1):       # the sill plate along the edge, and a box over every wheel that stands in the room
        k = np.stack([np.stack([s * (wide - d), np.full(len(zz), fy + y), zz], 1) for d, y in ((.0100, 0), (.0100, .0095), (.0080, .0115), (-.0020, .0115))], 1)
        m.grid(CARPET, k, flip=s > 0)
        for a, r in car.axles:
            if zz[0] - r < a < zz[-1] + r:
                wheel_box(m, s, float(h.Wlow(a)) - st["tuck"] - st["tyre"] - .036, float(h.W(a)) - .016, r, a, r * st["arch"] + .010, fy, room.back + .004 if st["box"] else np.inf)
    tunnel = (.030, .020 if fam != "van" else .012)
    if not (st["box"] and st["panes"]):
        sweep(m, CARPET, [(0, fy, st["zc"] + .008), (0, fy, room.back)], Y, [(-tunnel[0], 0), (-tunnel[0] * .72, tunnel[1] * .8), (-tunnel[0] * .4, tunnel[1]), (tunnel[0] * .4, tunnel[1]), (tunnel[0] * .72, tunnel[1] * .8), (tunnel[0], 0)])
    x = np.linspace(-1, 1, 21) * (float(h.W(st["zc"] + st["bow"] + .02)) - .007)
    zs = np.minimum(room.screen(x), st["zc"] + st["bow"]) + .004
    lid = np.array([min(dash_y, float(h.top_y(a, b)[0][1]) - .008) for a, b in zip(x, zs)])       # under the wings it is lower
    wall = np.stack([np.stack([x, y, zs + dz], 1) for y, dz in ((np.full(21, fy), .026), (np.full(21, fy + .030), .006), (lid, .002))], 1)
    m.grid(CARPET, wall, np.broadcast_to((0, 0, 1.0), wall.shape))
    # ---- seats
    seats = []

    # Where the windows are high (trucks) the crew sits high too: the driver has to look out over the dashboard.
    look = dash_y + .036
    if st["box"]:
        foot, tall = pane_foot(car, z0, belt)
        look = max(look, foot + min(.046, tall * .5))
    look = min(look, float(h.C(z0)) - (.044 if st["box"] else .030))
    perch = max(cushion, look - (EYE / 1.15 if st["box"] else EYE))      # vehicles.py `taller`: a van grows, its people do not

    def two(z, style, kind, low=perch if st["box"] else cushion):
        """A row for the crew, side by side; z = the middle of the cushions."""
        half = room.half(z)
        if (st["gull"] or {}).get("taper") and z > z0:      # the cabin narrows behind the row: the back leans into it, and its corner came through the side
            half = min(half, room.half(z + .075) + .006)
        cushion = low
        top = min(cushion + .142, float(h.C(z + .06)) - .045)
        head = low + (EYE / 1.15 if st["box"] else EYE) + .030      # (cabincheck.py `settle_eye` lifts it by up to that)
        beside = min(room.half(z + d, min(head, float(h.C(z + d)) - .030)) for d in (.012, .040)) - HEAD
        sx = min(seat_x, half - .034, max(beside, .060))
        w = min(.124, 2 * (half - sx) - .004, 2 * sx - (.020 if kind == "bench" else .036))
        if st["cone"]:
            sx, w = min(sx, half - w / 2), max(min(w, half * .8), .05)
        if kind == "bench" and half > .10:
            bench(m, 0, cushion, z, 2 * half - .006, top, style)
        else:
            for s in (1, -1):
                chair(m, s * sx, cushion, z, w, style, top)
                if cushion - fy > .075:
                    rounded_box(m, CARPET, (s * sx, (cushion - .046 + fy) / 2, z), (w * .82, cushion - .046 - fy, .094), .004)
        for s in (-1, 1):
            seats.append((s * sx, cushion, z))
    first = "bench" if fam in ("forties", "fifties") and n not in (12, 28, 32, 33) else "chair"
    two(z0, fam, first, perch)
    last = z0
    if st["box"] and st["panes"]:
        last = saloon(car, room, z0, cushion, seats)
    elif not st["box"] or len(room.rows) > 1:
        last = behind(car, room, z0, cushion, two, seats)
    # ---- the bulkhead behind the last row, and the shelf under the rear window
    if not st["box"]:
        shelf(car, room, last)
    if st["box"]:
        back_wall(car, room.back + .004, fy)
    # ---- the driver
    # Built as in a drawing of a car with its wheel on the left, at -x, and then mirrored: the level is left-handed, so on
    # the screen +x is the car's left, where the game's driver gets in (door 0).
    dx, small = seats[0][0], 1.0
    if st["driver"]:        # a cabin so narrow that his elbow was in the door: he sits nearer the middle, on what is there
        side, dx, small = st["driver"][0], -st["driver"][1], st["driver"][2]
        seats = [(side if x > 0 and z == z0 else x, y, z) for x, y, z in seats]         # (his is the one at +x: see above)
    before = {k: len(v) for k, v in m.parts.items()}
    wheel = np.array([dx, dash_y + (.016 if fam == "van" else .008), zw])
    low = perch + .044 + WHEEL_R * .87                  # his knees go under it
    wheel[1] = max(wheel[1], min(low, wheel[1] + (.050 if st["box"] else .020)))
    wheel[1] += HIGHER.get(n, 0)
    wheel = wheel_place(car, wheel, z0)
    dx = wheel[0]
    dashboard(car, room, zd, dash_y, dx)
    steering(m, wheel, fam, small)
    lever = fam in ("forties", "fifties")
    column(m, wheel, zd - .01, fam, lever)
    pedals(m, dx, fy, max(zd - .040, float(room.screen(abs(dx))) + .036))
    if not lever:
        gears(m, 0, fy + tunnel[1] - .001, min(zd + .050, z0 - .035), fam)
    # The handbrake: between the seats, its grip just over the cushions; in a wide cab beside the driver's own seat, on a box as
    # high as he sits. A bench leaves it no room: there it stands on the floor in front of it, leaning away from it.
    base = fy + tunnel[1]
    if first == "bench":
        brake = handbrake(m, 0, base + .003, z0 - .071, .020, max(perch + .018 - base, .056), upright=True)
    else:
        reach = abs(dx)
        beside = reach - min(.124, 2 * (room.half(z0) - reach) - .004, 2 * reach - .036) / 2 - .022
        bx, bz = (np.sign(dx) * beside, z0 + .018) if beside > .012 else (0, z0 + .036)
        low = max(base, perch - .026)
        if bx or low - base > .004:
            rounded_box(m, CARPET, (bx, (low + fy) / 2 - .001, bz - .014), (.030, low - fy - .002, .074), .004)
        brake = handbrake(m, bx, low + .004, bz, .056, perch + .016 - low)
    overhead(car, room, dx, z0)
    for k, v in m.parts.items():
        for i in range(before.get(k, 0), len(v)):
            p, q, u = v[i]
            turn = np.arange(len(p)).reshape(-1, 3)[:, ::-1].ravel()
            v[i] = (p * (-1, 1, 1))[turn], (q * (-1, 1, 1))[turn], u[turn]
    wheel[0] = -dx
    for d in car.doors:
        door_panel(car, room, d)
    seats.sort(key=lambda p: (round(p[2], 3), -p[0]))
    if .003 < abs(seats[0][0] - wheel[0]) < .015:       # the wheel found no room before him: he sits behind it all the same
        seats[0] = (float(wheel[0]), *seats[0][1:])
    sx, sy, sz = seats[0]
    eye = (sx, min(max(sy + (EYE / 1.15 if st["box"] else EYE), look), float(h.C(sz)) - .030), sz + .012)
    seats = settle(car, seats, z0)
    m.anchors = {"seats": np.array(seats), "eye": np.array([eye]), "wheel": np.array([wheel]), "brake": np.array(brake) * (-1, 1, 1), "dials": car.dials * (-1, 1, 1)}
    m.about = {"wheel_axis": [round(float(q), 4) for q in AXIS], "wheel_r": round(rim_radius(fam) * small, 5), "brake_turn": BRAKE_TURN,
               "dial_axis": [round(float(q), 4) for q in unit(np.array([0, .20, 1.0]))], "dial_turn": 4.7124}


def wheel_place(car, c, z0):
    """The wheel's centre, moved as little as it takes for the whole rim to stand inside the lining: under a low, raked
    windscreen its top came through the glass, beside a pillar that leans in its outer side did. Towards the driver first,
    then down, then to the middle of the car (his hands are in front of him: the last resort)."""
    outside = shell_test(car)
    c = np.array([c[0], c[1], max(c[2], z0 - ARM)])
    spin = np.linspace(0, 2 * np.pi, 32, endpoint=False)
    rim = (WHEEL_R * 1.06 + .003) * (np.cos(spin)[:, None] * X + np.sin(spin)[:, None] * np.cross(AXIS, X))
    room = max(z0 - .072 - c[2], 0)             # his chest
    moves = sorted(((back + 1.3 * down + 2.0 * side, side, down, back) for back in np.arange(0, min(room, .052) + 1e-6, .004)
                    for down in np.arange(0, .0241, .004) for side in np.arange(0, .0481, .004)))
    for air in (THICK + .006, THICK + .003, THICK, .006, .002):
        for _, side, down, back in moves:
            at = c + [-side * np.sign(c[0]), -down, back]
            # (across a wall that leans in the room is less than it is sideways or up: that way it is measured too)
            if not outside(at + rim, air).any() and not outside(at + rim + np.stack([np.sign(at[0] + rim[:, 0]), np.ones(32), np.zeros(32)], 1) * .71 * air, .001).any():
                return at
    raise ValueError("car %d: no room for the steering wheel" % car.spec["car"])


def round_wheel(mesh, before, k=1.0):
    """A steering wheel stays a wheel: the car around it was stretched, it is only moved (and scaled by `k` all round), or it
    would wobble as an oval when it turns. `before` = `wheel_of(mesh)` from before the stretch."""
    if before is None:
        return
    at, parts = before
    for name, chunks in parts.items():
        mesh.parts[name] = [((p - at) * k + mesh.anchors["wheel"][0], n, u) for p, n, u in chunks]
    if k != 1.0:
        mesh.about["wheel_r"] = round(mesh.about["wheel_r"] * k, 5)


def wheel_of(mesh):
    if "wheel" not in mesh.anchors:
        return None
    return mesh.anchors["wheel"][0].copy(), {k: [(p.copy(), n.copy(), u) for p, n, u in v] for k, v in mesh.parts.items() if k.startswith(WHEEL)}


def wheel_box(m, s, x_in, x_out, y, z, r, floor, back=np.inf):
    """The inside of a wheel arch: half a drum with a closed end, cut off at `back` (the wall of a cab that ends over its wheel)."""
    lo = np.arcsin(np.clip((floor - .003 - y) / r, -1, 1))
    a = np.linspace(lo, np.pi - lo, 15)
    ring = lambda x, q: np.stack([np.full(15, s * x), y + np.sin(a) * q, np.minimum(z + np.cos(a) * q, back)], 1)
    g = np.stack([ring(x_out, r), ring(x_in + .008, r), ring(x_in + .002, r - .002), ring(x_in, r - .008)], 1)
    out = np.stack([np.zeros(15), np.sin(a), np.cos(a)], 1)
    side = np.array([-s, 0, 0.0])
    m.grid(CARPET, g, np.stack([out, out, unit(out + side), side + 0 * out], 1))
    m.poly(CARPET, ring(x_in, r - .008), (-s, 0, 0))


def behind(car, room, z0, cushion, two, seats):
    """The rows behind the first one: where the doors say, or a rear bench where there is room for knees."""
    st, h, m = car.st, car.hull, car.m
    n = car.spec["car"]
    end = room.back
    if "medic" in st["extras"]:
        ward(car, room, z0, end)
        return z0
    if "apc" in st["extras"]:
        troop(car, room, z0, cushion, seats)
        return z0
    if st.get("bed") or st["canvas"] and len(room.rows) < 2 and end - z0 < .22:
        return z0
    rows = [z + .012 for z in room.rows[1:3] if z - z0 > .15]
    if not rows and not st["box"]:
        z = min(z0 + .200, end - .020)
        if z - z0 > .150 and float(h.C(z)) - cushion > .125 and room.half(z) > .085:
            rows = [z]
    last = z0
    for z in rows:
        z = min(z, end - .020) if not st["box"] else min(z, end - .080)
        if room.half(z) < .06:
            continue
        two(z, room.fam, "bench" if not st["cone"] else "chair")
        last = z
    if last - z0 > .42 and not st["box"]:
        lounge(car, room, z0, last, cushion)
    if n in (12, 51, 56):       # the cage of a police car, the partition of a cab
        screen_wall(car, room, z0 + .092, cushion, cage=n == 12)
    return last


def screen_wall(car, room, z, cushion, cage=False):
    m, h = car.m, car.hull
    half, y1 = room.half(z) - .012, float(h.E(z)) - .030
    y0 = room.belt + .012
    rounded_box(m, SEAT2, (0, (room.floor + y0) / 2, z), (2 * half, y0 - room.floor, .008), .003)
    top = room.half(z, y1) - .010
    posts = [(-half, y0), (-top, y1), (top, y1), (half, y0)]
    sweep(m, METAL if not cage else RUBBER, [(a, b, z) for a, b in posts], (0, 0, 1), circle(.0022, 6))
    if cage:
        for k in np.linspace(-.9, .9, 15):
            sweep(m, RUBBER, [(half * k, y0, z), (top * k, y1, z)], (0, 0, 1), circle(.0008, 4))
        for t in np.linspace(.2, .8, 4):
            w = half + (top - half) * t
            sweep(m, RUBBER, [(-w, y0 + (y1 - y0) * t, z), (w, y0 + (y1 - y0) * t, z)], (0, 0, 1), circle(.0008, 4))
    else:
        sweep(m, METAL, [(0, y0, z), (0, y1, z)], (0, 0, 1), circle(.0018, 5))


def lounge(car, room, z0, last, cushion):
    """The long room of a limousine: a partition, a cabinet with a bar on one side, a bench along the other."""
    m = car.m
    a, b = z0 + .115, last - .150
    half = room.half((a + b) / 2)
    rounded_box(m, PANEL, (0, (room.floor + room.belt) / 2 + .005, a - .012), (2 * half - .006, room.belt - room.floor + .010, .012), .004)
    if b - a < .10:
        return
    mid, run = (a + b) / 2 + .006, b - a
    y = cushion - .002
    pad(m, SEAT, (half - .042, y - .012, mid), (.078, .032, run), None, max(3, int(run / .03)), along="z", n=(8, 12))
    R = np.stack([np.array([0, 0, 1.0]), unit(np.array([-1.0, .22, 0])), unit(np.array([.22, 1.0, 0]))], 1)
    pad(m, SEAT, (half - .012, y + .045, mid), (run, .024, .100), R, max(3, int(run / .03)), n=(12, 7))
    rounded_box(m, CARPET, (half - .042, room.floor + .010, mid), (.070, .030, run * .97), .004)
    top = room.belt - .016
    rounded_box(m, PANEL, (-half + .032, (room.floor + top) / 2, mid), (.058, top - room.floor, run), .005)
    rounded_box(m, METAL, (-half + .032, top + .001, mid), (.061, .003, run + .003), .0012)
    for k, r in zip((-.30, -.12, .10, .28), (.0065, .0055, .0065, .0050)):          # decanters and glasses
        lathe(m, DIAL if r < .006 else METAL, (-half + .034, top + .0025, mid + run * k), Y, [(r, 0), (r, .012), (r * .45, .017), (r * .45, .024), (.0002, .0245)], 9)


def ward(car, room, z0, end):
    """Behind the driver of the ambulance: a stretcher, a cabinet and a seat for the medic."""
    m, st = car.m, car.st
    a, b = z0 + .120, min(end, car.hull.ztl - .03) - .010
    mid, run = (a + b) / 2, b - a
    half, fy = room.half(mid), room.floor
    long_ = min(run - .02, .44)
    x = -half * .42
    for s in (1, -1):
        sweep(m, METAL, [(x + s * .052, fy + .052, b - .012 - long_), (x + s * .052, fy + .052, b - .012)], Y, circle(.0026, 6))
        for z in (b - .05, b - long_ + .03):
            sweep(m, METAL, [(x + s * .052, fy + .052, z), (x + s * .044, fy + .004, z)], X, circle(.0018, 5))
    pad(m, DIAL, (x, fy + .062, b - .012 - long_ / 2), (.108, .022, long_), None, 0, n=(8, 10))
    pad(m, SEAT, (x, fy + .078, b - .012 - long_ + .040), (.080, .020, .056), None, 0, n=(8, 7))
    top = float(car.hull.E(mid)) - .040
    rounded_box(m, PANEL, (half - .030, (fy + room.belt) / 2, mid), (.056, room.belt - fy, run * .92), .004)
    for k in np.linspace(-.38, .38, 4):
        rounded_box(m, DIAL, (half - .0585, (fy + room.belt) / 2 + .008, mid + run * k), (.003, (room.belt - fy) * .62, run * .20), .0012)
        rounded_box(m, METAL, (half - .0610, (fy + room.belt) / 2 + .020, mid + run * k), (.002, .003, .016), .0008)
    rounded_box(m, PANEL, (0, (fy + top) / 2, a - .010), (2 * room.half(a, top) - .016, top - fy, .008), .003)


def troop(car, room, z0, cushion, seats):
    """Two benches along the walls."""
    m = car.m
    a, b = z0 + .110, room.back - .05
    half, mid, run = room.half((a + b) / 2), (a + b) / 2, b - a
    for s in (1, -1):
        pad(m, SEAT, (s * (half - .050), cushion - .016, mid), (.092, .024, run), None, max(4, int(run / .12)), along="z", n=(8, 14))
        for z in np.linspace(a + .03, b - .03, 4):
            sweep(m, METAL, [(s * (half - .088), cushion - .026, z), (s * (half - .088), room.floor, z)], X, circle(.0022, 5))
        for z in np.arange(a + .06, b - .05, .125):
            seats.append((s * (half - .050), cushion - .004, z))


def saloon(car, room, z0, cushion, seats):
    """A bus: double seats on both sides of an aisle, none in front of a door, and the poles to hold on to."""
    m, st, h = car.m, car.st, car.hull
    y = max(cushion - .012, min(pane_foot(car, z0, room.belt)[0] + .040 - EYE / 1.15, room.floor + .115))     # they look out too
    end = room.back - .075
    z, last = z0 + .235, z0
    top = float(h.E((z + end) / 2)) - .022
    while z <= end:
        half = room.half(z)
        w = min(.112, half - .040)
        for s in (-1, 1):
            if any(d["side"] == s and d["z0"] - .075 < z < d["z1"] + .045 for d in car.doors):
                continue
            x = s * (half - w / 2 - .004)
            pad(m, SEAT, (x, y - .012, z), (w, .024, .092), tilt(-.05), 2, n=(12, 6))
            R = tilt(.16)
            back = np.stack([X, R @ np.array([0, 0, -1.0]), R @ np.array([0, 1.0, 0])], 1)
            c = np.array([x, y + .056, z + .053])
            pad(m, SEAT, c, (w, .020, .126), back, 2, n=(12, 6))
            rounded_box(m, SEAT2, c - back[:, 1] * .0095, (w * .97, .006, .120), .003, back)
            q = c + R @ np.array([0, .066, 0])
            sweep(m, METAL, [q - X * w * .46 - Y * .006, q - X * w * .40 + Y * .004, q + X * w * .40 + Y * .004, q + X * w * .46 - Y * .006], (0, 0, 1), circle(.0020, 6))
            xi = x - s * w * .40
            sweep(m, METAL, [(xi, y - .022, z - .010), (xi, room.floor, z - .010)], X, circle(.0030, 6))
            seats.append((x - s * .010, y, z))
        last = z
        z += .188
    for d in car.doors:
        for q in (d["z0"] - .012, d["z1"] + .012):
            if q < z0 + .05 or q > room.back - .02:
                continue
            x = d["side"] * (room.half(q) - .055)
            sweep(m, METAL, [(x, room.floor, q), (x, float(h.E(q)) - .018, q)], X, circle(.0028, 7))
    for s in (1, -1):       # the rails under the roof
        zz = np.linspace(z0 + .16, room.back - .03, 7)
        sweep(m, METAL, [(s * room.half(q) * .40, top, q) for q in zz], Y, circle(.0024, 6))
    # The driver's screen.
    sweep(m, METAL, [(.010, room.floor, z0 + .098), (.010, top, z0 + .098)], X, circle(.0028, 7))
    rounded_box(m, PANEL, ((room.half(z0 + .1) + .010) / 2, (room.floor + room.belt + .02) / 2, z0 + .098), (room.half(z0 + .1) - .014, room.belt + .02 - room.floor, .006), .002)
    return last


def upstand(car, z, y0, most=np.inf):
    """A wall across the car at `z` (f of x), from `y0` up to the shell: what closes the gap under the rear window, where the
    lining of the slope ends above the shelf and the bare inside of the boot stood black under the glass. No higher than `most`."""
    h, side = car.hull, shell_half(car, .005)
    k, t = np.linspace(-1, 1, 25), np.linspace(0, 1, 5)
    g = np.zeros((len(k), len(t), 3))
    for i, q in enumerate(k):
        w = float(side(y0 + .003, float(z(q * float(h.G(car.st["zt"])))))[0])
        x = q * w
        at = float(z(x))
        top = max(min(float(h.top_y(x, at)[0][1]) - .005, most), y0)
        y = y0 + (top - y0) * t
        g[i] = np.stack([np.sign(x) * np.minimum(abs(x), side(y, at)), y, 0 * t + at], 1)
    car.m.grid(LINING, g, np.broadcast_to((0, 0, -1.0), g.shape))


def shelf(car, room, last):
    """Behind the last seats: the bulkhead to the boot and the shelf under the rear window."""
    st, h, m = car.st, car.hull, car.m
    if st.get("bed") or st["canvas"]:       # no boot and no shelf: the wall in front of the bed
        z = max(min(st["zt"], room.back + .02) - .010, last + .072)
        foot = [ln.p[:, 1].min() for r in range(1, len(car.lines)) for (name, inside), outs in car.lines[r].items()
                if name == "glass" and inside for ln in outs if ln.p[:, 2].min() > last and np.abs(ln.p[:, 0]).min() < .03]
        # (row by row as wide as the shell there: between columns it cut the corner where the pillar stands on the body, and
        # came out through the metal behind the door)
        y = np.arange(room.floor, min(min(foot, default=np.inf) + .002, float(h.top_y(0, z)[0][1]) - .005), .004)
        w = shell_half(car, .005)(y, z)
        w = np.minimum(w, np.minimum(np.append(w[1:], w[-1]), np.append(w[0], w[:-1])))
        g = np.stack([np.stack([k * w, y, 0 * y + z], 1) for k in np.linspace(-1, 1, 9)], 1)
        m.grid(LINING, g, np.broadcast_to((0, 0, -1.0), g.shape))
        return
    y = min(float(h.B(room.back)), st["boot_h"] * st["H"]) - .007
    a, b = last + .086, st["zt"] - .010
    if b - a < .015:
        a = b - .015
    zz = np.linspace(a, b, 6)
    half = np.array([max(min(room.half(z), float(h.G(z)) - .012), .01) for z in zz])
    x = np.linspace(-1, 1, 9)
    bow = st["rbow"] * np.abs(x) ** 2 * .9
    g = np.stack([np.stack([x * w, np.full(9, y), z - bow * (z - a) / max(b - a, 1e-3)], 1) for z, w in zip(zz, half)], 1)
    m.grid(DASH, g, np.broadcast_to(Y, g.shape))
    w = half[0] + .002
    q = np.array([(-w, room.floor, a), (w, room.floor, a), (w, y, a), (-w, y, a)])
    m.poly(CARPET, q, (0, 0, -1.0))
    upstand(car, lambda x: b - st["rbow"] * .9 * min(abs(x) / max(half[-1], .01), 1) ** 2, y - .001)
    if b - a > .05:
        for s in (1, -1):       # loudspeakers
            lathe(m, RUBBER, (s * half[2] * .55, y, (a + b) / 2), Y, [(min(.020, (b - a) * .32), 0), (min(.018, (b - a) * .29), .0016), (.0002, .0010)], 14)


def dashboard(car, room, zd, y, dx):
    """The top from the windscreen back to the lip, the board under it with its instruments, and what is on it."""
    m, h, st, fam, n = car.m, car.hull, car.st, room.fam, car.spec["car"]
    half = min(room.half(zd), room.half(zd - .02), room.half(st["zc"] + st["bow"] + .02)) - .002
    old = fam in ("forties", "fifties", "bubble")
    x = np.linspace(-1, 1, 25)
    X_ = x * half
    front = np.minimum(np.array(room.screen(X_)) + .0060, zd - .012)
    drop = .052 if fam != "van" else .062
    lean = np.array([0, .26, .966])
    # A profile from the glass over the lip down the board: (share from the screen to the lip, height, dz)
    prof = [(0, -.004, 0), (.5, .0010, 0), (.9, .0016, 0), (1, .0008, .004), (1, -.0040, .0075), (1, -.0085, .0070)]
    g = np.stack([np.stack([X_, np.full(25, y + dy), front + (zd - front) * t + dz], 1) for t, dy, dz in prof], 1)
    g[:, :2] = settle_under(car, g[:, :2])
    m.grid(DASH, g)
    # The scuttle: up from the top's front edge to the metal under the pane.
    sill = np.array([max(float(h.top_y(a, b - .003)[0][1]) - .0035, y) for a, b in zip(X_, front)])
    foot = np.stack([g[:, 0], np.stack([X_, sill, front - .003], 1)], 1)
    foot[:, 1] = settle_under(car, foot[:, 1])
    m.grid(DASH, foot, np.broadcast_to((0, 0, 1.0), foot.shape))
    y1, y0 = y - .0075, y - drop
    z1, z0 = zd + .0035, zd + .0035 + (y1 - y0) * lean[1] / lean[2] * (-1)
    board = np.stack([np.stack([X_, np.full(25, a), np.full(25, b)], 1) for a, b in ((y1, z1), ((y1 + y0) / 2, (z1 + z0) / 2), (y0, z0))], 1)
    N = unit(np.array([0, -lean[1], lean[2]]))          # the board looks back and a little down: turned up below for the gauges
    m.grid(PANEL, board, np.broadcast_to(N, board.shape))
    low = np.stack([np.stack([X_, np.full(25, a), np.full(25, b)], 1) for a, b in ((y0, z0), (y0 - .003, z0 - .002), (y0 - .004, z0 - .040))], 1)
    m.grid(DASH, low, flip=False)
    at = lambda px, py, lift=.0: np.array([px, py, z1 + (py - y1) * (z1 - z0) / (y1 - y0) + lift])
    mid = (y0 + y1) / 2 + .004
    # ---- the instruments in front of the driver, in a pod with a hood
    face = unit(np.array([0, .20, 1.0]))
    r = .0125 if fam != "sport" else .0135
    pod = 2 * r + .012
    pc = at(dx, mid + .004, .008)
    room_l = min(half - abs(dx) - .004, pod * 1.25)
    sec = rrect(room_l, r + .0045, r * .9, 4)
    F = np.stack([X, np.cross(face, X), face], 1)
    ring = lambda k, z: pc + (np.stack([sec[:, 0] * k, sec[:, 1] * k, np.full(len(sec), z)], 1)) @ F.T
    m.grid(DASH, np.stack([ring(1.06, -.022), ring(1.06, .008), ring(1.02, .0115), ring(.97, .0100), ring(.95, .0008)], 0), close_v=True, crease=())
    m.poly(PANEL if n in WOOD else MARK if fam != "sport" else DASH, ring(.96, .0006), face)
    gap = min(room_l - r - .002, r * 1.30)
    dial(m, pc + X * -gap + face * .0010, face, r, .22, 9, live="_speed")
    dial(m, pc + X * gap + face * .0010, face, r, .30, 7, live="_state")
    # Where the two live needles turn (Model::mDials): the speed, the state of the car.
    car.dials = np.array([pc + X * -gap + face * .0010, pc + X * gap + face * .0010])
    if fam in ("sport", "van"):
        for k in (-1, 0, 1):
            c = at(k * .021, mid + .008, .0006)
            dial(m, c, unit(N + [0, .3, 0]), .0070, .5 + k * .12, 5)
    # ---- radio, heater, ashtray in the middle
    ry = mid - (.016 if fam in ("sport", "van") else .004)
    c = at(0, ry)
    B = np.stack([X, np.cross(N, X), N], 1)
    rounded_box(m, MARK, c, (.046, .014, .006), .0018, B)
    rounded_box(m, DIAL, c + N * .0026 + B[:, 1] * .002, (.026, .0055, .0014), .0006, B)
    for s in (1, -1):
        lathe(m, METAL, c + X * s * .0180 + N * .0028, N, [(.0036, 0), (.0034, .0040), (.0002, .0044)], 10, crease=(1,))
    for k in range(5):
        rounded_box(m, METAL, c + N * .0032 + X * (k - 2) * .0052 - B[:, 1] * .0042, (.0040, .0026, .0016), .0006, B)
    # ---- the glove box, its lid and lock
    gx = -dx
    lid = min(half - abs(gx) - .008, .044)
    c = at(gx, mid)
    rounded_box(m, PANEL, c, (2 * lid, .030, .0040), .0016, B)
    sweep(m, MARK, [c + B @ np.array([sx * (lid + .0006), sy * .0156, .0006]) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))], N, circle(.0006, 4), closed=True)
    lathe(m, METAL, c + B[:, 1] * .009 + N * .0018, N, [(.0030, 0), (.0028, .0020), (.0002, .0024)], 9)
    tubes.furnish(car, room, dx, zd, y, half, lambda px: at(px, mid + .001, .0012), B)
    if old:         # bright strips along the board
        for q in (y1 - .0030, y0 + .0045):
            for a, b in ((-half + .004, dx - room_l * 1.1), (dx + room_l * 1.1, half - .004)):
                if b - a > .02:
                    sweep(m, METAL, [at(a, q, .0004), at(b, q, .0004)], N, rrect(.0012, .0008, .0004, 1))
    else:           # louvres for the air
        for s in (1, -1):
            c = at(s * (half - .016), mid + .012)
            if abs(c[0] - dx) < room_l + .012:
                continue
            rounded_box(m, MARK, c, (.024, .013, .004), .0014, B)
            for k in (-1, 0, 1):
                rounded_box(m, DASH, c + N * .0024 + B[:, 1] * k * .0038, (.022, .0012, .0012), .0005, B)
    if n in (3, 12, 52, 84, 34, 17):    # a two-way radio and its curly lead
        c = np.array([.0, y0 - .012, z0 - .004])
        rounded_box(m, MARK, c, (.052, .016, .030), .002)
        rounded_box(m, RUBBER, c + [.036, .004, .010], (.012, .020, .009), .003)
        t = np.linspace(0, 1, 40)
        lead = c + np.stack([.036 * (1 - t) + .010 * t + .002 * np.cos(t * 60), -.006 - .030 * np.sin(np.pi * t) + .002 * np.sin(t * 60), .010 + 0 * t], 1)
        sweep(m, RUBBER, lead, (0, 0, 1), circle(.0007, 4))


def overhead(car, room, dx, z0):
    """The mirror on the screen, two sun visors and the lamp in the roof."""
    m, st, h = car.m, car.st, car.hull
    if st["canopy"] or st["side_open"]:
        return
    zv = st["zh"] + .012
    y = float(h.C(zv)) - THICK - .0040
    c = np.array([0, y - .016, st["zh"] + .008])
    R = tilt(.10)
    rounded_box(m, RUBBER, c, (.050, .015, .006), .003, R)
    rounded_box(m, METAL, c + R @ np.array([0, 0, .0030]), (.045, .011, .0010), .0004, R)
    sweep(m, METAL, [c, (0, y + .002, zv - .006)], X, circle(.0014, 5))
    for s in (1, -1):
        x = s * min(abs(dx), room.half(zv, y) - .038)
        ry = float(np.interp(abs(x), [0, float(h.R(zv))], [float(h.C(zv)), float(h.E(zv))])) - THICK - .0060
        rounded_box(m, ROOFING, (x, ry, zv + .020), (.062, .0042, .030), .0018, tilt(-.05))
    zl = min(z0 + .09, room.back - .05)
    lathe(m, METAL, (0, float(h.C(zl)) - THICK, zl), -Y, [(.0105, -.002), (.0105, .0018), (.0085, .0026)], 14)
    lathe(m, DIAL, (0, float(h.C(zl)) - THICK, zl), -Y, [(.0085, .0020), (.0060, .0050), (.0002, .0060)], 14)


def door_panel(car, room, d):
    """Upholstery on the inside of a leaf, an armrest, the handle and the crank of the window."""
    h, st, m = car.hull, car.st, car.m
    if d.get("taper") or d["fold"]:
        return
    k = "_door_%d" % d["index"]
    a, b = d["z0"] + .010, d["z1"] - .010
    top = lambda z: min(float(h.F(z)), float(h.B(z))) - .008
    floor = room.floor + .012

    def low(z):
        # a wheel arch cut into the leaf: the upholstery stands on its curve
        y = floor
        for q, r in car.axles:
            e = r * st["arch"] + .010
            if abs(z - q) < e:
                y = max(y, r + (e * e - (z - q) ** 2) ** .5)
        return y
    if b - a < .05:
        return

    def at(y, z, lift=0.0):
        p, n = h.side(d["side"], y, z)
        n = unit(np.array([n[0], n[1] * .3, 0]))
        return np.array([p[0], p[1], z]) - n * (.0125 + lift), -n
    zs = np.linspace(a, b, 12)
    free = [z for z in zs if all(abs(z - q) > r * st["arch"] + .010 for q, r in car.axles)]
    if len(free) >= 7:
        a, b = free[0], free[-1]
    if min(top(z) - low(z) for z in np.linspace(a, b, 12)) < .02:
        return
    zs = np.linspace(a, b, 10)
    for mat, t0, t1, lift in ((SEAT2, 0, .42, .0012), (SEAT, .46, 1, .0022)):
        rows = []
        for z in zs:
            y0, y1 = low(z), top(z)
            ys = np.linspace(y0 + (y1 - y0) * t0, y0 + (y1 - y0) * t1, 5)
            rows.append([at(y, z, lift * (0 if i in (0, 4) else 1) + .0004) for i, y in enumerate(ys)])
        m.grid(mat + k, np.array([[p for p, _ in r] for r in rows]), np.array([[n for _, n in r] for r in rows]))
    bright = [at(low(z) + (top(z) - low(z)) * .44, z, .0016) for z in zs]
    sweep(m, METAL + k, [p for p, _ in bright], np.array([n for _, n in bright]), rrect(.0014, .0008, .0004, 1))
    zm, y = (a + b) / 2, low((a + b) / 2) + (top((a + b) / 2) - low((a + b) / 2)) * .60
    p, n = at(y, zm + (b - a) * .10, .010)
    rounded_box(m, SEAT2 + k, p, (.020, .012, min(.075, (b - a) * .5)), .005)
    p, n = at(y + .018, a + (b - a) * .24, .003)
    lathe(m, METAL + k, p, n, [(.0050, -.002), (.0046, .0016), (.0002, .0022)], 10)
    sweep(m, METAL + k, [p + n * .003, p + n * .005 + [0, .003, .020]], n, rrect(.0018, .0010, .0005, 1))
    p, n = at(y - .012, a + (b - a) * .30, .003)
    lathe(m, METAL + k, p, n, [(.0046, -.002), (.0042, .0020), (.0002, .0026)], 10)
    e = p + n * .006 + [0, -.014, .006]
    sweep(m, METAL + k, [p + n * .002, p + n * .005 + [0, -.005, .002], e], n, rrect(.0016, .0009, .0004, 1))
    lathe(m, WHEEL + k, e, n, [(.0026, 0), (.0030, .0040), (.0002, .0052)], 8)
