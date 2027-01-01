"""The inside of the tank: what its driver sees in the first-person view and in a VR headset.

He sits on the turret's own axis, his head in a cupola with six windows all round; the front one is 78 degrees wide and
looks out over the gun. The room stands still in the hull and the turret turns round it, as a car's cabin does round
nobody: a room that swung after every look would make one sick in a headset, and there would be nothing to look round in.

The cupola is higher than the dome the sprite draws, or its windows would be slits. So everything here is a material that
ends in `_inside`, which the renderer draws only while the eye is in there (models3d_draw.cpp `Look::mInside`), and what
stands in the room's way is cut out of the hull and the turret; the piece of the turret's roof under the dome stays as
`car_paint_turret_lid`, drawn only while the eye is not. The room is built on the finished body, in the .glb's own cells
(1 cell = 4.15 m).
"""
import numpy as np

import interior
import tubes
from core import Mesh, circle, lathe, rounded_box, sweep, unit
from interior import AXIS, BRAKE, BRAKE_TURN, CARPET, DASH, DIAL, LINING, MARK, METAL, NEEDLE, ROOFING, RUBBER, SEAT, SEAT2, WHEEL, X, Y

BRASS, RED, BLOCK, RING = interior.C + "_brass", interior.C + "_red", interior.C + "_block", interior.C + "_metal_turret"
PALE = (.50, .55, .47)          # tanks are painted light inside
TINTS = {LINING: PALE, ROOFING: (.62, .66, .58), CARPET: (.085, .090, .080), DASH: (.075, .080, .070), SEAT: (.20, .135, .075),
         SEAT2: (.12, .125, .09), METAL: (.42, .43, .42), RING: (.30, .31, .30), RUBBER: (.030, .030, .031), DIAL: (.80, .77, .66),
         MARK: (.030, .030, .032), NEEDLE: (.75, .06, .035), WHEEL: (.050, .046, .044), WHEEL + "_metal": (.42, .43, .42),
         BRAKE: (.034, .032, .032), BRAKE + "_metal": (.42, .43, .42),
         BRASS: (.52, .36, .12), RED: (.55, .045, .035), BLOCK: (.10, .22, .19)}
SET = {"%s_%s_green%s" % (tubes.CRT, k, tubes.END): tubes.TONES["green"] for k in ("speed", "radar")}
SET[DASH + tubes.END] = TINTS[DASH]

EYE_Y = .500
SEAT_Y = .330
FLOOR = .200
NECK, WALL = .115, .150         # the cupola's radius inside, the basket's
OUT = .133                      # the cupola's outer side: its windows are as deep as that
CEILING, SILL, HEAD, TOP = .445, .457, .550, .560
KNEE, REACH = .325, 1.25        # below this height the room reaches further ahead, for the legs
PANES = [(-39, 39), (45, 96), (102, 150), (-150, -102), (-96, -45), (156, 204)]


class Around(object):
    """Places round the turret's axis: `a` degrees to the right of ahead (-z), `r` out, `y` up."""

    def __init__(self, z):
        self.z = z

    def at(self, a, r, y, ahead=1.0):
        a = np.radians(np.asarray(a, float))
        c = np.cos(a)
        return np.stack(np.broadcast_arrays(np.sin(a) * r, y, self.z - c * r * np.where(c > 0, ahead, 1.0)), -1)

    def out(self, a):
        a = np.radians(np.asarray(a, float))
        return np.stack([np.sin(a), 0 * a, -np.cos(a)], -1)


def steps(a, b, by=6.0):
    return np.linspace(a, b, max(2, int(round((b - a) / by)) + 1))


def band(m, mat, w, a0, a1, line, ahead=1.0, away=False):
    """A strip round the axis between two angles; `line` = [(r, y)] from bottom to top or inwards. It faces the axis, or
    away from it."""
    a = steps(a0, a1)
    g = np.stack([w.at(a, r, y, ahead) for r, y in line], 1)
    n = np.zeros_like(g)
    line = np.asarray(line, float)
    d = np.gradient(line, axis=0) if len(line) > 2 else np.repeat(line[1:] - line[:-1], 2, 0)
    for k, (dr, dy) in enumerate(d):
        q = w.out(a) * -dy + Y * dr
        mid = np.array([0, .42, w.z]) - g[:, k]
        flip = np.sign((q * mid).sum(1)).mean()
        n[:, k] = q * (flip or 1) * (-1 if away else 1)
    m.grid(mat, g, unit(n))


def cupola(m, w):
    band(m, LINING, w, -180, 180, [(NECK, CEILING), (NECK, SILL)])
    band(m, LINING, w, -180, 180, [(NECK, HEAD), (NECK, TOP)])
    for k, (a, b) in enumerate(PANES):
        after = min((q[0] + 360 * (q[0] < b) for q in PANES if q[0] != a), key=lambda q: q)
        band(m, LINING, w, b, after, [(NECK, SILL), (NECK, HEAD)])
        band(m, DASH, w, a, b, [(NECK, SILL), (OUT, SILL - .004)])
        band(m, DASH, w, a, b, [(NECK, HEAD), (OUT, HEAD + .004)])
        for e, s in ((a, 1), (b, -1)):
            q = np.array([w.at(e, NECK, SILL), w.at(e, OUT, SILL - .004), w.at(e, OUT, HEAD + .004), w.at(e, NECK, HEAD)])
            m.poly(DASH, q, np.cross(w.out(e), Y) * -s if np.cross(w.out(e), Y) @ (w.out(e + s) - w.out(e)) * -s > 0 else np.cross(w.out(e), Y) * s)
        # The edge of the armoured glass in its reveal, and the steel frame screwed on inside.
        aa = steps(a + .8, b - .8)
        for r, mat, thick in ((NECK + .009, BLOCK, .0022), (NECK - .0006, METAL, .0021)):
            grow = 0 if mat == BLOCK else 1.3
            aa = steps(a - grow, b + grow)
            low, high = SILL - .002 * (mat != BLOCK), HEAD + .002 * (mat != BLOCK)
            loop = np.concatenate([w.at(aa, r, low), w.at(aa[::-1], r, high)])
            sweep(m, mat, loop, w.out((a + b) / 2), circle(thick, 5), closed=True)
        for q in steps(a, b, 19):
            for y in (SILL - .0065, HEAD + .0060):
                lathe(m, METAL, w.at(q, NECK, y), -w.out(q), [(.0021, -.001), (.0021, .0010), (.0012, .0017), (.0002, .0017)], 6)
    # The roof: a shallow dome with the hatch in it, and a pad where the forehead would go.
    band(m, ROOFING, w, -180, 180, [(NECK, TOP), (.108, .569), (.078, .574)])
    band(m, LINING, w, -180, 180, [(.074, .571), (.040, .573), (.0005, .574)])
    ring = np.linspace(-180, 180, 40, endpoint=False)
    sweep(m, RUBBER, w.at(ring, .076, .572), Y, circle(.0026, 6), closed=True)
    sweep(m, SEAT2, w.at(steps(-46, 46), NECK - .003, TOP - .0015), Y, circle(.0044, 8), round_ends=2)
    sweep(m, METAL, [w.at(90, .046, .573), w.at(90, .046, .561), w.at(-90, .010, .561), w.at(-90, .010, .573)], w.out(0), circle(.0022, 6))
    m.poly(ROOFING, w.at(np.linspace(-180, 180, 24, endpoint=False), .100, .5755), -Y)      # no daylight through the seams of the hatch
    for s in (1, -1):
        rounded_box(m, METAL, w.at(180 + 22 * s, .078, .570), (.016, .006, .012), .002)
    lathe(m, METAL, w.at(-128, .092, .5705), -Y, [(.0115, 0), (.0115, .004), (.0090, .006), (.0088, .003)], 14, crease=(1,))
    lathe(m, DIAL, w.at(-128, .092, .5705), -Y, [(.0088, .0035), (.005, .0060), (.0002, .0066)], 14)
    for s in (1, -1):           # something to hold on to beside the front window
        sweep(m, RUBBER, [w.at(42 * s, r, y) for r, y in ((NECK, .478), (NECK - .013, .482), (NECK - .013, .526), (NECK, .530))], w.out(132), circle(.0026, 7))


def basket(m, w):
    band(m, ROOFING, w, -180, 180, [(NECK, CEILING), (WALL, CEILING)])
    sweep(m, RUBBER, w.at(np.linspace(-180, 180, 48, endpoint=False), NECK + .0035, CEILING - .0010), Y, circle(.0034, 6), closed=True)
    band(m, LINING, w, -180, 180, [(WALL, KNEE), (WALL, CEILING)])
    band(m, LINING, w, -90, 90, [(WALL, FLOOR), (WALL, KNEE)], REACH)
    band(m, LINING, w, 90, 270, [(WALL, FLOOR), (WALL, KNEE)])
    a = steps(-90, 90)
    m.grid(ROOFING, np.stack([w.at(a, WALL, KNEE), w.at(a, WALL, KNEE, REACH)], 1), np.broadcast_to(-Y, (len(a), 2, 3)))
    a = steps(-180, 180)
    m.grid(CARPET, np.stack([w.at(a, .0005, FLOOR), w.at(a, WALL, FLOOR, REACH)], 1), np.broadcast_to(Y, (len(a), 2, 3)))
    for k in range(-5, 6):      # ribs on the floor plate
        half = np.sqrt(max((WALL - .012) ** 2 - (k * .024) ** 2, 0))
        rounded_box(m, METAL, (k * .024, FLOOR + .0008, w.z - .014), (.004, .0020, half * 2), .0007)
    for q in range(-165, 180, 30):      # the wall's frames
        if abs(q) > 60:
            sweep(m, LINING, [w.at(q, WALL - .001, KNEE - .11), w.at(q, WALL - .001, .418)], w.out(q), circle(.0034, 5))
    # The turret's own ring turns round the room under the windows: marks every 15 degrees, and a red one where the gun points.
    sweep(m, RING, w.at(np.linspace(-180, 180, 60, endpoint=False), NECK - .0004, CEILING + .0016), Y, circle(.0016, 6), closed=True)
    for q in range(-180, 180, 15):
        rounded_box(m, RING, w.at(q, NECK - .0012, CEILING + .0040), (.0016, .0030 if q % 45 else .0046, .0014), .0004, turned(q))
    rounded_box(m, RED + "_turret", w.at(0, NECK - .0020, CEILING + .0036), (.0050, .0068, .0030), .0010, turned(0))


def turned(a):
    a = np.radians(a)
    return np.array([[np.cos(a), 0, -np.sin(a)], [0, 1, 0], [np.sin(a), 0, np.cos(a)]])


def fittings(m, w):
    seat = np.array([0, SEAT_Y, w.z - .012])
    interior.chair(m, *seat, .100, "jeep", SEAT_Y + .100)
    lathe(m, METAL, (0, FLOOR, seat[2]), Y, [(.030, 0), (.030, .006), (.014, .012), (.012, SEAT_Y - FLOOR - .045), (.0002, SEAT_Y - FLOOR - .044)], 14, crease=(1, 2))
    wheel = np.array([0, .400, seat[2] - .090])
    interior.steering(m, wheel, "van", .88)
    interior.column(m, wheel, wheel[2] - .050, "van", False)
    interior.pedals(m, 0, FLOOR, w.z - WALL * REACH + .034)
    # The instrument board under the front window, bent with the wall and leaning back.
    lean = [(WALL - .004, .336), (WALL - .018, .342), (WALL - .010, .412), (WALL - .001, .418)]
    band(m, DASH, w, -66, 66, lean)
    for s in (1, -1):
        m.poly(DASH, [w.at(66 * s, r, y) for r, y in lean], w.out(66 * s + 90 * s))
    for k, (q, r, at) in enumerate(((-21, .0135, .25), (-37, .0115, .62), (-52, .0115, .45), (21, .0135, .7), (37, .0115, .3), (52, .0115, .55))):
        n = unit(-w.out(q) + Y * .12)
        interior.dial(m, w.at(q, WALL - .0133, .390) + n * .0006, n, r, at)
        if q in (-37, 37):      # a tube stands before the dial while the player is in here (tubes.py)
            size = (.0170, .0115) if q < 0 else (.0140, .0140)
            to = w.at(q, WALL - .0240, .392)
            F = tubes.glass(m, "speed" if q < 0 else "radar", "green", to, n, *size)
            tubes.shell(m, DASH + tubes.END, to, F, *size, min(size) if q > 0 else .005, [(.0020, -.0110), (.0042, -.0060), (.0042, .0024), (.0030, .0040), (.0008, .0036), (-.0012, -.0004)], back=False)
        for d in (-3.2, 0, 3.2):
            p = w.at(q + d, WALL - .0165, .361)
            sweep(m, METAL if d else RED, [p, p + n * .005 + Y * (.004 if k % 2 else -.004)], X, circle(.0012, 5))
    # The gunner's handle on the right: in a headset a hand takes it and the trigger fires.
    stem, grip = w.at(52, WALL - .020, .346), np.array([.074, .388, w.z - .072])
    sweep(m, METAL, [stem, (stem + grip) / 2 - Y * .006, grip - Y * .014], X, circle(.0030, 7))
    lathe(m, RUBBER, grip, unit(np.array([0, 1.0, -.18])), [(.0002, -.016), (.0060, -.015), (.0072, -.010), (.0060, -.004), (.0066, .002), (.0056, .012), (.0075, .015), (.0060, .020), (.0002, .021)], 12)
    lathe(m, RED, grip + unit(np.array([0, 1.0, -.18])) * .0195, unit(np.array([0, .6, .8])), [(.0032, 0), (.0032, .0022), (.0002, .0028)], 10)
    # The handbrake stands on the floor at his left knee.
    brake = interior.handbrake(m, -.066, FLOOR + .004, seat[2] - .058, .012, SEAT_Y - FLOOR + .014, upright=True)
    # Shells in their rack on the left, the wireless on the right, an extinguisher behind it.
    for k, q in enumerate(range(-150, -84, 13)):
        lathe(m, BRASS, w.at(q, WALL - .017, FLOOR + .060), Y, [(.0002, 0), (.0118, 0), (.0118, .003), (.0104, .004), (.0104, .088), (.0092, .096)], 12, crease=(1, 2, 3))
        lathe(m, RED if k == 2 else METAL, w.at(q, WALL - .017, FLOOR + .060), Y, [(.0092, .096), (.0086, .108), (.0056, .126), (.0002, .137)], 12)
    for y in (FLOOR + .084, FLOOR + .140):
        sweep(m, DASH, w.at(steps(-157, -91), WALL - .0040, y), Y, circle(.0024, 5))
        sweep(m, SEAT, w.at(steps(-157, -91), WALL - .0290, y), Y, circle(.0018, 5))
    R = turned(98)
    box = w.at(98, WALL - .020, .378)
    rounded_box(m, DASH, box, (.080, .060, .036), .004, R)
    face = -w.out(98)
    side = np.cross(Y, face)
    interior.dial(m, box + face * .0184 + side * .020 + Y * .010, face, .0125, .5)
    for k in range(3):
        lathe(m, RUBBER, box + face * .018 - side * (.004 + .013 * k) + Y * .010, face, [(.0048, 0), (.0044, .006), (.0002, .0065)], 10)
        lathe(m, METAL, box + face * .018 + side * (.022 - .013 * k) - Y * .016, face, [(.0026, 0), (.0022, .004), (.0002, .0045)], 8)
    cable = [box - Y * .028 + side * .02, box - Y * .060 + side * .03 + face * .006, w.at(125, WALL - .008, .300), w.at(142, WALL - .006, .345), w.at(150, WALL - .006, .410)]
    sweep(m, RUBBER, cable, X, circle(.0022, 6))
    lathe(m, RED, w.at(66, WALL - .010, FLOOR + .010), Y, [(.0002, 0), (.0125, 0), (.0135, .004), (.0135, .070), (.0060, .082), (.0050, .090)], 14, crease=(1,))
    lathe(m, METAL, w.at(66, WALL - .010, FLOOR + .100), Y, [(.0065, -.010), (.0065, 0), (.0002, .002)], 10)
    return seat, wheel, grip, np.array(brake)


# ---------------------------------------------------------------- the room's hole in the body

def _halves(p, n, u, normal, at):
    """Triangles cut by a plane: those on the side `normal` points to, and the rest. Each a (points, normals, uvs)."""
    p, n, u = p.reshape(-1, 3, 3), n.reshape(-1, 3, 3), u.reshape(-1, 3, 2)
    d = p @ normal - at
    over, under = (d >= -1e-7).all(1), (d <= 1e-7).all(1) & ~(d >= -1e-7).all(1)
    front, back = [], []
    for t in np.where(~over & ~under)[0]:
        row = np.concatenate([p[t], n[t], u[t]], 1)
        a, b = [], []
        for i in range(3):
            j = (i + 1) % 3
            (a if d[t, i] >= 0 else b).append(row[i])
            if (d[t, i] >= 0) != (d[t, j] >= 0):
                cut = row[i] + (row[j] - row[i]) * (d[t, i] / (d[t, i] - d[t, j]))
                a.append(cut)
                b.append(cut)
        for poly, to in ((a, front), (b, back)):
            to += [q for k in range(1, len(poly) - 1) for q in (poly[0], poly[k], poly[k + 1])]

    def pack(sel, more):
        more = np.array(more).reshape(-1, 8)
        return tuple(np.concatenate([q[sel].reshape(-1, q.shape[-1]), more[:, a:b]]) for q, a, b in ((p, 0, 3), (n, 3, 6), (u, 6, 8)))
    return pack(over, front), pack(under, back)


def carve(mesh, names, outline, y0, y1):
    """Cuts an upright prism out of these materials (`outline` convex, (x, z)) and returns what was in it, by material."""
    planes = [(np.array([0, 1.0, 0]), y1), (np.array([0, -1.0, 0]), -y0)]
    mid = outline.mean(0)
    for a, b in zip(outline, np.roll(outline, -1, 0)):
        n = np.array([b[1] - a[1], a[0] - b[0]])
        n = n / np.linalg.norm(n) * np.sign(n @ (a - mid))
        planes.append((np.array([n[0], 0, n[1]]), n @ a))
    taken = {}
    for name in names:
        kept = []
        for chunk in mesh.parts[name]:
            rest = chunk
            for normal, at in planes:
                if not len(rest[0]):
                    break
                out, rest = _halves(*rest, normal, at)
                if len(out[0]):
                    kept.append(out)
            if len(rest[0]):
                taken.setdefault(name, []).append(rest)
        mesh.parts[name] = kept
    return taken


def furnish(mesh):
    """Builds the room into the finished tank."""
    lo = np.min([c[0].min(0) for c in mesh.parts["car_paint_turret"]], 0)
    hi = np.max([c[0].max(0) for c in mesh.parts["car_paint_turret"]], 0)
    w = Around((lo[2] + hi[2]) / 2)         # the renderer turns the turret about the same middle
    a = np.linspace(-180, 180, 32, endpoint=False)
    body = [k for k in mesh.parts if "glass" not in k]
    lid = carve(mesh, body, w.at(a, OUT - .003, 0)[:, (0, 2)], .40, .60)
    carve(mesh, body, w.at(a, WALL + .001, 0)[:, (0, 2)], KNEE - .002, CEILING + .001)
    carve(mesh, body, w.at(a, WALL + .001, 0, REACH)[:, (0, 2)], FLOOR - .001, KNEE)
    mesh.parts["car_paint_turret_lid"] = lid["car_paint_turret"]
    room = Mesh()
    cupola(room, w)
    basket(room, w)
    seat, wheel, grip, brake = fittings(room, w)
    flip = np.array([-1.0, 1, 1])           # drawn with the right hand at +x; the level is left-handed (interior.py `places`)
    for name, chunks in room.parts.items():
        own = name + "_inside"
        mesh.parts[own] = [((p * flip).reshape(-1, 3, 3)[:, ::-1].reshape(-1, 3), (n * flip).reshape(-1, 3, 3)[:, ::-1].reshape(-1, 3),
                            u.reshape(-1, 3, 2)[:, ::-1].reshape(-1, 2)) for p, n, u in chunks]
        mesh.tints[own] = SET[name] if name in SET else TINTS[name.replace("_turret", "") if name != RING else RING]
        mesh.extras[own] = {"enclosed": 1}
    mesh.anchors = {"seats": np.array([seat * flip]), "eye": np.array([[0, EYE_Y, w.z]]), "wheel": np.array([wheel * flip]), "trigger": np.array([grip * flip]),
                    "brake": brake * flip}
    mesh.about = {"wheel_axis": [round(float(q), 4) for q in AXIS], "wheel_r": round(interior.rim_radius("van") * .88, 5), "brake_turn": round(BRAKE_TURN * .6, 3)}      # (a long lever)
