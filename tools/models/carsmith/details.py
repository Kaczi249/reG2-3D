"""Working hardware: what makes a pressed shell look like a machine that is used and repaired.

The official renders of the game's cars are heavy: thick bumpers with blocks on them, deep grilles, boards under the
doors, louvres, lids and hinges. `kit` in styles.py names what a car carries; everything is seated on the finished hull.
The parts are at least a thousandth of a cell proud of the panel, or slim.py would take them out again.
"""
import numpy as np

import parts as P
from core import circle, lathe, rounded_box, rrect, sweep, unit

UP = np.array([0, 1.0, 0])


def _at(car, s, y, z):
    p, n = car.hull.side(s, float(y), float(z))
    return p, unit(n)


def _door_free(car, s, z, gap=.012):
    return all(d["side"] != s or z < d["z0"] - gap or z > d["z1"] + gap for d in car.doors)


def _roof_front(car, x, dz):
    """A point on the roof `dz` behind the head of the windscreen, whose corners are set back."""
    st, h = car.st, car.hull
    s = np.clip(abs(x) / max(float(h.G(st["zh"])), 1e-3), 0, 1) ** st["bow_exp"]
    return h.top_y(x, st["zh"] + .75 * st["bow"] * s + dz)


def visor(car):
    """The sheet metal peak over a truck's windscreen, on three stays."""
    st, m = car.st, car.m
    half = float(car.hull.R(st["zh"])) * .86
    reach, rows = .034, []
    for x in np.linspace(-half, half, 13):
        p, n = _roof_front(car, x, .010)
        a, t = p + n * .0015, 1 - .55 * (abs(x) / half) ** 4
        b = p + np.array([0, -.004 - .006 * (x / half) ** 2, -reach * t])
        rows.append([a + UP * .0035, b + UP * .0025, b - UP * .0020, a - UP * .0030])
    g = np.array(rows)
    f = np.cross(g[7, 1] - g[6, 0], g[6, 1] - g[7, 0])[1] < 0
    for k in range(3):
        q = g[:, k:k + 2]
        m.grid("car_paint", q, uv=car.sheet("roof", q.reshape(-1, 3)).reshape(13, 2, 2), flip=f)
    for i, s in ((0, -1), (-1, 1)):
        m.poly("car_paint", g[i], (s, 0, 0), car.sheet("roof", g[i]))
    sweep(m, "car_trim", g[:, 1:3].mean(1), UP, rrect(.0022, .0034, .0008, 1))


def marker_lamps(car):
    """Five clearance lamps on the brow of a big cab."""
    st = car.st
    for x in np.linspace(-.72, .72, 5) * float(car.hull.R(st["zh"])):
        p, n = _roof_front(car, x, .030)
        rounded_box(car.m, "car_chrome", p + UP * .003, (.017, .010, .020), .002)
        rounded_box(car.m, "car_lamp", p + UP * .004 - [0, 0, .010], (.012, .006, .004), .001)


def cowl(car):
    """The air intake at the foot of the windscreen."""
    st = car.st
    if st["zc"] - car.hull.zn < .12:
        return
    from extras import slats
    slats(car, 0, st["hood_wc"] * .42, st["zc"] - .030, st["zc"] - .010, 3, .0028, role="hood")


def hinges(car):
    """Two knuckles at the edge every swinging leaf turns on; they stay with the body."""
    st, h = car.st, car.hull
    for d in car.doors:
        if d["kind"] != "swing" or d.get("gull") or d["fold"]:
            continue
        rear = d["hinge"] == "rear"
        if d["post_z1" if rear else "post_z0"]:
            continue
        z = d["z1"] + .006 if rear else d["z0"] - .006
        lo, hi = st["sill"] * st["H"] + .030, min(float(h.B(z)), float(h.F(z))) - .020
        for t in (.12, .88):
            y = lo + (hi - lo) * t
            if any(np.hypot(z - a, y - r) < car.arch_r + .010 for a, r in car.axles):
                continue
            p, n = _at(car, d["side"], y, z)
            lathe(car.m, "car_chrome", p + n * .0015 - UP * .008, UP, [(.0004, 0), (.0034, .0004), (.0034, .0156), (.0004, .016)], 6, crease=(1, 2))


def fuel_cap(car):
    """A filler lid over the right rear wheel."""
    h, st = car.hull, car.st
    a, r = car.axles[-1]
    for dz in (.0, .035, -.035, .06):
        z, y = a + dz, r + car.arch_r + .024
        if z < h.ztl - .02 and _door_free(car, 1, z, .018) and y < float(h.F(z)) - .008:
            p, n = _at(car, 1, y, z)
            lathe(car.m, "car_chrome", p, n, [(.0125, -.002), (.0120, .0022), (.0085, .0030), (.0080, .0050), (.0004, .0055)], 12, crease=(1, 2))
            return


def board(car):
    """A ribbed step between the wheels with a bright nosing."""
    st, h, m = car.st, car.hull, car.m
    if len(car.axles) < 2 or st["skirt"]:
        return
    a, b = car.axles[0][0] + car.arch_r + .018, car.axles[1][0] - car.arch_r - .018
    if b - a < .12:
        return
    y = st["sill"] * st["H"] - .001
    z = np.linspace(a, b, 12)
    for s in (1, -1):
        x = np.array([min(float(h.Wlow(q)) + .004, float(car.o.width(q)) - .002) for q in z])
        x = np.minimum(x, np.percentile(x, 60))
        pts = np.stack([s * (x - .016), np.full(12, y), z], 1)
        # (turn 1153: a beam of bright metal with a dark tread, as under the doors of the official Cop Car)
        sweep(m, "car_chrome", pts - [0, .0030, 0], UP, rrect(.0160, .0085, .0022, 1))
        for k in (-.006, .001, .008):
            sweep(m, "car_trim", pts + [s * k, .0060, 0], UP, rrect(.0020, .0014, .0004, 1))


def rocker(car):
    """A bright beam along the sill from arch to arch, flush with the flank: the lower edge of a body without a step."""
    st, h, m = car.st, car.hull, car.m
    if len(car.axles) < 2:
        return
    a, b = car.axles[0][0] + car.arch_r + .016, car.axles[1][0] - car.arch_r - .016
    if b - a < .12:
        return
    y = st["sill"] * st["H"] - .0005
    z = np.linspace(a, b, 12)
    for s in (1, -1):
        x = np.array([min(float(h.Wlow(q)) - st["tuck"] * .5, float(car.o.width(q)) - .003) for q in z])
        pts = np.stack([s * (x - .007), np.full(12, y - .002), z], 1)
        sweep(m, "car_chrome", pts, UP, rrect(.0070, .0062, .0020, 1))


def fogs(car):
    """A pair of lamp pods hung on the bumper outside its rams (the official Taxi Xpress); dark glass, they do not burn."""
    st, h, m = car.st, car.hull, car.m
    line = getattr(car, "front_bar", None)
    if line is None:
        return
    x = h.We0 * .60
    z = float(np.interp(x, line[:, 0], line[:, 2])) - st["bumper"][3] * st["bumper_size"] * .5
    y = st["bumper"][1] * st["H"] - .002
    for s in (1, -1):
        had = m.counts()
        P.bar_lamp(m, np.array([s * x, y, max(z, -car.o.L / 2 + .007)]), np.array([0, 0, -1.0]), .0125, .0085, "car_trim", bezel="car_chrome", r=.6, depth=.005)
        m.whole(had)


def spear(car):
    """The bright moulding down the flank, cut where the doors are: each piece moves with its panel."""
    st, h, m = car.st, car.hull, car.m
    share = st["spear"]
    if not share:
        return
    y = share * st["H"]
    a, b = car.axles[0][0], car.axles[-1][0]
    ra = car.arch_r + .012
    k = lambda r: np.sqrt(max(ra * ra - (y - r) ** 2, 0)) if y < r + ra else 0
    a, b = a + k(car.axles[0][1]), b - k(car.axles[-1][1])
    for s in (1, -1):
        cuts = [a]
        own = []
        for d in [d for d in car.doors if d["side"] == s]:
            own.append((max(d["z0"], a), min(d["z1"], b), "_door_%d" % d["index"]))
        at, runs = a, []
        for u, v, n in sorted(own):
            runs += [(at, u, ""), (u, v, n)]
            at = v
        runs.append((at, b, ""))
        for u, v, n in runs:
            if v - u > .022:
                P.side_line(m, h, s, np.linspace(u + .004, v - .004, max(3, int((v - u) / .03))), y, "car_chrome" + n, w=.0042, t=.0032, taper=False)


def side_louvres(car):
    """Slots pressed in the flank between the front wheel and the door."""
    st, h, m = car.st, car.hull, car.m
    front = min([d["z0"] for d in car.doors], default=car.axles[0][0] + .2)
    a = car.axles[0][0] + car.arch_r + .014
    n = int((front - .016 - a) / .012)
    y0, y1 = st["sill"] * st["H"] + .040, float(h.F(a)) - .034
    if n < 2 or y1 - y0 < .03:
        a, n = None, 0
    for s in (1, -1):
        for k in range(min(n, 5)):
            z = a + .006 + k * .012
            q = [_at(car, s, y, z) for y in np.linspace(y1 - .034, y1, 3)]
            sweep(m, "car_trim", np.array([p + n * .0005 for p, n in q]), unit(np.array([n for p, n in q])), rrect(.0030, .0018, .0008, 1))


def ports(car):
    """Three ringed portholes high on the wing, ahead of the door."""
    st, h, m = car.st, car.hull, car.m
    front = min([d["z0"] for d in car.doors], default=car.axles[0][0] + .2)
    b, r = front - .020, .0085
    for s in (1, -1):
        for k in range(3):
            z = b - r - k * .025
            y = float(h.F(z)) - .036
            a, wr = car.axles[0]
            if z < h.zn + .05 or np.hypot(z - a, y - wr) < car.arch_r + r + .004:
                continue
            p, n = _at(car, s, y, z)
            lathe(m, "car_chrome", p, n, [(r * 1.25, -.002), (r * 1.20, .0030), (r * .92, .0036), (r * .80, .0012)], 12, crease=(1,))
            lathe(m, "car_trim", p, n, [(r * .84, .0014), (.0003, .0014)], 12)


def pipes(car):
    """Exhausts led out of the wing and along the sill under a pierced shield."""
    st, h, m = car.st, car.hull, car.m
    a, b = car.axles[0][0] + car.arch_r + .016, car.axles[-1][0] - car.arch_r - .020
    if len(car.axles) < 2 or b - a < .12:
        return
    y = st["sill"] * st["H"] + .004
    z = np.linspace(a, b, 12)
    for s in (1, -1):
        x = np.array([min(float(h.Wlow(q)), float(car.o.width(q)) - .010) for q in z])
        x = np.full(12, np.percentile(x, 40))
        pts = np.stack([s * x, np.full(12, y), z], 1)
        pts[0] += [-s * .016, .012, -.004]
        sweep(m, "car_chrome", pts, UP, circle(.0085, 8))
        lathe(m, "car_trim", pts[-1], (0, 0, 1), [(.0062, .0006), (.0003, .0006)], 8)
        for q in np.linspace(a + .04, b - .03, 7):
            sweep(m, "car_trim", [[s * (x[0] + .0078), y - .003, q - .005], [s * (x[0] + .0078), y + .004, q + .005]], (s, 0, 0), rrect(.0022, .0016, .0005, 1))


def bonnet_louvres(car):
    """Rows of cooling slots along both edges of a truck's bonnet, and the latches that hold it."""
    st, h = car.st, car.hull
    a, b = h.zn + .035, st["zc"] - .040
    if b - a < .07:
        return
    from extras import slats
    for s in (1, -1):
        x = float(h.R((a + b) / 2)) * .60
        slats(car, s * x, .020, a + .2 * (b - a), b - .1 * (b - a), int(np.clip((b - a) / .018, 4, 8)), .0040, role="hood")


def rib(car):
    """The raised spine down the middle of the bonnet, with a mascot at its nose."""
    st, h, m = car.st, car.hull, car.m
    a, b = h.zn + .012, st["zc"] - .034
    if b - a < .08 or any(not x for x, *_ in st["strips"]) or st.get("engine_front") or st.get("hoodscoop"):
        return
    z = np.linspace(a, b, 10)
    q = [h.top_y(0, v) for v in z]
    sweep(m, "car_chrome", np.array([p for p, n in q]), unit(np.array([n for p, n in q])), [(-.0042, -.001), (-.0024, .0036), (.0024, .0036), (.0042, -.001)])
    p = q[0][0]
    lathe(m, "car_chrome", p + UP * .006 + [0, 0, .018], (0, 0, -1), [(.0004, -.022), (.0042, -.006), (.0052, .006), (.0030, .014), (.0004, .016)], 8)


def tow_hooks(car):
    st, h, m = car.st, car.hull, car.m
    y = st["bumper"][1] * st["H"] - .026 if st["bumper"] else st["sill"] * st["H"]
    for s in (1, -1):
        c = np.array([s * h.We0 * .55, y, -car.o.L / 2 + .016])
        a = np.radians(np.linspace(-150, 150, 9))
        sweep(m, "car_trim", c + np.stack([a * 0, np.sin(a) * .010, -np.cos(a) * .010], 1), (1, 0, 0), circle(.0032, 5))


def grab_rails(car):
    """A bar to climb in by, behind each door of a cab, and two rungs below it."""
    st, h, m = car.st, car.hull, car.m
    for s in (1, -1):
        ds = [d for d in car.doors if d["side"] == s]
        if not ds:
            continue
        z = max(d["z1"] for d in ds) + .010
        if z < h.z1 - .012:
            y = np.linspace(float(h.B(z)) + .012, float(h.E(z)) - .030, 5)
            q = [_at(car, s, v, z) for v in y]
            lift = np.array([.0005, .0085, .0085, .0085, .0005])
            sweep(m, "car_chrome", np.array([p + n * k for (p, n), k in zip(q, lift)]), (0, 0, 1), circle(.0028, 5))


def west_coast(car):
    """The tall square mirrors of a truck on their bracket."""
    st, h, m = car.st, car.hull, car.m
    z = st["zc"] + st["bow"] + .010
    for s in (1, -1):
        p, n = _at(car, s, float(h.B(z)) + .055, z)
        x = min(abs(p[0]) + .020, car.o.W / 2 - .010)
        c = np.array([s * x, p[1] + .012, z - .004])
        for dy in (-.020, .020):
            sweep(m, "car_chrome", [p + [0, dy, .004], c + UP * dy], UP, circle(.0020, 5))
        rounded_box(m, "car_chrome", c, (.017, .056, .007), .003)
        m.poly("car_trim", [c + [a * .0065, b * .024, .0040] for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))], (0, 0, 1))


def blocks(car):
    """The great rams on the corners of a police bumper."""
    st, h, m = car.st, car.hull, car.m
    mat, y, bh, bd = st["bumper"]
    for s in (1, -1):
        had = len(m.parts.get(mat, ()))
        rounded_box(m, mat, (s * h.We0 * .70, y * st["H"] + .004, -car.o.L / 2 + .024), (h.We0 * .42, bh * 1.75, .046), .007, uv=(.5, .5) if mat == "car_bumper" else None)
        m.shy += [(mat, k) for k in range(had, len(m.parts[mat]))]


def rivets(car):
    """A row of heads along the rail over the doors and round the back of the cab."""
    st, h, m = car.st, car.hull, car.m
    a, b = st["zh"] + .012, (h.z1 if st.get("cab_end") else h.ztl) - .020
    for s in (1, -1):
        for z in np.arange(a, b, .030):
            y = float(car.win_top(z)) + st["rail"] * .70 + .012
            if y > float(h.E(z)) - .002:
                continue
            p, n = _at(car, s, y, z)
            lathe(m, "car_paint", p, n, [(.0038, -.0005), (.0026, .0020), (.0003, .0026)], 6, uv=car.sheet("roof", p)[0])


KITS = {"visor": visor, "markers": marker_lamps, "cowl": cowl, "hinges": hinges, "cap": fuel_cap, "board": board, "spear": spear, "side_louvres": side_louvres,
        "bonnet_louvres": bonnet_louvres, "rib": rib, "hooks": tow_hooks, "grab": grab_rails, "west": west_coast, "blocks": blocks, "ports": ports, "pipes": pipes, "rivets": rivets, "rocker": rocker, "fogs": fogs}


def add(car):
    if car.st.get("wreck"):
        return
    for k in car.st["kit"]:
        KITS[k](car)
