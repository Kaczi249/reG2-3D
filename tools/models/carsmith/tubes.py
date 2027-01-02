"""The picture tubes on a car's dashboard: which it has, where, in what case. GTA2 is a retro-futuristic city.

A tube is a piece of bulging glass whose material says what it shows, car_trim_cabin_crt_<picture>_<tone>_set. The renderer
paints the picture itself (port/3D/shader/models.frag.glsl, Crt) from the car's own numbers.

Everything here goes into materials that end in `_set`: the renderer neither draws nor uploads them but for the car the
player sits in. So a set stands in front of what the board has without it (the lid of the glove box), never in its place.

A line of SETS is "case | tube tube ..", a tube is place.picture.tone[*size]:
  C  on top of the dashboard, from the middle outwards; a second C stands beside the first
  P  on top, before the passenger          L  on top, in the corner by the driver's door
  D  on top, low, behind the steering wheel   H  hung from the roof beside the mirror
  B  in the board, over the glove box
"""
import numpy as np

from cabincheck import first_hits
from core import circle, lathe, rounded_box, rrect, sweep, unit

X, Y = np.array([1.0, 0, 0]), np.array([0, 1.0, 0])
C = "car_trim_cabin"
CRT, END = C + "_crt", "_set"
TONES = {"amber": (1.0, .50, .08), "green": (.20, 1.0, .34), "cyan": (.12, .85, 1.0), "red": (1.0, .16, .08), "violet": (.86, .24, 1.0),
         "ice": (.62, .80, 1.0), "lime": (.62, 1.0, .10), "gold": (1.0, .72, .14), "rose": (1.0, .26, .46), "mint": (.22, 1.0, .72)}
# Half sizes on top of the dashboard. `scope` and `radar` are round there.
SIZE = {"speed": (.0225, .0165), "big": (.0240, .0145), "arc": (.0240, .0135), "radar": (.0150, .0150), "scope": (.0135, .0135), "car": (.0125, .0125),
        "radio": (.0205, .0125), "compass": (.0240, .0090), "fare": (.0200, .0122), "bars": (.0115, .0170), "map": (.0215, .0165), "aim": (.0195, .0195)}
ROUND = ("radar", "scope")
# case: the shell, the bezel round the glass, whether it stands on a plinth with knobs
CASES = {"bakelite": ("_dash", "_metal", True), "steel": ("_panel", "_rubber", True), "cream": ("_seat2", "_metal", True), "brass": ("_mark", "_metal_brass", True),
         "slim": ("_mark", "_rubber", False), "chrome": ("_metal", "_mark", False)}
BRASS = (.62, .42, .15)
SETS = {
    0: "bakelite | C.speed.amber B.radio.amber",
    1: "brass | C.scope.amber C.speed.amber",
    2: "cream | C.arc.mint B.radio.mint",
    3: "steel | H.radar.green C.speed.green B.car.green",
    4: "steel | C.speed.ice H.scope.ice B.radar.ice",
    5: "slim | D.arc.ice C.map.ice B.radio.violet",
    7: "bakelite | C.speed.gold B.radio.gold",
    8: "cream | L.scope.amber C.big.amber B.radio.amber",
    10: "bakelite | C.big.gold B.compass.gold",
    11: "steel | C.fare.amber H.speed.amber B.map.amber",
    12: "bakelite | C.speed.green B.radar.green",
    13: "chrome | C.arc.rose B.radio.rose",
    14: "cream | C.speed.rose B.radio.rose",
    16: "cream | C.arc.lime B.scope.lime",
    17: "chrome | C.arc.red H.radar.red B.map.red",
    18: "steel | C.arc.cyan H.radar.cyan B.radio.ice",
    19: "slim | C.arc.cyan C.map.cyan B.radio.violet",
    21: "steel | C.bars.lime B.radio.lime",
    22: "steel | C.radar.green B.speed.green",
    23: "cream | C.scope.rose C.speed.rose",
    24: "cream | C.speed.mint B.radio.mint",
    25: "bakelite | C.bars.amber B.scope.amber",
    26: "steel | C.big.lime B.radio.lime",
    27: "cream | C.radio.rose B.speed.cyan",
    28: "brass | C.big.gold H.car.gold B.radio.rose",
    29: "chrome | C.bars.cyan C.scope.cyan",
    30: "steel | C.compass.lime B.speed.lime",
    31: "cream | C.speed.mint B.scope.mint",
    32: "chrome | C.compass.gold C.scope.gold B.radio.gold",
    33: "chrome | C.arc.ice C.map.ice B.radio.gold",
    34: "steel | C.scope.mint C.speed.mint B.map.mint",
    35: "bakelite | C.bars.ice B.radio.ice",
    36: "slim | P.arc.gold*.72",
    37: "slim | D.arc.red C.map.red B.car.red",
    38: "bakelite | P.speed.green D.arc.green",
    39: "cream | D.big.amber P.radio.amber",
    40: "chrome | L.scope.lime C.big.lime",
    41: "steel | C.speed.lime B.scope.lime",
    42: "brass | C.bars.lime B.radio.lime",
    44: "slim | C.arc.violet C.scope.violet B.car.violet",
    45: "slim | C.car.lime C.arc.lime",
    46: "slim | D.big.cyan C.scope.violet B.radio.violet",
    47: "chrome | C.big.red B.map.red",
    48: "slim | C.big.ice C.map.ice B.car.ice",
    49: "slim | C.scope.violet C.arc.rose B.radio.cyan",
    50: "bakelite | C.bars.amber C.scope.amber B.radio.amber",
    51: "steel | H.map.gold C.fare.gold B.speed.gold",
    52: "slim | H.radar.cyan C.map.cyan B.big.cyan",
    53: "chrome | C.arc.gold B.radio.gold",
    56: "bakelite | H.fare.amber C.speed.amber B.map.amber",
    57: "slim | L.scope.green D.arc.green C.map.green",
    58: "steel | L.scope.amber C.speed.amber B.radar.amber",
    62: "chrome | D.arc.amber C.map.amber B.radio.amber",
    63: "chrome | C.big.gold H.radio.gold B.map.gold",
    64: "slim | L.scope.violet C.arc.violet H.map.violet B.radio.violet",
    67: "steel | C.scope.ice C.speed.ice H.radio.ice B.map.ice",
    68: "bakelite | C.bars.green B.radio.green",
    69: "steel | C.speed.amber H.compass.amber",
    70: "cream | L.scope.red C.speed.red",
    71: "steel | C.arc.red B.scope.red",
    82: "brass | C.scope.green C.compass.green B.radio.green",
    83: "slim | C.map.ice C.car.red B.arc.cyan",
    84: "slim | L.radar.red C.big.red B.car.red",
    85: "cream | C.compass.cyan B.scope.cyan",
    86: "brass | C.scope.violet H.compass.rose B.radio.gold",
}

# A set stands beside the steering wheel; in these cars his hand would hide it there, and it stands in the middle of the dashboard.
MIDDLE = (3, 11, 17, 86)


def read(n):
    """-> (case, [(place, picture, tone, size)]), or None for a car without."""
    if n not in SETS:
        return None
    kind, tubes = SETS[n].split("|")
    out = []
    for t in tubes.split():
        place, picture, tone = t.split("*")[0].split(".", 2)
        out.append((place, picture, tone, float(t.split("*")[1]) if "*" in t else 1.0))
    return kind.strip(), out


def tints(n, cabin):
    """The colours of the set's materials; `cabin` are the cabin's own."""
    out = {name + END: c for name, c in cabin.items()}
    out[C + "_metal_brass" + END] = BRASS
    for _, picture, tone, _ in (read(n) or (None, ()))[1]:
        out["%s_%s_%s%s" % (CRT, picture, tone, END)] = TONES[tone]
    return out


def glass(m, picture, tone, c, face, w, h, end=END):
    """The glass, half sizes w and h, bulging towards the viewer; a round one where they are the same and the picture is.
    Its uv runs over the picture as the driver sees it (the cabin is mirrored after it is built, so u grows with +x here), v
    downwards. Returns its axes: right, up, out."""
    face = unit(np.asarray(face, float))
    right = unit(np.cross(Y, face))
    F = np.stack([right, np.cross(face, right), face], 1)
    a, b = np.meshgrid(np.linspace(-1, 1, 9), np.linspace(-1, 1, 7), indexing="ij")
    if picture in ROUND and w == h:
        a, b = a * np.sqrt(1 - b * b / 2), b * np.sqrt(1 - a * a / 2)
    bulge = .10 * min(w, h) + .0004
    p = np.stack([a * w, b * h, bulge * (1 - .5 * a * a - .5 * b * b)], -1) @ F.T + c
    nrm = unit(np.stack([a * bulge / w, b * bulge / h, np.ones_like(a)], -1)) @ F.T
    m.grid("%s_%s_%s%s" % (CRT, picture, tone, end), p, nrm, np.stack([(a + 1) / 2, (1 - b) / 2], -1))
    return F


def shell(m, mat, c, F, w, h, corner, rings, back=True):
    """A shell round a tube: [(how much wider than the glass, along the face)] from the back to the glass."""
    sec = lambda q: rrect(w + q, h + q, max(corner + q, .0008), 4)
    g = np.stack([np.concatenate([sec(q), np.full((20, 1), z)], 1) @ F.T + c for q, z in rings], 0)
    m.grid(mat, g, close_v=True)
    if back:
        m.poly(mat, g[0], -F[:, 2])


def knob(m, at, face, F, r, end=END):
    lathe(m, C + "_mark" + end, at, face, [(r, 0), (r * .92, .0040), (.0002, .0044)], 10, crease=(1,))
    m.poly(C + "_metal" + end, [at + face * .0046 + F @ np.array([sx * .0004, sy, 0]) for sx, sy in ((-1, .0006), (1, .0006), (1, r * .85), (-1, r * .85))], face)


def in_sight(car, c, w, h, eye, turned, reach):
    """Moves a set towards the driver, by `reach` at the most, and makes it smaller where that is not enough, until nothing of the
    windscreen's frame, its post or the panel under it stands between his eyes and the glass. -> (c, w, h)"""
    best = None
    ring = np.array([(a, b) for a in (-1, -.5, 0, .5, 1) for b in (-1, 1)] + [(-1, 0), (1, 0)])
    eyes = eye, eye + [0, .010, .004], eye + [0, -.010, 0]
    for k in (1, .92, .84, .76, .68, .60):
        for dz in np.arange(0, reach + .001, .003):
            at = c + [0, -h * (1 - k), dz]
            face = turned(at)
            right = unit(np.cross(Y, face))
            rim = at + ring[:, :1] * right * (w * k + .006) + ring[:, 1:] * np.cross(face, right) * (h * k + .006) + face * .003
            hidden = 0
            for e in eyes:
                far = np.linalg.norm(rim - e, axis=1)
                hidden += int((first_hits(e, (rim - e) / far[:, None], car.sight)[0] < far).sum())
            if best is None or hidden < best[0]:
                best = hidden, at, w * k, h * k, k, dz
            if not hidden:
                break
        if not best[0]:
            break
    if best[0] or best[4] < 1:
        print("car %d: a tube at %.2f of its size, %.3f nearer, %d of %d sight lines stopped" % (car.spec["car"], best[4], best[5], best[0], 3 * len(ring)))
    return best[1:4]


def monitor(car, kind, picture, tone, c, w, h, eye, floor=None, roof=None, reach=.036):
    """A tube in a case of its own, its glass at c, turned to the driver. `floor`: the height it stands on, `roof`: it hangs from."""
    m = car.m
    body, bezel, plinth = CASES[kind]
    body, bezel = C + body + END, C + bezel + END
    plinth = plinth and roof is None and floor is not None and c[1] - h - floor > .006
    over = lambda p: float(car.hull.C(p[2]))
    lean = .55 if roof is None else .85

    def turned(at):
        to = unit(eye - at)
        return unit(np.array([to[0] * .80, to[1] * lean, to[2]]))
    if roof is None:
        c, w, h = in_sight(car, c, w, h, eye, turned, reach)
        plinth = plinth and c[1] - h - floor > .006
    corner = min(w, h) if picture in ROUND and w == h else .005
    face = turned(c)
    F = glass(m, picture, tone, c, face, w, h)
    # The case goes back as far as the windscreen over it lets it, narrowing as the neck of a tube does.
    deep = .040 if roof is None else .026
    top = lambda d: c - face * d + [0, h * .7, 0]
    while deep > .010 and top(deep)[1] > over(top(deep)) - .010:
        deep -= .002
    lip = .0052 if CASES[kind][2] else .0036
    shell(m, body, c, F, w, h, corner, [(-.35 * h, -deep), (-.05 * h, -deep * .72), (lip, -deep * .30), (lip, .0030), (lip * .75, .0046), (.0012, .0044)])
    shell(m, bezel, c, F, w, h, corner, [(.0014, .0046), (.0007, .0052), (.0000, .0040), (-.0012, -.0004)], back=False)
    if roof is not None:
        for s in (-1, 1):
            a = c + F[:, 0] * s * w * .55 + F[:, 1] * h - face * .008
            sweep(m, C + "_metal" + END, [a, [a[0], roof(a) + .004, a[2] - .002]], X, circle(.0016, 6))
        return
    if not plinth:
        foot = np.array([c[0], floor, c[2]]) - face * (deep * .30)
        rounded_box(m, body, foot + [0, .0010, 0], (w * 1.4, .007 + max(c[1] - h - floor - .0045, 0) * 2, deep * .50), .002, F)
        return
    # The set stands on a plinth with its knobs and switches, as a piece of bench equipment bolted to the dashboard would.
    wide = max(w, .0125)
    base = c - F[:, 1] * (h + .0082) - face * .0060
    rounded_box(m, C + "_panel" + END if kind != "steel" else C + "_dash" + END, base, (2 * wide + .010, .0100, .0200), .0020, F)
    front = base + face * .0100
    for s in (-1, 1):
        knob(m, front + F[:, 0] * s * .80 * wide, face, F, .0034)
    count = 4 if wide > .018 else 2
    for k in range(count):
        at = front + F[:, 0] * (k - (count - 1) / 2) * .0068
        lathe(m, C + "_metal" + END, at, face, [(.0016, 0), (.0014, .0008), (.0002, .0010)], 7)
        sweep(m, C + "_metal" + END, [at, at + face * .0040 + F[:, 1] * (.0018 if k % 3 else -.0018)], X, circle(.0006, 5))


def built_in(car, kind, picture, tone, c, B, w, h):
    """A tube let into the board: a plate over the lid of the glove box with the glass in it and its buttons beside it."""
    m, N = car.m, B[:, 2]
    rounded_box(m, C + "_mark" + END, c, (2 * w + .020, 2 * h + .0090, .0074), .0022, B)
    F = glass(m, picture, tone, c + N * .0048, N, w, h)
    bezel = C + ("_metal_brass" if kind == "brass" else "_metal" if kind != "slim" else "_rubber") + END
    shell(m, bezel, c + N * .0048, F, w, h, .003, [(.0018, -.0040), (.0018, .0010), (.0009, .0020), (-.0009, -.0002)], back=False)
    for q in (-1, 0, 1):
        lathe(m, C + "_metal" + END, c + B[:, 1] * q * .0095 + X * (w + .0058) + N * .0036, N, [(.0024, 0), (.0022, .0036), (.0002, .0040)], 9, crease=(1,))


def furnish(car, room, dx, zd, y, half, board, B):
    """All of a car's tubes. The dashboard's lip is at zd, its top at y, `half` wide; board(x) is a point in the board's middle."""
    n = car.spec["car"]
    line = read(n)
    if not line:
        return
    kind, tubes = line
    eye = np.array([dx, y + .085, zd + .115])
    # What can stand between his eyes and a tube: the metal and the lining, not the glass or the steering wheel.
    near = [q[0].reshape(-1, 3, 3) for name, chunks in car.m.parts.items() if not any(w in name for w in ("glass", "wheel", END)) for q in chunks]
    near = np.concatenate(near)
    car.sight = near[(near[..., 2].max(1) > zd - .14) & (near[..., 2].min(1) < eye[2]) & (near[..., 1].max(1) > y - .02)]
    slim = not CASES[kind][2]
    x = None        # where the next C begins
    for place, picture, tone, size in tubes:
        w, h = (q * size for q in SIZE[picture])
        gap = .0060 if CASES[kind][2] else .0044
        gap += .0080 if picture == "map" else 0     # the set before it hid a strip of the streets
        if place == "B":
            k = min(.0140 / h, .0225 / w, 1.15)
            w, h = w * k, h * k
            if picture in ROUND:
                w = .0190
            cx = min(-dx - .004, half - w - .0135)
            built_in(car, kind, picture, tone, board(cx), B, w, h)
            continue
        if place == "H":
            zv = car.st["zh"] + .026
            cx = min(.034 + w, room.half(zv) - w - .020)
            top = lambda p: float(np.interp(abs(p[0]), [0, float(car.hull.R(p[2]))], [float(car.hull.C(p[2])), float(car.hull.E(p[2]))])) - .0105
            monitor(car, kind, picture, tone, np.array([cx, top([cx, 0, zv]) - h - .010, zv]), w, h, eye, roof=top)
            continue
        lift = .0045 if slim else .0125
        z = zd - .006
        if place == "D":        # seen through the wheel, under its rim
            w, h, cx, lift, z = w * .80, h * .72, dx, .0040, zd - .010
        elif place == "L":
            w, h = w * .90, h * .90
            cx = max(-half + w + .010, dx - .056)
        elif place == "P":
            cx = min(-dx + .010, half - w - .012)
        else:
            left = -.005 if slim else -.0085
            left = x if x is not None else left if n in MIDDLE else min(left, dx + .058)
            cx = left + w + (gap if x is not None else 0)
            if cx + w + .007 > half:
                k = (half - .007 - left - (gap if x is not None else 0)) / (2 * w)
                if k < .55:
                    print("car %d: no room for %s.%s" % (n, place, picture))
                    continue
                w, h = w * k, h * k
                cx = left + w + (gap if x is not None else 0)
            x = cx + w + gap
        monitor(car, kind if place != "D" else "slim", picture, tone, np.array([cx, y + h + lift, z]), w, h, eye, floor=y, reach=.036 if place != "D" else .009)
