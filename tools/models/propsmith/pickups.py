"""The powerup medals, the car weapons, the GTA2 token and the skull, read off the first frame of each code_obj1 sprite.

Everything is drawn in sprite pixels (30 = one medal), as the viewer sees it: `E` turns (column, row) into x, y round
the medal's centre. What stands on the front stands on the back too, turned half round, so it reads from both sides.
"""
import math

import numpy as np

import kit
import weapons
from kit import colour, core

CELL = .47 / 30                                    # a medal is 30 px of art and 0.47 cells across


def E(*pts):
    return np.array([(x - 15, 15 - y) for x, y in pts], float)


def tones(n, face, emblem, rim, name="metal"):
    return (colour("pwr_%s_%d" % (name, n), *face), colour("pwr_light_%s_%d" % (name, n), *emblem),
            colour("pwr_dark_%s_%d" % (name, n), *rim))


def both(mesh, half):
    """The half drawn for the front, and the same turned round for the back."""
    kit.join(mesh, half)
    return kit.join(mesh, kit.moved(half, kit.rotation((0, 1, 0), 180)))


def disc(face, rim):
    m = core.Mesh()
    kit.turned(m, rim, (0, 0, 0), (0, 0, 1), [(12.3, -1.5), (12.7, -2.5), (13.4, -2.9), (14.3, -2.6), (15, -1.5), (15, 1.5), (14.3, 2.6),
                                              (13.4, 2.9), (12.7, 2.5), (12.3, 1.5)], 40, 50)
    for s in (-1, 1):
        kit.turned(m, face, (0, 0, 0), (0, 0, s), [(12.4, 1.5), (11.2, 1.75), (0, 1.75)][::1], 40, 50)
    return m


def relief(m, mat, edge, pts, top=3.2, bevel=.55, border=.8, base=1.6):
    """A raised shape on a dark one a little larger: the black outline the art draws round everything."""
    if edge:
        kit.plate(m, edge, kit.grow(pts, border), base, base + .55, .2, caps=(False, True), bevels=(False, True))
    kit.plate(m, mat, pts, base, top, bevel, caps=(False, True), bevels=(False, True))


def stroke(path, w):
    """The outline of a brush stroke along a path."""
    p = np.asarray(path, float)
    t = core.unit(np.gradient(p, axis=0))
    n = np.stack([-t[:, 1], t[:, 0]], 1) * w / 2
    return np.concatenate([p + n, (p - n)[::-1]])


def medal(n, face, emblem, rim, draw):
    f, e, r = tones(n, face, emblem, rim)
    half = core.Mesh()
    draw(half, e, r)
    return finish(both(disc(f, r), half))


def finish(m):
    """Upright on y = 0, in cells."""
    lo, _ = m.bounds()
    return kit.moved(m, scale=CELL, shift=(0, -lo[1] * CELL, 0))


def cross(m, e, r):
    w, l = 3.3, 9.6
    q = np.array([(w, w), (w, l), (-w, l), (-w, w), (-l, w), (-l, -w), (-w, -w), (-w, -l), (w, -l), (w, -w), (l, -w), (l, w)], float)
    a = math.radians(45)
    q = q @ np.array([[math.cos(a), math.sin(a)], [-math.sin(a), math.cos(a)]])
    relief(m, e, r, kit.soft(q, [.4, 1.2, 1.2] * 4))


def man(m, e, r):
    relief(m, e, r, kit.ring(-.3, 9.6, 2.3, 16))
    relief(m, e, r, kit.soft(E((13, 8), (16.4, 8), (18, 9), (24, 11.4), (23.6, 13.8), (18.2, 12.6), (18, 16.4), (21.8, 23.6), (19.6, 25),
                               (14.7, 18.4), (9.8, 25), (7.6, 23.6), (11.4, 16.4), (11.2, 12.6), (5.8, 13.8), (5.4, 11.4), (11.4, 9)), .8))


def heart(m, e, r):
    t = np.linspace(0, 2 * np.pi, 40, endpoint=False)
    q = np.stack([16 * np.sin(t) ** 3, 13 * np.cos(t) - 5 * np.cos(2 * t) - 2 * np.cos(3 * t) - np.cos(4 * t)], 1) * .53
    relief(m, e, r, q + [0, .8], top=3.9, bevel=1.5)


def badge(m, e, r):
    shape = E((9.6, 5.4), (12.4, 7), (15, 5.6), (17.6, 7), (20.4, 5.4), (23, 8.2), (21.8, 11), (23, 15.4), (20.6, 19.8), (17.2, 21.6), (15, 25.4),
              (12.8, 21.6), (9.4, 19.8), (7, 15.4), (8.2, 11), (7, 8.2))
    relief(m, e, r, kit.soft(shape, .7), top=2.9)
    star = [((3.9 if k % 2 == 0 else 1.7) * math.sin(k * math.pi / 5), .9 + (3.9 if k % 2 == 0 else 1.7) * math.cos(k * math.pi / 5)) for k in range(10)]
    relief(m, r, None, np.array(star), top=3.5, bevel=.35, base=2.8)


def key(m, e, r):
    q = lambda *p: E(*p) @ np.array([[.94, -.34], [.34, .94]])
    c = q((8.8, 14.6))[0]
    for mat, a, b, z in ((r, 1.4, 5.7, 2.2), (e, 2.1, 5.0, 3.2)):
        kit.turned(m, mat, (c[0], c[1], 0), (0, 0, 1), [(b, 1.6), (b, z - .4), (b - .5, z), (a + .5, z), (a, z - .4), (a, 1.6)], 20, 50)
    relief(m, e, r, kit.soft(q((13, 13.2), (25.6, 13.2), (25.6, 20.4), (22.8, 20.4), (22.8, 18), (20.8, 18), (20.8, 21.4), (18, 21.4), (18, 16),
                               (13, 16)), .35), top=3.1, bevel=.45)


def dollar(m, e, r):
    s = kit.curve(E((20.4, 10.4), (17.8, 7.9), (13.4, 7.6), (10.2, 9.8), (11, 13), (15, 14.9), (19.2, 16.9), (19.9, 20.2), (16.8, 22.4),
                    (12.2, 22.2), (9.6, 19.8)), 40)
    relief(m, e, r, E((14, 4), (16, 4), (16, 26), (14, 26)), top=2.7, bevel=.35)
    relief(m, e, r, stroke(s, 3.1), top=3.4, bevel=.6)


def bolt(m, e, r):
    glow = colour("pwr_glow_cyan", 60, 246, 250)
    relief(m, glow, r, E((13, 4.6), (20.4, 4.6), (17.6, 10.2), (22.8, 10.2), (10.4, 25.6), (13.4, 16.8), (7.8, 16.8)), top=3.5, bevel=.7)


def horns(m, e, r):
    """The sign of the horns: first and little finger up, the two between folded under the thumb."""
    relief(m, e, r, kit.soft(E((9, 6), (12.4, 6), (12.6, 12.6), (17.4, 12.6), (17.6, 5), (21, 5), (21.4, 14), (22.4, 18), (20.6, 21), (20.6, 25),
                               (9.6, 25), (9, 19)), (1.4, 1.4, .3, .3, 1.4, 1.4, 1, 1, .6, .6, .6, 1)), top=3.0, bevel=.6)
    for x in (13.8, 16.3):
        relief(m, e, r, kit.soft(E((x - 1.1, 11.4), (x + 1.1, 11.4), (x + 1.1, 16.8), (x - 1.1, 16.8)), .9), top=3.7, border=.35, base=2.7)
    relief(m, e, r, kit.bar(*E((22, 15.6))[0], *E((13.2, 18.6))[0], 2.8, 1.2), top=4.3, border=.4, base=2.7)


def incognito(m, e, r):
    dark = colour("pwr_dark_glass_shades", 24, 24, 18)
    relief(m, e, r, kit.ring(0, .2, 7.3, 28, 9.8), top=3.6, bevel=1.5)
    relief(m, r, None, kit.soft(E((8.2, 8.4), (9.8, 5.6), (12.6, 4.2), (17.4, 4.2), (20.2, 5.6), (21.8, 8.4), (15, 7.4)), .7), top=3.9, bevel=.5, base=2.4)
    relief(m, dark, None, E((6.6, 9.2), (23.4, 9.2), (23.4, 10.6), (6.6, 10.6)), top=4.2, bevel=.3)
    for s in (-1, 1):
        lens = np.array([(s * .7, 5.8), (s * 7, 5.8), (s * 6.6, 3.2), (s * 4.4, 1.6), (s * 1.8, 2.2)])
        relief(m, dark, None, kit.soft(lens, .8), top=4.7, bevel=.5)
    relief(m, r, None, kit.bar(-2.4, -5.2, 2.4, -5.2, .9, .3), top=4.0, bevel=.2, base=3)


def skull(m, e, r):
    relief(m, e, r, kit.soft(E((10.4, 5.4), (19.6, 5.4), (22.6, 8.6), (22.8, 14), (21, 17.2), (19.4, 18), (19, 23.6), (11, 23.6), (10.6, 18),
                               (9, 17.2), (7.2, 14), (7.4, 8.6)), (3, 3, 2, 2, 1.2, .8, .8, .8, .8, 1.2, 2, 2)), top=3.7, bevel=1.1)
    for x in (12.2, 17.8):
        relief(m, r, None, kit.ring(x - 15, .4, 1.75, 14, 1.9), top=3.95, bevel=.2, base=3)
    relief(m, r, None, kit.soft(E((15, 15.8), (16.2, 18.4), (13.8, 18.4)), .3), top=3.95, bevel=.2, base=3)
    for x in (12.6, 14.2, 15.8, 17.4):
        relief(m, r, None, E((x - .3, 20.2), (x + .3, 20.2), (x + .3, 23.2), (x - .3, 23.2)), top=3.9, bevel=.1, base=3)


def pill():
    f, _, r = tones(6, (78, 22, 200), (0, 0, 0), (38, 10, 88))
    m = disc(f, r)
    glow, low, ringm = colour("pwr_glow_pill", 240, 40, 160), colour("pwr_metal_pill", 122, 62, 246), colour("pwr_light_pill", 214, 190, 255)
    cap = [(math.cos(a) * 4.7, 5.4 + math.sin(a) * 4.7) for a in np.linspace(0, math.pi / 2, 7)]
    for s, mat in ((1, glow), (-1, low)):
        kit.turned(m, mat, (0, 0, 0), (0, s, 0), [(4.7, .5)] + cap[:-1] + [(0, 10.1)], 22, 60, up=(0, 0, 1))
    kit.turned(m, ringm, (0, 0, 0), (0, 1, 0), [(4.6, -.7), (5.0, -.5), (5.0, .5), (4.6, .7)], 22, up=(0, 0, 1))
    kit.turned(m, r, (0, 0, 0), (0, 1, 0), [(0, -11), (5.6, -9.6), (5.6, 9.6), (0, 11)], 4, up=(1, 0, 0), sx=.42, sy=1.0)
    return finish(m)


def bullets(n, base, dark, bright, tapered):
    """Two crossed bars with a bullet across them, as thick as the bars are wide: no disc behind these two."""
    b, l, d = tones(n, base, bright, dark)
    m = core.Mesh()
    for a, z in ((45, 2.6), (-45, 2.35)):
        u = np.array([math.cos(math.radians(a)), math.sin(math.radians(a))])
        bar = kit.bar(*(-u * 17.2), *(u * 17.2), 10.4, 3.8)
        kit.plate(m, d, bar, -z + .9, z - .9, .3)
        kit.plate(m, b, kit.grow(bar, -.9), -z, z, .7)
    for s in (-1, 1):                                                       # the primers in the ends of the bar across
        for z in (-1, 1):
            c = (s * 8.2, s * 8.2, z * 2.2)
            kit.turned(m, d, c, (0, 0, z), [(2.6, 0), (2.6, .6), (1.7, .75), (1.7, .4), (0, .4)], 16)
            kit.turned(m, l, c, (0, 0, z), [(1.0, .3), (.8, .8), (0, .9)], 10)
    ax = np.array([-1, 1, 0]) / math.sqrt(2)                                # nose to the upper left
    r = 3.9
    if tapered:                                                             # a big ball on a slim shaft
        prof = [(0, -14.6), (2.6, -14.6), (3, -14), (3, -1), (3.4, 0)] + [(4.9 * math.cos(a), 6 + 4.9 * math.sin(a)) for a in np.linspace(-.55, 1.5, 9)] + [(0, 10.9)]
    else:                                                                   # a cartridge
        prof = [(0, -13), (r, -13), (r + .3, -12.6), (r + .3, -11.6), (r - .5, -11.3), (r - .5, -10.6), (r, -10.2), (r, 3), (r - .6, 4.4), (r - .7, 6),
                (2.4, 10), (1.2, 12.2), (0, 13)]
    kit.turned(m, l, (0, 0, 0), ax, prof, 20, up=(0, 0, 1))
    kit.turned(m, d, (0, 0, 0), ax, [(r - .2, 2.4), (r + .25, 2.6), (r + .25, 3.4), (r - .2, 3.6)] if not tapered else [(2.9, -9), (3.35, -8.8), (3.35, -7.6), (2.9, -7.4)],
               20, up=(0, 0, 1))
    return finish(m)


def dynamite():
    """The car bomb: three sticks strapped together, the clock on the front, wires over the top (user_100)."""
    red, cap, dial = colour("pck_red", 196, 14, 10), colour("pck_dark_red", 92, 6, 6), colour("pck_light_dial", 176, 206, 190)
    strap, wire, steel = weapons.DARK, colour("pck_wire", 52, 92, 74), colour("pck_steel", 118, 150, 134)
    m = core.Mesh()
    for x, z, h in ((-3.4, -1.6, 24), (3.4, -1.6, 25), (0, 3.6, 27)):
        kit.turned(m, red, (x, h / 2 - 13, z), (0, 1, 0), [(0, -h / 2), (2.9, -h / 2), (3.3, .4 - h / 2), (3.3, h / 2 - .4), (2.9, h / 2), (0, h / 2)], 18)
        kit.turned(m, cap, (x, h - 13, z), (0, 1, 0), [(2.4, -.1), (2.2, .4), (1.2, .4), (1.2, 1.8), (.8, 2), (0, 2)], 14)
    hull = []
    for x, z, a0 in ((0, 3.6, 30), (-3.4, -1.6, 150), (3.4, -1.6, 270)):
        hull += [(x + 3.45 * math.cos(math.radians(a)), z + 3.45 * math.sin(math.radians(a))) for a in np.linspace(a0, a0 + 120, 7)]
    for y in (-8.4, 5.4):
        kit.plate(m, strap, np.array(hull), y, y + 2.4, .3, kit.PLAN)
    c = np.array([1.4, -.6, 7.4])
    kit.turned(m, steel, c, (0, 0, 1), [(0, -1.4), (5.2, -1.4), (5.6, -.9), (5.6, .7), (5.2, 1.2), (4.6, 1.2), (4.6, .7)], 26)
    kit.turned(m, dial, c, (0, 0, 1), [(4.7, .75), (0, .75)], 26)
    for k in range(12):
        a = k * math.pi / 6
        u = np.array([math.sin(a), math.cos(a)])
        kit.plate(m, strap, kit.bar(*(c[:2] + u * 3.2), *(c[:2] + u * 4.2), .7), c[2] + .7, c[2] + .95, 0)
    for a, l, w, mat in ((-35, 3.4, .7, strap), (62, 2.4, .9, strap), (0, 3.6, .45, red)):
        u = np.array([math.sin(math.radians(a)), math.cos(math.radians(a))])
        kit.plate(m, mat, kit.bar(*c[:2], *(c[:2] + u * l), w), c[2] + .8, c[2] + 1.15, 0)
    kit.pipe(m, wire, kit.curve([(0, 15.4, 3.6), (.6, 19, 3.4), (4, 19.6, 2.4), (6.4, 15.6, 3.6), (6.8, 8, 5.4), (4.4, 4.6, 7.4)], 24), .5, 7)
    kit.pipe(m, red, kit.curve([(-3.4, 12.6, -1.6), (-4.2, 17, -.6), (-1, 18.4, 1), (0, 15.4, 3.6)], 14), .5, 7)
    kit.pipe(m, wire, kit.curve([(3.4, 13.6, -1.6), (4.6, 17.6, -2.4), (.6, 18.2, -2.6), (-3.4, 12.8, -1.6)], 16), .5, 7)
    return kit.stand(kit.moved(m, kit.rotation((0, 0, 1), -14)), height=.38)


def jerrycan():
    """The oil slick: a jerrycan with its pressed cross, three-bar handle and cap (user_101)."""
    dark, mid, light, top = weapons.GREEN
    m = core.Mesh()
    kit.plate(m, mid, kit.soft([(-9, -11), (9, -11), (9, 7.4), (6.6, 10), (-9, 10)], (1.6, 1.6, 1.4, 1.4, 1.8)), -3.6, 3.6, 1.1)
    kit.plate(m, dark, kit.soft([(-9.3, -11.4), (9.3, -11.4), (9.3, 7.6), (6.8, 10.4), (-9.3, 10.4)], (1.6, 1.6, 1.4, 1.4, 1.8)), -.45, .45, .2)
    half = core.Mesh()
    kit.plate(half, light, kit.soft([(-6.4, 4.8), (5.6, 4.8), (4.4, 8), (-6.4, 8)], .7), 3.3, 4.1, .3)
    for a, b in (((-6.4, 3), (6.2, -8.8)), ((6.2, 3), (-6.4, -8.8))):
        kit.plate(half, light, kit.bar(*a, *b, 1.5, .6), 3.3, 4.2, .3)
    kit.turned(half, light, (-.1, -2.9, 3.3), (0, 0, 1), [(2.4, 0), (2.4, .7), (2, 1.1), (0, 1.1)], 16)
    kit.plate(half, dark, stroke(np.array([(-7.4, 4), (-7.4, -9.6), (7.2, -9.6), (7.2, 4)]), .55), 3.4, 3.8, .1)
    both(m, half)
    for z in (-2, 0, 2):
        kit.pipe(m, dark, [(-7.2, 9.4, z), (-7, 12.2, z), (-6.2, 12.9, z), (1, 12.9, z), (1.8, 12.2, z), (2, 9.4, z)], .75, 8, up=(0, 0, 1))
    ax = core.unit((.45, 1, 0))
    kit.turned(m, light, np.array([7, 8.2, 0]), ax, [(1.9, -1), (1.9, 2), (2.6, 2.2), (2.6, 3.8), (2.2, 4.2), (0, 4.2)], 16)
    kit.pipe(m, top, [(4.6, 9.9, 0), (5.2, 12.4, 0), (8, 13.2, 0)], .5, 6, up=(0, 0, 1))
    return kit.stand(kit.moved(m, kit.rotation((0, 0, 1), -8)), height=.36)


def mine_drawing(dark, mid, light, both_sides):
    """Seen from the front: an octagon with a pad on each corner and a red eye (user_102)."""
    eye = colour("pwr_glow_red", 255, 48, 16)
    m = core.Mesh()
    a = np.arange(8) * math.pi / 4 + math.pi / 8
    octagon = np.stack([np.cos(a), np.sin(a)], 1)
    kit.plate(m, mid, octagon * 9.2, -2.2, 2.2, .7)
    for k in range(4):
        b = math.radians(45 + 90 * k)
        p = np.concatenate([kit.ring(0, 0, 10.8, 7, None, 45 + 90 * k - 28, 45 + 90 * k + 28), kit.ring(0, 0, 7.4, 5, None, 45 + 90 * k + 26, 45 + 90 * k - 26)])
        kit.plate(m, light, kit.soft(p, .5, 1), -2.7, 2.7, .7)
        kit.turned(m, dark, (9.2 * math.cos(b), 9.2 * math.sin(b), -3), (0, 0, 1), [(0, 0), (.9, 0), (1, .3), (1, 5.7), (.9, 6), (0, 6)], 8)
    half = core.Mesh()
    kit.plate(half, dark, octagon * 7.4, 2, 2.9, .3)
    kit.turned(half, mid, (0, 0, 0), (0, 0, 1), [(5.4, 2.8), (5.2, 3.8), (4.4, 4.3), (3, 4.3), (2.8, 3.7), (0, 3.7)], 24)
    kit.turned(half, eye, (0, 0, 0), (0, 0, 1), [(2.0, 3.6), (1.8, 4.5), (1, 4.9), (0, 5)], 16, 60)
    for k in range(4):
        u = np.array([math.cos(k * math.pi / 2), math.sin(k * math.pi / 2)])
        kit.plate(half, light, kit.bar(*(u * 5.2), *(u * 7.4), 1.5, .3), 2.8, 3.4, .2)
    return both(m, half) if both_sides else kit.join(m, half)


def mine():
    dark, mid, light, _ = weapons.GREEN
    return kit.stand(mine_drawing(dark, mid, light, True), height=.33)


def mine_laid():
    """The same mine lying in the road, in the grey of map_obj 57, face up."""
    m = mine_drawing(weapons.DARK, colour("pck_steel_mine", 74, 112, 110), colour("pck_steel_mine_pad", 116, 156, 150), False)
    return kit.stand(kit.moved(m, kit.rotation((1, 0, 0), -90)), longest=.19)


STROKES = {"G": [[(4.6, 6.4), (.4, 6.4), (.4, .4), (4.6, .4), (4.6, 3.1), (2.7, 3.1)]], "T": [[(0, 6.4), (5, 6.4)], [(2.5, 6), (2.5, 0)]],
           "A": [[(.6, 0), (.6, 6.4), (4.4, 6.4), (4.4, 0)], [(1, 3), (4, 3)]], "2": [[(.4, 6.4), (4.6, 6.4), (4.6, 3.4), (.4, 3.4), (.4, .4), (4.6, .4)]]}


def token():
    """The GTA2 plate: a steel capsule with a dark rim, black letters and a red 2."""
    steel, rim = colour("pwr_metal_plate", 196, 196, 200), colour("pwr_dark_plate", 34, 32, 34)
    ink, red = colour("pwr_dark_ink", 26, 24, 26), colour("pwr_red_ink", 176, 12, 26)
    m = core.Mesh()
    cap = lambda r, l: np.concatenate([kit.ring(l, 0, r, 13, None, -90, 90), kit.ring(-l, 0, r, 13, None, 90, 270)])
    kit.plate(m, rim, cap(8.4, 9.9), -2.6, 2.6, 1.0)
    kit.plate(m, steel, cap(6.9, 9.9), -3.1, 3.1, .9)
    half = core.Mesh()
    for ch, x0, mat in (("G", -13.6, ink), ("T", -7, ink), ("A", -.5, ink), ("2", 7.4, red)):
        for path in STROKES[ch]:
            p = np.array(path) * [1.18, 1.12] + [x0, -3.8]
            for k in range(len(p) - 1):
                d = core.unit(p[k + 1] - p[k]) * .55
                kit.plate(half, mat, kit.bar(*(p[k] - d), *(p[k + 1] + d), 1.12), 3, 3.75, .2 if k % 2 else .24)
    both(m, half)
    k = .5624 / 37
    return kit.moved(m, scale=k, shift=(0, .1328, 0))


def thrown(kind, size):
    m = kit.stand(weapons.draw(kind), height=size)
    return kit.moved(m, shift=(0, -size / 2, 0))            # it tumbles about its middle


def rocket(length=.30):
    """The launcher's round in the air, nose on -z: a drab body, a red-banded warhead, four fins and a lit nozzle."""
    m = core.Mesh()
    body, head, dark = weapons.TUBE, weapons.OLIVE, weapons.DARK
    red = colour("wpn_rocket_band", 176, 30, 18)
    lathe = lambda mat, pr, sides=20: kit.turned(m, mat, (0, 0, 0), (0, 0, 1), pr, sides)
    lathe(weapons.LIGHT, [(0, 0), (.7, .3), (.9, 1.6)], 14)                                       # the fuse
    lathe(head, [(.9, 1.6), (1.9, 4.2), (2.9, 7.4), (3.5, 10.6), (3.7, 13.4), (3.7, 15), (3.2, 15.8), (2.6, 16.6)])
    lathe(red, [(3.68, 12.2), (3.86, 12.4), (3.86, 14), (3.68, 14.2)])
    lathe(body, [(2.55, 16.2), (2.6, 16.6), (2.6, 42), (2.2, 43.4)])
    for c in (20, 36):
        lathe(dark, [(2.55, c), (2.85, c + .2), (2.85, c + 1.4), (2.55, c + 1.6)])
    lathe(dark, [(2.2, 43), (1.7, 44), (2.3, 47), (2.0, 47), (1.4, 44.6)])                       # the nozzle
    lathe(weapons.FLAME, [(1.5, 45.2), (0, 45.2)], 14)
    lathe(weapons.FLAME, [(1.7, 46.2), (1.9, 47.6), (1.2, 50.4), (0, 54)], 14)
    for k in range(4):
        a = math.radians(45 + 90 * k)
        out = np.array([math.cos(a), math.sin(a), 0])
        f = kit.Frame((0, 0, 1), tuple(out), tuple(np.cross((0, 0, 1), out)))
        kit.plate(m, dark, [(33, 2.3), (38.5, 7.6), (43.6, 7.6), (42.4, 2.0)], -.22, .22, .1, f)
    k = length / 47
    return kit.moved(m, scale=k, shift=(0, 0, -length / 2))      # it flies and pitches about its middle


MODELS = {
    "obj_10": mine_laid,
    "obj_128": rocket,
    "obj_138": lambda: thrown(4, .20),
    "obj_183": lambda: thrown(5, .10),
    "obj_215": dynamite, "obj_216": jerrycan, "obj_217": mine,
    "obj_228": lambda: medal(0, (208, 138, 0), (255, 206, 16), (104, 66, 4), cross),
    "obj_229": lambda: medal(1, (170, 70, 6), (255, 138, 46), (74, 28, 2), man),
    "obj_230": lambda: medal(2, (200, 24, 8), (255, 74, 50), (104, 10, 4), heart),
    "obj_231": lambda: medal(3, (8, 88, 184), (34, 200, 238), (6, 28, 86), badge),
    "obj_232": lambda: medal(4, (196, 88, 4), (255, 164, 56), (94, 40, 2), key),
    "obj_233": lambda: medal(5, (66, 140, 6), (150, 228, 48), (26, 66, 4), dollar),
    "obj_234": pill,
    "obj_235": lambda: bullets(7, (96, 196, 8), (32, 82, 4), (150, 240, 60), True),
    "obj_236": lambda: bullets(8, (196, 10, 6), (88, 4, 4), (255, 70, 40), False),
    "obj_237": lambda: medal(9, (0, 150, 138), (0, 255, 255), (0, 72, 66), bolt),
    "obj_238": lambda: medal(10, (188, 150, 116), (176, 74, 12), (66, 24, 8), horns),
    "obj_239": lambda: medal(11, (178, 178, 44), (255, 234, 138), (74, 70, 16), incognito),
    "obj_240": lambda: medal(12, (138, 138, 198), (30, 38, 176), (16, 18, 66), horns),
    "obj_266": token,
    "obj_286": lambda: medal(58, (138, 204, 50), (246, 255, 168), (44, 78, 14), skull),
}
