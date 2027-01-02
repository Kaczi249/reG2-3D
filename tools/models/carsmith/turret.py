"""The inside of the tank: what its driver sees in the first-person view and in a VR headset.

The gun runs down the middle. He sits on its left and looks out of a window in the turret's front, beside it (turn 1223). All of
the room turns with the turret: the seat, the wheel, the board, the window (materials with `_turret`, and the renderer turns him,
his eyes and his hands by the same angle: `TurnRoom` in frame3d.cpp). Over the gun's breech the screen `crt_aim` shows the
hull from above and where the gun points on it: that is what tells him which way he will drive.

In a headset the gun is worked by hand (`WorkGun`, vr_play.cpp): shells stand in a rack on the gun's other side (`cockpit.shells`), one
goes into the breech (`cockpit.gun`, the middle of its mouth; the brass base in it is `_loaded`), and the lever on the
breech fires (`_firelever` about `cockpit.fire`). The shell in the hand is wpn_28, the empty case wpn_29 (propsmith/weapons.py).

The room is higher than the turret, or its window would be a slit. So everything here is a material that ends in `_inside`,
which the renderer draws only while the eye is in there (models3d_draw.cpp `Look::mInside`), and the turret's steel ends in
`_lid`, drawn only while it is not; so does what of the hull stands in the room's way. The room is drawn DROP too high
and lowered as it is put in. It is built on the finished body, in the .glb's own cells (1 cell = 4.15 m).
"""
import numpy as np

import interior
import tubes
from core import Mesh, circle, lathe, rounded_box, sweep, unit
from interior import AXIS, BRAKE, BRAKE_TURN, CARPET, DASH, DIAL, LINING, MARK, METAL, NEEDLE, ROOFING, RUBBER, SEAT, SEAT2, WHEEL, X, Y

BRASS, RED, BLOCK, GUN = interior.C + "_brass", interior.C + "_red", interior.C + "_block", interior.C + "_metal_gun"
FIRE, LOADED, SHELLS = interior.C + "_firelever", interior.C + "_loaded", interior.C + "_shells"
PALE = (.50, .55, .47)          # tanks are painted light inside
TINTS = {LINING: PALE, ROOFING: (.62, .66, .58), CARPET: (.085, .090, .080), DASH: (.075, .080, .070), SEAT: (.20, .135, .075),
         SEAT2: (.12, .125, .09), METAL: (.42, .43, .42), RUBBER: (.030, .030, .031), DIAL: (.80, .77, .66),
         MARK: (.030, .030, .032), NEEDLE: (.75, .06, .035), WHEEL: (.050, .046, .044), WHEEL + "_metal": (.42, .43, .42),
         BRAKE: (.034, .032, .032), BRAKE + "_metal": (.42, .43, .42), GUN: (.30, .32, .30),
         BRASS: (.62, .44, .16), RED: (.55, .045, .035), BLOCK: (.10, .22, .19),
         FIRE: (.55, .045, .035), FIRE + "_metal": (.42, .43, .42), LOADED: (.62, .44, .16), SHELLS: (.62, .44, .16), SHELLS + "_tip": (.34, .36, .30)}
SET = {"%s_%s_green%s" % (tubes.CRT, k, tubes.END): tubes.TONES["green"] for k in ("speed", "radar", "aim")}
SET[DASH + tubes.END] = TINTS[DASH]

DROP = .070
DRIVER = -.088                  # he sits that far to the left of the gun
EYE_Y, SEAT_Y, FLOOR = .500, .330, .200
SHELF, SILL, HEAD, TOP = .447, .458, .556, .566
FRONT, DEEP = -.118, -.195      # the wall with the window; below the shelf there is room for the legs and the gun
WINDOW = (-.166, -.036)
PLAN = [(-.186, None), (-.172, 0), (.110, 0), (.150, .040)]      # the front edge of the walls' plan: x, how far behind the front
BACK = [(.150, .080), (.110, .130), (-.130, .130), (-.186, .070)]
BORE, MOUTH = .0126, (0, .405, -.052)   # the middle of the breech's opening
SHELL_R, SHELL = .0118, .100            # 41 cm long
RACK_X, RACK_Z, RACK_Y = .070, (-.034, .062), .335
FIRE_TURN = .75


def outline(front):
    return [(x, front + (.016 if d is None else d)) for x, d in PLAN] + BACK


def box_room(m, z):
    """The walls, the shelf over the legs, floor and roof, all seen from inside."""
    mid = np.array([0, 0, z])
    at = lambda x, y, dz: np.array([x, y, z + dz])

    def wall(mat, a, b, y0, y1):
        n = np.cross(at(b[0], 0, b[1]) - at(a[0], 0, a[1]), Y)
        p = (at(a[0], 0, a[1]) + at(b[0], 0, b[1])) / 2
        n = unit(n) * np.sign(n @ (mid - p))
        k = max(2, int(np.hypot(b[0] - a[0], b[1] - a[1]) / .03) + 1)
        line = [(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t) for t in np.linspace(0, 1, k)]
        g = np.array([[at(x, y, d) for y in np.linspace(y0, y1, max(2, int((y1 - y0) / .05) + 1))] for x, d in line])
        m.grid(mat, g, np.broadcast_to(n, g.shape))
    low, high = outline(DEEP), outline(FRONT)
    for o, y0, y1 in ((low, FLOOR, SHELF), (high, SHELF, TOP)):
        for i, a in enumerate(o):
            b = o[(i + 1) % len(o)]
            if o is high and i == 1:        # the front: round the window
                wall(LINING, a, (WINDOW[0], FRONT), y0, y1)
                wall(LINING, (WINDOW[1], FRONT), b, y0, y1)
                wall(LINING, (WINDOW[0], FRONT), (WINDOW[1], FRONT), y0, SILL)
                wall(LINING, (WINDOW[0], FRONT), (WINDOW[1], FRONT), HEAD, y1)
            else:
                wall(LINING, a, b, y0, y1)
    for part in (((-.186, DEEP), (.110, DEEP), (.110, FRONT), (-.186, FRONT)), ((.110, DEEP), (.150, DEEP), (.150, FRONT + .040), (.110, FRONT))):        # (one piece would have a hollow corner)
        m.poly(DASH, [at(x, SHELF, d) for x, d in part], -Y)
    m.poly(CARPET, [at(x, FLOOR, d) for x, d in low], Y)
    m.poly(ROOFING, [at(x, TOP, d) for x, d in high], -Y)
    for k in range(-7, 7):                  # ribs on the floor plate, and frames up the walls
        rounded_box(m, METAL, at(k * .024, FLOOR + .0008, -.030), (.004, .0020, .30), .0007)
    for x, d, n in ((-.186, -.040, X), (-.186, .030, X), (.150, -.030, -X), (.150, .060, -X), (-.060, .130, -np.cross(X, Y)), (.050, .130, -np.cross(X, Y))):
        sweep(m, LINING, [at(x, FLOOR + .01, d) + n * .0006, at(x, TOP - .002, d) + n * .0006], n, circle(.0034, 5))
    for s in (1, -1):                       # beams under the roof
        sweep(m, ROOFING, [at(-.18, TOP - .0005, s * .075 + .01), at(.145, TOP - .0005, s * .075 + .01)], Y, circle(.0036, 6))


def window(m, z):
    """The opening beside the gun: a deep reveal, the edge of the armoured glass in it, a frame screwed on inside, a pad for the forehead."""
    (x0, x1), deep = WINDOW, FRONT - .018
    at = lambda x, y, dz: np.array([x, y, z + dz])
    c = at((x0 + x1) / 2, (SILL + HEAD) / 2, FRONT)
    for a, b in (((x0, SILL), (x1, SILL)), ((x1, SILL), (x1, HEAD)), ((x1, HEAD), (x0, HEAD)), ((x0, HEAD), (x0, SILL))):
        q = [at(*a, FRONT), at(*b, FRONT), at(*b, deep), at(*a, deep)]
        n = c - (q[0] + q[1]) / 2
        m.poly(DASH, q, unit(n * (1, 1, 0)))

    def loop(grow, dz, r=.008):
        out = []
        for sx, sy, a0 in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
            cx, cy = (x1 if sx > 0 else x0) + sx * (grow - r), (HEAD if sy > 0 else SILL) + sy * (grow - r)
            out += [at(cx + r * np.cos(q), cy + r * np.sin(q), dz) for q in np.radians(np.linspace(a0, a0 + 90, 5))]
        return np.array(out)
    Z = np.array([0, 0, 1.0])
    sweep(m, BLOCK, loop(.0004, FRONT - .010, .003), Z, circle(.0024, 5), closed=True)
    sweep(m, METAL, loop(.0036, FRONT + .0008), Z, circle(.0034, 7), closed=True)
    for x in np.linspace(x0 - .0036, x1 + .0036, 6):
        for y in (SILL - .0036, HEAD + .0036):
            lathe(m, METAL, at(x, y, FRONT + .0036), Z, [(.0019, -.001), (.0019, .0008), (.0011, .0014), (.0002, .0014)], 6)
    sweep(m, SEAT2, [at(x0 + .010, HEAD + .0068, FRONT + .0045), at(x1 - .010, HEAD + .0068, FRONT + .0045)], Y, circle(.0044, 8), round_ends=2)
    # something to hold on to, left of it
    sweep(m, RUBBER, [at(-.186, y, d) + X * r for r, y, d in ((0, .480, -.078), (.012, .484, -.078), (.012, .530, -.078), (0, .534, -.078))], np.array([0, 0, 1.0]), circle(.0026, 7))


def hatch(m, z):
    at = lambda x, y, dz: np.array([x, y, z + dz])
    c = at(-.030, TOP, .035)
    lathe(m, LINING, c, -Y, [(.0700, 0), (.0700, .0030), (.0660, .0045), (.0002, .0045)], 28, crease=(1, 2))
    a = np.linspace(0, 2 * np.pi, 32, endpoint=False)
    sweep(m, RUBBER, c + np.stack([.0725 * np.cos(a), 0 * a - .0012, .0725 * np.sin(a)], 1), Y, circle(.0026, 6), closed=True)
    sweep(m, METAL, [c + np.array(q) for q in ((-.022, -.004, .020), (-.022, -.016, .020), (.022, -.016, .020), (.022, -.004, .020))], np.array([0, 0, 1.0]), circle(.0022, 6))
    for s in (1, -1):
        rounded_box(m, METAL, c + np.array([s * .030, -.003, .070]), (.016, .006, .012), .002)
    lamp = at(.090, TOP, .030)
    lathe(m, METAL, lamp, -Y, [(.0135, 0), (.0135, .004), (.0105, .006), (.0102, .003)], 14, crease=(1,))
    lathe(m, DIAL, lamp, -Y, [(.0102, .0035), (.006, .0066), (.0002, .0074)], 14)


def screen(m, picture, to, n, size, corner):
    """A tube in its shell; behind it a plain plate, as the set is there only while somebody sits in here."""
    F = tubes.glass(m, picture, "green", to, n, *size)
    tubes.shell(m, DASH + tubes.END, to, F, *size, corner, [(.0020, -.0125), (.0046, -.0060), (.0046, .0024), (.0032, .0040), (.0008, .0036), (-.0012, -.0004)], back=False)
    w, h = size
    m.poly(METAL, [to - n * .0120 + F @ np.array([x * (w + .002), y * (h + .002), 0]) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))], n)


def shell(m, base, axis, mat=SHELLS, tip=SHELLS + "_tip"):
    """One round, `base` = the middle of its foot."""
    lathe(m, mat, base, axis, [(.0002, 0), (SHELL_R, 0), (SHELL_R, .0022), (SHELL_R - .0010, .0030), (SHELL_R - .0010, .060), (.0092, .066)], 14, crease=(1, 2, 3))
    lathe(m, tip, base, axis, [(.0092, .066), (.0090, .074), (.0066, .088), (.0026, .098), (.0002, SHELL)], 14)


def gun(m, z):
    """The breech beside him, the gun running out under the shelf, the screen over it, and the lever that fires."""
    at = lambda x, y, dz: np.array([x, y, z + dz])
    ahead, back = np.array([0, 0, -1.0]), np.array([0, 0, 1.0])
    x, y, d = MOUTH
    # The block: four bars round the bore, so that one looks into it.
    w, h, long_ = .050, .058, .058
    for c, s in (((x, y + .0215, d - long_ / 2), (w, .015, long_)), ((x, y - .0215, d - long_ / 2), (w, .015, long_)),
                 ((x + .0195, y, d - long_ / 2), (.011, .030, long_)), ((x - .0195, y, d - long_ / 2), (.011, .030, long_))):
        rounded_box(m, GUN, at(*c), s, .0022)
    lathe(m, METAL, at(*MOUTH), back, [(.0155, -.004), (.0155, .0010), (.0136, .0016), (BORE, -.0010), (BORE, -.050)], 20, crease=(1, 2, 3))
    lathe(m, RUBBER, at(x, y, d - .050), back, [(BORE, 0), (.0002, .0001)], 16)
    lathe(m, GUN, at(x, y, d - long_ + .002), ahead, [(.0250, 0), (.0250, .010), (.0215, .016), (.0215, -DEEP - .110)], 20, crease=(1,))
    lathe(m, METAL, at(x, y + .0335, d), ahead, [(.0002, -.002), (.0070, -.002), (.0070, .100), (.0046, .102), (.0046, .145)], 12, crease=(1, 2, 3))      # the recuperator
    rounded_box(m, METAL, at(x, y - .047, d - .022), (.030, .030, .014), .0020)       # the block that closes it, let down
    sweep(m, METAL, [at(x + .027, y - .014, d - .020), at(x + .031, y - .016, d + .012), at(x + .031, y - .016, d + .064)], Y, circle(.0026, 6), round_ends=1)        # the guard on the loader's side
    # (the base of the round that is in it)
    lathe(m, LOADED, at(x, y, d - .0015), back, [(.0122, -.004), (.0122, 0), (.0046, 0), (.0046, -.0006), (.0002, -.0006)], 18, crease=(1, 2, 3))
    # The lever: the handbrake's own shape, standing on the block's side to him.
    part = Mesh()
    pin, grip = interior.handbrake(part, x - .0190, y + .0330, z + d - .014, .004, .050, upright=True)
    for name, chunks in part.parts.items():
        m.parts.setdefault({BRAKE: FIRE, BRAKE + "_metal": FIRE + "_metal"}.get(name, name), []).extend(chunks)
    eye = at(DRIVER, EYE_Y, 0)
    to = at(.006, .512, FRONT + .020)
    screen(m, "aim", to, unit(eye - to), (.0230, .0230), .004)
    to = at(.078, .512, FRONT + .024)
    screen(m, "radar", to, unit(eye - to), (.0160, .0160), .0160)
    # The rack on the gun's other side.
    zs = np.linspace(*RACK_Z, 4)
    for q in zs:
        shell(m, at(RACK_X, RACK_Y, q), Y)
    rounded_box(m, DASH, at(RACK_X, (FLOOR + RACK_Y) / 2, (RACK_Z[0] + RACK_Z[1]) / 2), (.034, RACK_Y - FLOOR, RACK_Z[1] - RACK_Z[0] + .034), .003)
    for s in (1, -1):
        rounded_box(m, DASH, at(RACK_X + s * .0155, RACK_Y + .012, (RACK_Z[0] + RACK_Z[1]) / 2), (.003, .024, RACK_Z[1] - RACK_Z[0] + .034), .001)
    return np.array([pin, grip]), np.array([at(RACK_X, RACK_Y + SHELL / 2, q) for q in RACK_Z])


def fittings(m, z):
    at = lambda x, y, dz: np.array([x, y, z + dz])
    seat = at(DRIVER, SEAT_Y, -.006)
    interior.chair(m, *seat, .094, "jeep", SEAT_Y + .100)
    lathe(m, METAL, (DRIVER, FLOOR, seat[2]), Y, [(.030, 0), (.030, .006), (.014, .012), (.012, SEAT_Y - FLOOR - .045), (.0002, SEAT_Y - FLOOR - .044)], 14, crease=(1, 2))
    wheel = at(DRIVER, .398, -.094)
    interior.steering(m, wheel, "van", .84)
    interior.column(m, wheel, wheel[2] - .050, "van", False)
    interior.pedals(m, DRIVER, FLOOR, z + DEEP + .034)
    # The instrument board under the window, leaning back.
    x0, x1 = -.184, -.032
    lean = [(.361, -.148), (.366, -.156), (.440, -.138), (.4465, -.130)]
    g = np.array([[at(x, y, d) for y, d in lean] for x in np.linspace(x0, x1, 7)])
    face = unit(np.array([0, .018, .074]) * (1, 1, 1))
    m.grid(DASH, g, np.broadcast_to(face, g.shape))
    for x, s in ((x0, -1), (x1, 1)):
        m.poly(DASH, [at(x, y, d) for y, d in lean] + [at(x, SHELF, DEEP), at(x, .361, DEEP)], X * s)
    on = lambda x, y, off=.0006: at(x, y, np.interp(y, [.366, .440], [-.156, -.138])) + face * off
    for x, y, r, t in ((DRIVER - .016, .420, .0115, .25), (DRIVER + .016, .420, .0115, .62), (-.046, .418, .0100, .45), (-.046, .388, .0100, .7)):
        interior.dial(m, on(x, y), face, r, t)
    for k in range(5):
        p = on(-.174 + .0115 * k, .380)
        lathe(m, METAL, p, face, [(.0026, 0), (.0022, .0012), (.0002, .0014)], 8)
        sweep(m, RED if k == 4 else METAL, [p, p + face * .006 + Y * (.004 if k % 2 else -.004)], X, circle(.0012, 5))
    screen(m, "speed", on(-.152, .416, .010), unit(np.array([.20, .30, 1.0])), (.0200, .0135), .005)
    # The handbrake stands on the floor at his left knee.
    brake = interior.handbrake(m, DRIVER - .062, FLOOR + .004, seat[2] - .058, .012, SEAT_Y - FLOOR + .014, upright=True)
    # The wireless on the far wall, an extinguisher behind it, a box behind him.
    c, n = at(.150 - .020, .470, .020), -X
    rounded_box(m, DASH, c, (.036, .060, .084), .004)
    side = np.array([0, 0, 1.0])
    interior.dial(m, c + n * .0184 - side * .020 + Y * .010, n, .0125, .5)
    for k in range(3):
        lathe(m, RUBBER, c + n * .018 + side * (.004 + .013 * k) + Y * .010, n, [(.0048, 0), (.0044, .006), (.0002, .0065)], 10)
        lathe(m, METAL, c + n * .018 - side * (.022 - .013 * k) - Y * .016, n, [(.0026, 0), (.0022, .004), (.0002, .0045)], 8)
    sweep(m, RUBBER, [c - Y * .028, c - Y * .060 + n * .006, at(.146, .350, .060), at(.146, .300, .085)], X, circle(.0022, 6))
    lathe(m, RED, at(.118, FLOOR + .010, .076), Y, [(.0002, 0), (.0125, 0), (.0135, .004), (.0135, .070), (.0060, .082), (.0050, .090)], 14, crease=(1,))
    lathe(m, METAL, at(.118, FLOOR + .100, .076), Y, [(.0065, -.010), (.0065, 0), (.0002, .002)], 10)
    rounded_box(m, DASH, at(-.050, .500, .118), (.110, .044, .024), .003)
    return seat, wheel, np.array(brake)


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
    shell_ = mesh.parts["car_paint_turret_lid"]
    lo, hi = np.min([c[0].min(0) for c in shell_], 0), np.max([c[0].max(0) for c in shell_], 0)
    z = (lo[2] + hi[2]) / 2                 # the renderer turns the turret about the same middle
    a = np.linspace(0, 2 * np.pi, 32, endpoint=False)
    reach = max(np.hypot(x, d) for x, d in outline(DEEP)) + .004
    body = [k for k in mesh.parts if "turret" not in k]
    taken = carve(mesh, body, np.stack([reach * np.sin(a), z + reach * np.cos(a)], 1), FLOOR - DROP - .002, TOP - DROP + .002)
    for name, chunks in taken.items():      # seen from outside as before
        mesh.parts[name + "_lid"] = chunks
        if name in mesh.extras:
            mesh.extras[name + "_lid"] = dict(mesh.extras[name])
        if name in mesh.tints:
            mesh.tints[name + "_lid"] = mesh.tints[name]
    room = Mesh()
    box_room(room, z)
    window(room, z)
    hatch(room, z)
    fire, rack = gun(room, z)
    seat, wheel, brake = fittings(room, z)
    flip, down = np.array([-1.0, 1, 1]), np.array([0, DROP, 0])           # drawn with the right hand at +x; the level is left-handed (interior.py `places`)
    for name, chunks in room.parts.items():
        own = name + "_turret_inside"
        mesh.parts[own] = [(((p - down) * flip).reshape(-1, 3, 3)[:, ::-1].reshape(-1, 3), (n * flip).reshape(-1, 3, 3)[:, ::-1].reshape(-1, 3),
                            u.reshape(-1, 3, 2)[:, ::-1].reshape(-1, 2)) for p, n, u in chunks]
        mesh.tints[own] = SET[name] if name in SET else TINTS[name]
        mesh.extras[own] = {"enclosed": 1}
    place = lambda p: (np.asarray(p) - down) * flip
    mesh.anchors = {"seats": np.array([place(seat)]), "eye": np.array([place([DRIVER, EYE_Y, z])]), "wheel": np.array([place(wheel)]), "brake": place(brake),
                    "fire": place(fire), "shells": place(rack), "gun": np.array([place(np.array(MOUTH) + [0, 0, z])]), "turret": np.array([[0, 0, z]])}
    mesh.about = {"wheel_axis": [round(float(q), 4) for q in AXIS], "wheel_r": round(interior.rim_radius("van") * .84, 5), "brake_turn": round(BRAKE_TURN * .6, 3),      # (a long lever)
                  "fire_turn": FIRE_TURN}
