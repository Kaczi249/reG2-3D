"""The eleven weapons and their street pickups, read off the HUD icons (user_085..095), one unit = one icon pixel.

Gun space: +x the gun's right, y = -(icon row), z = icon column, so the muzzle is on -z and the top is up. `Gun` keeps
that arithmetic. All the guns in the art share one rear half (receiver, trigger, grip) and so do they here: `rear`.
"""
import math

import numpy as np

import kit
from kit import colour, core

# Gunmetal, bare steel, rubber, walnut and sand paint: the weapon in the hand is not green (the street pickups and
# the HUD icons are, see GREEN below). The same colours are the base of tools/atlas/weapon_textures.py's tiles.
BODY = colour("wpn_blued", 52, 56, 62)
LIGHT = colour("wpn_metal", 132, 134, 138)
DARK = colour("wpn_dark", 24, 24, 26)
GRIP = colour("wpn_grip", 38, 36, 34)
CHECK = colour("wpn_grip_check", 96, 66, 42)
# The grips and the shotgun's pump are oiled walnut, as the renders draw them; the sprites show neither from above.
WOOD = colour("wpn_wood", 84, 53, 32)
TUBE = colour("wpn_tank", 118, 108, 88)
HOSE = colour("wpn_hose", 70, 70, 74)
# The lit parts are the cyan of the ElectroGun in the concept render sheet (ConceptArt-GTA2-Weapons.png: its lit
# pixels average 31, 170, 199), not the lavender they were; the pickup sprites' coil is the same cyan.
COIL = colour("wpn_coil", 48, 196, 240)
BOTTLE = colour("wpn_bottle", 122, 74, 30)
RAG = colour("wpn_rag", 206, 198, 172)
FLAME = colour("wpn_flame", 255, 138, 16)
FLAME_RED = colour("wpn_flame_red", 214, 40, 6)
OLIVE = colour("wpn_grenade", 58, 58, 56)
# The lit marks of the sights (models3d_draw.cpp PickupGlow: a steady light of the material's own colour).
MARK = colour("wpn_sight_green", 120, 255, 130)
RED = colour("wpn_sight_red", 255, 44, 26)

# The street pickups wear the green of the code_obj1 sprites (18..105); the car's smg their orange-brown (134..141).
GREEN = [colour("pck_g_dark", 20, 62, 34), colour("pck_g_mid", 38, 104, 58), colour("pck_g_light", 62, 146, 86),
         colour("pck_g_bright", 118, 196, 134)]
RUST = [colour("wpn_orange_dark", 78, 34, 14), colour("wpn_orange_mid", 142, 68, 32), colour("wpn_orange", 186, 98, 50),
        colour("wpn_orange_light", 226, 148, 92)]
SHADE = {DARK: 0, GRIP: 0, WOOD: 0, BODY: 1, OLIVE: 1, CHECK: 2, TUBE: 2, BOTTLE: 1, LIGHT: 3, HOSE: 3, RAG: 3}


class Gun(object):
    def __init__(self):
        self.m = core.Mesh()

    def side(self, mat, pts, half, bevel=0.6, x=0.0):
        """A plate cut from a side-view outline, `half` pixels either way of x."""
        f = kit.Frame((0, 0, 1), (0, -1, 0), (1, 0, 0))
        kit.plate(self.m, mat, pts, x - half, x + half, bevel, f)

    def flanks(self, mat, pts, x, out=0.25, bevel=0.1):
        """The same thin plate on both sides of the gun, standing `out` proud of x."""
        for s in (-1, 1):
            self.side(mat, pts, (out + 0.3) / 2, bevel, s * (x + (out - 0.3) / 2))

    def tube(self, mat, row, profile, sides=20, x=0.0, sx=1.0, sy=1.0):
        """A turned part along the barrel: [(radius, column)]."""
        kit.turned(self.m, mat, (x, -row, 0), (0, 0, 1), profile, max(10, sides), sx=sx, sy=sy)

    def cyl(self, mat, row, c0, c1, r, sides=20, bevel=0.4, x=0.0, sx=1.0, sy=1.0):
        self.tube(mat, row, [(0, c0), (r - bevel, c0), (r, c0 + bevel), (r, c1 - bevel), (r - bevel, c1), (0, c1)], sides, x, sx, sy)

    def muzzle(self, row, c, r, wall, mat=LIGHT, depth=3.0, sides=20):
        """The mouth of a barrel: a rim, and the dark bore behind it."""
        self.tube(mat, row, [(r - wall, c + depth), (r - wall, c + .15), (r - wall + .15, c), (r - .2, c), (r, c + .2), (r, c + depth)], sides)
        self.tube(DARK, row, [(0, c + depth * .8), (r - wall + .05, c + depth * .8)], sides)

    def line(self, mat, pts, r, sides=8, closed=False):
        """A rod through (x, row, column) points."""
        kit.pipe(self.m, mat, [(x, -row, c) for x, row, c in pts], r, sides, up=(1, 0.01, 0), closed=closed)

    def pin(self, mat, row, c, r, x, out=0.3, sides=10):
        for s in (-1, 1):
            kit.turned(self.m, mat, (s * (x - .2), -row, c), (s, 0, 0), [(r, 0), (r, .1 + out), (r * .75, .2 + out), (0, .2 + out)], sides)

    # The sights. `row` is the line of sight: the top of a front post, the middle of a ring (SIGHTS below has it for each gun).
    # The eye is behind the gun, on +column, and the lit marks face it.
    def mark(self, mat, row, c, r, x=0.0):
        self.tube(mat, row, [(r, c - .3), (r, c + .06), (r * .7, c + .16), (0, c + .16)], 14, x)

    def post(self, row, c, base, half=.5, long=2.6, mat=RED):
        """A front sight: a ramp that rises to an upright rear face, with a lit bead under its top edge."""
        self.side(DARK, [(c - long, base), (c - .5, row + .1), (c, row), (c + .5, row), (c + .5, base)], half, .08)
        self.side(DARK, [(c - long - .6, base + .5), (c - long, base - .5), (c + .9, base - .5), (c + 1.4, base + .5)], half + .55, .15)
        self.mark(mat, row + half + .08, c + .5, half * .62)

    def notch(self, row, c, base, half=2.6, gap=1.15, deep=1.35, mat=MARK):
        """A rear sight: a block with a square notch, its two ears level with the front post, a lit dot on each."""
        self.side(BODY, kit.soft([(c - 2.6, base), (c - 1.8, row + deep + .1), (c + 1.0, row + deep + .1), (c + 1.4, base)], .2), half + .15, .2)
        ear = (half - gap) / 2
        for s in (-1, 1):
            self.side(DARK, [(c - 1.6, row + deep + .3), (c - .7, row), (c + .7, row), (c + .9, row + deep + .3)], ear, .1, s * (gap + ear))
            self.mark(mat, row + .62, c + .74, min(.42, ear * .6), s * (gap + ear))
        self.pin(LIGHT, row + deep + .75, c - .4, .42, half + .15, .12, 10)

    def ring(self, row, c, base, r0, r1, long=1.2, foot=1.5, sides=28):
        """An aperture on a foot, seen through along the barrel; r0 the hole, r1 the outside."""
        self.tube(DARK, row, [(r0, c + long), (r0, c), (r0 + .15, c - .15), (r1 - .15, c - .15), (r1, c), (r1, c + long),
                              (r1 - .15, c + long + .15), (r0 + .15, c + long + .15), (r0, c + long)], sides)
        self.side(DARK, [(c - .9, base), (c - .1, row + r1 - .25), (c + long + .1, row + r1 - .25), (c + long + 1.1, base)], foot, .2)
        self.pin(LIGHT, base - .55, c + long / 2, .4, foot, .12, 10)

    def ribs(self, c0, c1, row, half=1.5, step=1.3):
        """The matt cross ribs along the top that keep the light out of the sights."""
        for c in np.arange(c0, c1, step):
            self.side(DARK, [(c, row + .15), (c + .1, row - .3), (c + .55, row - .3), (c + .65, row + .15)], half, .06)

    def rear(self, dc, dr, half=3.5, ribs=True, well=None):
        """The rear half every gun in the art shares, moved by (columns, rows) from where the pistol's icon has it.
        `well`: the magazine goes into the grip (a pistol): "shut" with one in, "open" without."""
        q = lambda *p: np.array([(a + dc, b + dr) for a, b in p], float)
        self.side(BODY, kit.soft(q((16, 2), (37, 2), (37, 12), (31.6, 12), (31, 15), (16, 15)), (.2, 1.2, 1.2, 1, .4, .3)), half - .5, .8)
        self.cyl(BODY, 6.6 + dr, 25.6 + dc, 38.2 + dc, 4.5, 28, .9, sx=.96)                 # the round rear end
        # its cap, which a player looks at all the time: a stepped rim, the bolt's end with a slot in it, two screws
        self.tube(DARK, 6.6 + dr, [(3.5, 37.9 + dc), (3.5, 38.5 + dc), (3.3, 38.7 + dc), (2.7, 38.7 + dc), (2.55, 38.35 + dc), (0, 38.35 + dc)], 28, sx=.96)
        self.tube(BODY, 6.6 + dr, [(1.5, 38.2 + dc), (1.5, 38.9 + dc), (1.3, 39.1 + dc), (0, 39.1 + dc)], 20)
        self.side(DARK, [(38.8 + dc, 6.3 + dr), (39.16 + dc, 6.3 + dr), (39.16 + dc, 6.9 + dr), (38.8 + dc, 6.9 + dr)], 1.1, .02)
        for s in (-1, 1):
            self.tube(LIGHT, 6.6 + dr, [(.38, 38.2 + dc), (.38, 38.5 + dc), (.26, 38.6 + dc), (0, 38.6 + dc)], 10, s * 2.05)
        for c in (33.9, 34.9, 35.9, 36.9):                                                    # finger grooves round it
            self.tube(DARK, 6.6 + dr, [(4.4, c + dc - .25), (4.62, c + dc - .15), (4.62, c + dc + .15), (4.4, c + dc + .25)], 28, sx=.96)
        if ribs:
            self.ribs(17.2 + dc, 28.6 + dc, 2.0 + dr)
        # the frame plate round the action, the button in it and the dark collar hung below the top
        self.flanks(BODY, kit.soft(q((17.2, 3.4), (26, 3.4), (28.5, 7), (28.5, 13.6), (17.2, 13.6)), .8), half - .5, .55, .25)
        self.flanks(DARK, kit.soft(q((19.6, 2.8), (26.4, 2.8), (25.2, 7.8), (20.9, 7.8)), .9), half + .05, .22)
        self.pin(LIGHT, 5 + dr, 23 + dc, 1.35, half + .25, .35, 16)
        self.flanks(LIGHT, kit.soft(q((26.8, 8), (31.2, 8), (31.2, 9.1), (26.8, 9.1)), .4), 4.25, .3)   # the lit safety catch
        self.pin(DARK, 12 + dr, 19.2 + dc, .7, half + .05, .2, 10)
        self.pin(DARK, 12 + dr, 27 + dc, .7, half + .05, .2, 10)
        # trigger guard and trigger
        self.line(BODY, [(0, 14.6 + dr, 18.8 + dc), (0, 17.6 + dr, 18.9 + dc), (0, 19.2 + dr, 20 + dc), (0, 19.5 + dr, 22.5 + dc),
                         (0, 19.2 + dr, 25.5 + dc), (0, 18.4 + dr, 27 + dc)], .62, 10)
        self.line(LIGHT, [(0, 14.6 + dr, 23.4 + dc), (0, 16.2 + dr, 23.3 + dc), (0, 17.8 + dr, 22.4 + dc)], .5, 8)
        # the raked grip with its chequered cheeks
        if well == "open":
            self.hollow_grip(q)
        else:
            self.side(WOOD, kit.soft(q((25.8, 13.8), (31.6, 13.8), (31.6, 16), (35, 21.4), (38.2, 25.4), (37.6, 28.4), (33.6, 30), (30.4, 30),
                                       (27.4, 23.4)), (.2, .2, 1, 3, 1.6, 1.2, 1, .9, 3)), 2.9, 1.1)
        cheek = q((28.6, 16.6), (30.8, 16.6), (34, 21.8), (36.6, 25.4), (36.2, 27.2), (32, 27.4), (29.2, 22.4))
        self.flanks(DARK, kit.soft(cheek, .5), 2.85, .22)
        # the diagonal cuts of the chequering: each ends inside the cheek and lies in its face, not on rods proud of it
        along, across = core.unit(np.array([.42, .91])), core.unit(np.array([.91, -.42]))
        for k in range(7):
            m = np.array([30.1 + dc, 18.0 + dr]) + along * k * 1.32
            wide = 1.0 + .16 * k
            a, b = m - across * wide, m + across * wide
            self.flanks(CHECK, kit.bar(a[0], a[1], b[0], b[1], .55), 3.05, .1, .04)
        if well != "open":
            self.side(DARK, kit.soft(q((30.2, 29.4), (37.6, 28), (37.4, 29.2), (33.4, 30.7), (30.4, 30.7)), .4), 2.5 if well else 3.0, .3)
        if well:                                                # the flared mouth round the magazine's foot
            self.side(BODY, q((29.7, 28.6), (30.8, 28.4), (31.5, 31.3), (30.3, 31.5)), 3.3, .2)
            self.side(BODY, q((37.0, 26.9), (38.3, 26.6), (38.7, 29.4), (37.5, 29.8)), 3.3, .2)
            for s in (-1, 1):
                self.side(BODY, q((30.2, 28.8), (37.8, 27), (38.2, 29.5), (30.8, 31.4)), .4, .15, s * 2.95)
    def hollow_grip(self, q):
        """The grip of a pistol whose magazine is out: solid above, four walls round a dark shaft below."""
        self.side(WOOD, kit.soft(q((25.8, 13.8), (31.6, 13.8), (31.6, 16), (35, 21.4), (36.2, 22.9), (27.4, 23.4)), (.2, .2, 1, 3, .1, .1)), 2.9, .3)
        self.side(DARK, q((28.4, 23), (35.4, 22.6), (35.8, 23.4), (28.8, 23.9)), 1.95, .05)
        self.side(WOOD, q((27.4, 23.2), (28.9, 23.1), (31.8, 29.9), (30.4, 30)), 2.9, .3)
        self.side(WOOD, q((34.8, 22.7), (36.1, 22.7), (38.2, 25.4), (37.6, 28.4), (36.4, 28.9), (36.7, 25.8)), 2.9, .3)
        for s in (-1, 1):
            self.side(WOOD, q((27.6, 23.2), (36.0, 22.7), (38, 25.4), (37.4, 28.4), (33.6, 29.9), (30.5, 29.9)), .45, .1, s * 2.4)

    def well(self, c0, c1, front, back, top, mouth, outer, inner):
        """A magazine's well under a receiver: four walls round a shaft from c0 to c1, a dark roof in it, a lip round its mouth."""
        self.side(BODY, [(front, top), (c0, top), (c0, mouth), (front + 1.6, mouth), (front, mouth - 2.2)], outer, .4)
        self.side(BODY, [(c1, top), (back, top), (back, mouth - 1.8), (back - .8, mouth), (c1, mouth)], outer, .3)
        wall = (outer - inner) / 2
        for s in (-1, 1):
            self.side(BODY, [(c0 - .8, top), (c1 + .5, top), (c1 + .5, mouth), (c0 - .8, mouth)], wall, .1, s * (inner + wall))
            self.side(DARK, [(c0 - .9, mouth - 1), (c1 + .8, mouth - 1), (c1 + .8, mouth + .5), (c0 - .9, mouth + .5)], wall + .1, .15, s * (inner + wall + .2))
        for c in (c0 - .5, c1 + .4):
            self.side(DARK, [(c - .4, mouth - .6), (c + .4, mouth - .6), (c + .4, mouth + .5), (c - .4, mouth + .5)], outer + .3, .15)
        self.side(DARK, [(c0 - .2, top - .4), (c1 + .2, top - .4), (c1 + .2, top + .3), (c0 - .2, top + .3)], inner + .1, .05)

    def action(self, c0, c1, r0=2, r1=14, half=3.4):
        """The slotted front receiver of the smg, the launcher and the shotgun: two dark slots between bright ribs."""
        self.side(BODY, kit.soft([(c0, r0), (c1, r0), (c1, r1), (c0, r1)], .5), half, .8)
        for a, b, mat in ((1.4, 2.5, LIGHT), (3.3, 4.2, LIGHT), (6.2, 8.4, TUBE), (9, 9.9, LIGHT)):
            if r0 + b < r1:
                self.flanks(mat, kit.soft([(c0 + 1.3, r0 + a), (c1 - .8, r0 + a), (c1 - .8, r0 + b), (c0 + 1.3, r0 + b)], .25), half, .3)
        self.flanks(DARK, [(c0 + 1.3, r0 + 4.6), (c1 - .8, r0 + 4.6), (c1 - .8, r0 + 5.9), (c0 + 1.3, r0 + 5.9)], half, .1)

    def magazine(self, c0, c1, r0, r1, half=2.1):
        self.side(BODY, kit.soft([(c0, r0), (c1, r0), (c1, r1), (c0, r1)], .4), half, .6)
        m = (c0 + c1) / 2
        self.flanks(TUBE, kit.soft([(m - 1.3, r0 + 5), (m + 1.3, r0 + 5), (m + 1.3, r1 - 2.4), (m - 1.3, r1 - 2.4)], .6), half, .28)
        self.side(DARK, kit.soft([(c0 - .5, r1 - 1.1), (c1 + .5, r1 - 1.1), (c1 + .5, r1 + .2), (c0 - .5, r1 + .2)], .3), half + .4, .3)

    def spark(self, row, c=0.0, r=1.0):
        """The live electrode of the shocker and the baton: a needle, cooling discs and lit coils between them."""
        self.tube(LIGHT, row, [(0, c + .8), (.5, c + 1.2), (1.1, c + 5), (1.1, c + 27), (0, c + 27)], 10)
        self.tube(COIL, row, [(0, c + .7), (.58, c + 1.1), (.92, c + 3.0), (.92, c + 3.4), (0, c + 3.4)], 10)    # the live tip
        for a, b, rr in ((5, 6.2, 2.7), (8.8, 10.2, 3.6), (12.2, 13.4, 3.9), (14.8, 16, 4.1)):
            self.cyl(BODY, row, c + a, c + b, rr * r, 16, .3)
        for a, b, rr in ((6.4, 8.6, 1.9), (10.4, 12, 2.4), (13.5, 14.7, 2.7)):
            self.cyl(COIL, row, c + a, c + b, rr * r, 14, .4)

    def cell(self, row, c0, c1, r):
        """The glowing chamber: coils behind a cage of four bars."""
        prof, n = [(0, c0)], 4
        for k in range(n):
            a, w = c0 + (c1 - c0) * k / n, (c1 - c0) / n
            prof += [(r * .72, a + .05 * w), (r, a + .3 * w), (r, a + .7 * w), (r * .72, a + .95 * w)]
        self.tube(COIL, row, prof + [(0, c1)], 18)
        for k in range(4):
            a = math.radians(45 + 90 * k)
            x, y = math.cos(a) * (r + .25), math.sin(a) * (r + .25)
            self.line(DARK, [(x, row + y, c0 - .2), (x, row + y, c1 + .2)], .5, 6)


def pistol(magazine=True):
    g = Gun()
    g.side(BODY, kit.soft([(1.6, 3), (16.5, 3), (16.5, 12.6), (9, 12.6), (8.4, 11.4), (1.6, 11.4)], (.9, .2, .2, .5, .3, .9)), 3.1, .8)
    g.flanks(DARK, [(2.6, 9), (16.4, 9), (16.4, 10), (2.6, 10)], 2.95, .22)
    g.flanks(TUBE, kit.soft([(5, 4.6), (15.4, 4.6), (15.4, 8), (5, 8)], .5), 3.0, .3)
    for k in range(4):
        g.flanks(DARK, kit.bar(6.4 + k * 1.3, 5, 6.0 + k * 1.3, 7.6, .5), 3.25, .15, .05)
    g.muzzle(6.4, 1.0, 2.1, .7, LIGHT, 3.0, 24)
    # the ejection port on the right, the bright barrel in it
    g.side(DARK, kit.soft([(10.4, 3.5), (15.8, 3.5), (15.8, 5.4), (10.4, 5.4)], .3), .2, .05, 3.05)
    g.side(LIGHT, kit.soft([(10.9, 3.9), (15.3, 3.9), (15.3, 5.0), (10.9, 5.0)], .3), .2, .08, 3.15)
    g.ribs(6.6, 15.6, 3.0, 1.2)
    row, back = SIGHTS[0][:2]
    g.post(row, 4.2, 3.2, .48)
    g.notch(row, back, 2.4)
    g.rear(0, 0, well="shut" if magazine else "open")
    return g.m


def smg_body(g, d=0, magazine=True):
    g.action(14 + d, 26 + d)
    # the sights of both machine pistols are the pistol's: a red bead on a post between two green dots
    row, back = SIGHTS[1][0], SIGHTS[1][1] + d
    g.post(row, 10 + d, 3.4, .38, 2.0)
    g.notch(row, back, 2.4, 1.85, .84, 1.1)
    # the cocking handle in its slot on the left
    g.side(DARK, [(16 + d, 6.5), (25 + d, 6.5), (25 + d, 7.3), (16 + d, 7.3)], .2, .05, -3.45)
    kit.turned(g.m, LIGHT, (-3.3, -6.9, 17.6 + d), (-1, 0, 0), [(.45, 0), (.45, 1.1), (.8, 1.3), (.8, 2.4), (.6, 2.6), (0, 2.6)], 14)
    g.side(BODY, kit.soft([(15.2 + d, 13), (25.4 + d, 13), (25.4 + d, 16.4), (15.2 + d, 16.4)], .2), 3.0, .4)
    g.well(17.8 + d, 24.2 + d, 15.2 + d, 25.6 + d, 16.2, 20.4, 3.0, 2.2)
    if magazine:
        g.magazine(18 + d, 24 + d, 17, 39)
    g.rear(10 + d, 0)


def smg(magazine=True):
    g = Gun()
    g.tube(DARK, 7.6, [(1.5, 1.2), (1.7, 1.5), (1.7, 6), (0, 6)], 18)
    g.muzzle(7.6, .9, 1.75, .65, DARK, 1.6, 18)
    g.tube(BODY, 7.6, [(0, 4.6), (2.6, 4.6), (4.0, 6.2), (4.4, 7.4), (4.4, 12), (4.0, 12.6), (4.0, 14.4), (0, 14.4)], 28)
    for c in (7.6, 9.3, 11):
        g.tube(DARK, 7.6, [(4.3, c - .35), (4.62, c - .2), (4.62, c + .3), (4.3, c + .45)], 28)
    smg_body(g, 0, magazine)
    return g.m


def silenced(magazine=True):
    g = Gun()
    g.tube(DARK, 7.5, [(2.5, 1.2), (2.8, 1.6), (2.8, 20), (2.5, 20.4), (0, 20.4)], 24)
    g.muzzle(7.5, 1.0, 2.8, 1.5, DARK, 1.4, 24)
    for c in (4, 8, 12, 16):
        g.tube(GRIP, 7.5, [(2.7, c), (3.0, c + .15), (3.0, c + .8), (2.7, c + .95)], 24)
    g.tube(BODY, 7.5, [(0, 19.8), (3.4, 19.8), (4.5, 21), (4.5, 27), (3.9, 27.6), (3.9, 29.4), (0, 29.4)], 28)
    g.tube(LIGHT, 7.5, [(4.4, 22), (4.75, 22.2), (4.75, 23.8), (4.4, 24)], 28)
    smg_body(g, 15, magazine)
    return g.m


def launcher(magazine=True):
    """Loaded from behind: the tube is open at its rear end, where a rocket that is in shows its fins (`magazine`)."""
    g = Gun()
    row, bore = 13.6, 4.5
    g.tube(TUBE, row, [(5.0, 1.4), (5.3, 1.8), (5.3, 16), (4.9, 16.4), (4.9, 85)], 24)
    g.tube(DARK, row, [(3.9, 6), (3.9, 1.2), (4.2, 1), (4.9, 1), (5.1, 1.5)], 24)
    g.tube(DARK, row, [(0, 12), (4, 12), (4, 5)], 24)
    if magazine:
        g.tube(LIGHT, row, [(0, 9), (1.2, 8.6), (2.6, 5.8), (0, 2.2)][::-1], 14)                  # the warhead, just inside
    g.tube(BODY, row, [(4.8, 84), (6, 85.4), (6, 87.6), (5.6, 88), (bore + .3, 88), (bore, 87.6), (bore, 85)], 32)     # the rear flange
    g.tube(DARK, row, [(bore, 85.2), (bore, 53), (0, 53)], 32)                                    # the bore behind the receiver
    for s in (-1, 1):                                                                            # two rails the fins run on
        g.line(LIGHT, [(s * 3.05, row + 3.05, 86.4), (s * 3.05, row + 3.05, 54)], .22, 6)
    if magazine:
        # the rocket of the left hand (SPARE 23) laid down, its fins a little inside the rear end
        k = SPARE[23][2] / GUNS[2][2]
        kit.join(g.m, kit.moved(rocket(), [[1, 0, 0], [0, 0, 1], [0, -1, 0]], k, (0, -row, 86.2 - 34.5 * k)))
    for c in (48, 64):
        g.tube(BODY, row, [(4.8, c), (5.25, c + .3), (5.25, c + 1.7), (4.8, c + 2)], 24)
    g.flanks(BODY, kit.soft([(50, 12.7), (84, 12.7), (84, 14.5), (50, 14.5)], .4), 4.9, .2)
    g.side(BODY, kit.soft([(49, 17.8), (80, 17.8), (78, 19.2), (53, 20), (49, 20.4)], .3), 2.1, .3)
    g.action(17, 29, 9, 21, 5.4)
    g.side(BODY, kit.soft([(17, 20), (28.4, 20), (28.4, 23), (17, 23)], .3), 3.4, .5)
    # the upright grip of the left hand under the receiver
    g.side(DARK, kit.soft([(18.6, 22.6), (27.6, 22.6), (26.8, 25), (19.4, 25)], .4), 2.9, .4)
    g.side(WOOD, kit.soft([(20, 24.4), (26.2, 24.4), (25.7, 30), (26.1, 36), (26.6, 41.4), (20.2, 41.4), (19.8, 36), (20.3, 30)], .6), 2.35, .9)
    for k in range(6):
        g.flanks(CHECK, [(20.9, 27.2 + k * 2.2), (25.2, 27.2 + k * 2.2), (25.2, 27.9 + k * 2.2), (20.9, 27.9 + k * 2.2)], 2.3, .2)
    g.side(BODY, kit.soft([(19.6, 41), (27.2, 41), (27, 42.8), (20, 42.8)], .4), 2.7, .4)
    g.rear(12, 7, 5.6, ribs=False)
    # the scope: a wide tube open from end to end, a lit cross at its far end, a drum for the range on top
    row, back = SIGHTS[2][:2]
    c0, c1, r0, r1 = back - 13, back, 3.5, 4.1
    g.side(BODY, [(28, 9.4), (31, 7.4), (41, 7.4), (45, 9.4)], 1.7, .4)
    g.tube(DARK, row, [(r0, c1), (r0, c0)], 36)
    g.tube(BODY, row, [(r0, c0), (r0 + .3, c0 - .3), (r1 + .3, c0 - .3), (r1 + .5, c0), (r1 + .5, c0 + 2.6), (r1, c0 + 3.4), (r1, c1 - 2.6),
                       (r1 + .4, c1 - 2), (r1 + .4, c1), (r1 + .1, c1 + .3), (r0 + .2, c1 + .3), (r0, c1)], 36)
    for c in (c0 + 4, c1 - 4.6):
        g.tube(DARK, row, [(r1 - .1, c), (r1 + .5, c + .2), (r1 + .5, c + 1.4), (r1 - .1, c + 1.6)], 36)
    kit.turned(g.m, DARK, (0, -(row - r1 + .3), (c0 + c1) / 2 + .4), (0, 1, 0), [(1.5, 0), (1.5, 1.3), (1.2, 1.6), (0, 1.6)], 18)
    at = c0 - .1
    for s in (-1, 1):
        g.line(COIL, [(s * .75, row, at), (s * (r0 + .1), row, at)], .05, 6)
        g.line(COIL, [(0, row + s * .75, at), (0, row + s * (r0 + .1), at)], .05, 6)
    for k in (1.45, 2.15, 2.85):                                                                 # the drop of the rocket
        g.line(COIL, [(-.5, row + k, at), (.5, row + k, at)], .05, 6)
    g.mark(RED, row, at, .13)
    return g.m


def shocker():
    g = Gun()
    row = 11.6
    g.spark(row, 0)
    g.side(BODY, kit.soft([(15.4, 5), (18, 5), (18, 19.6), (15.4, 17)], .4), 4.4, .7)
    g.side(BODY, kit.soft([(26, 5), (29, 5), (29, 19.6), (26, 19.6)], .4), 4.4, .7)
    g.side(BODY, kit.soft([(17, 16), (30, 16), (30, 19.8), (17, 19.8)], .5), 3.6, .7)
    g.side(BODY, [(17, 4.8), (28, 4.8), (28, 6.6), (17, 6.6)], 3.2, .4)
    g.cell(row, 18, 26, 3.7)
    g.rear(12, 4, ribs=False)
    # The lamps of the concept render: a row of four on the round rear end and a strip along the lower frame.
    for c in (42, 44.1, 46.2, 48.3):
        g.pin(COIL, 9.4, c, .62, 4.2, .3, 12)
    g.flanks(COIL, kit.soft([(18.2, 17.4), (28.6, 17.4), (28.6, 18.4), (18.2, 18.4)], .4), 3.6, .25)
    g.cyl(TUBE, 3.2, 14.6, 45, 1.9, 16, .5)
    for c in (20, 35.4, 40.6):
        g.tube(DARK, 3.2, [(1.8, c), (2.35, c + .2), (2.35, c + 1.6), (1.8, c + 1.8)], 16)
        g.side(DARK, [(c + .1, 3.4), (c + 1.7, 3.4), (c + 1.7, 6), (c + .1, 6)], 1.2, .2)
    row, back = SIGHTS[3][:2]
    g.post(row, 17.6, 1.6, .5, 1.8, COIL)
    g.notch(row, back, 1.7, 2.5, 1.15, 1.1, COIL)
    return g.m


def shotgun(magazine=True):
    g = Gun()
    g.cyl(BODY, 6.6, 2.8, 40, 2.5, 18, .2)
    g.muzzle(6.6, 2.4, 2.65, .7, LIGHT, 2.5, 18)
    g.cyl(BODY, 12.4, 1.2, 52, 2.4, 18, .5)
    g.cyl(LIGHT, 12.4, .8, 2.2, 1.7, 16, .3)
    g.side(DARK, kit.soft([(6, 3.4), (8.8, 3.4), (8.8, 15.4), (6, 15.4)], .8), 2.9, .5)          # the barrel clamp
    row, back = SIGHTS[6][:2]
    g.post(row, 7.6, 3.6, .42, 1.4)
    g.ring(row, back, 1.2, 1.45, 2.1, 1.0)
    g.cyl(TUBE, 5.8, 31.6, 39.5, 3.5, 24, .8)
    prof = [(0, 28), (3.0, 28)]
    for k in range(5):                                                                            # the ribbed pump
        prof += [(3.7, 28.5 + k * 3.1), (3.7, 30.6 + k * 3.1), (3.0, 30.8 + k * 3.1), (3.0, 31.4 + k * 3.1)]
    g.tube(WOOD, 12.6, prof + [(0, 43.6)], 18, sy=1.05)
    g.action(38.6, 52.6, .8, 14.4, 3.4)
    # the loading port under the action: a frame round a dark opening, a bright gate across it when the tube is full
    for s in (-1, 1):
        g.side(BODY, [(40, 13.8), (51, 13.8), (50.6, 16), (40.4, 16)], .45, .2, s * 2.45)
    g.side(BODY, [(39.8, 13.8), (41, 13.8), (41, 16), (40.3, 16)], 2.9, .2)
    g.side(BODY, [(50, 13.8), (51.2, 13.8), (50.7, 16), (50, 16)], 2.9, .2)
    g.side(DARK, [(40.8, 14), (50.2, 14), (50.2, 14.6), (40.8, 14.6)], 2.05, .05)
    if magazine:
        g.side(LIGHT, [(41.2, 14.6), (49.8, 14.6), (49.8, 15.3), (41.2, 15.3)], 1.9, .2)
    g.rear(36, -1)
    return g.m


def baton():
    g = Gun()
    row = 5.6
    g.spark(row, 0, .9)
    g.cyl(BODY, row, 16, 18, 4.2, 20, .5)
    g.cell(row, 18, 26, 3.5)
    g.tube(BODY, row, [(0, 26), (4.2, 26), (4.3, 26.5), (4.3, 28.4), (3.7, 29), (3.7, 40), (0, 40)], 20)
    g.flanks(TUBE, kit.soft([(30, 4.4), (39, 4.4), (39, 6.6), (30, 6.6)], .6), 3.5, .35)
    prof = [(0, 39.6), (3.5, 39.6)]
    for k in range(7):
        prof += [(3.9, 40.2 + k * 3), (3.9, 42 + k * 3), (3.4, 42.2 + k * 3), (3.4, 42.8 + k * 3)]
    g.tube(GRIP, row, prof + [(0, 61.4)], 20)
    g.tube(BODY, row, [(0, 61), (3.8, 61), (3.9, 61.4), (3.9, 68), (3.2, 69.4), (0, 69.8)], 20)
    g.tube(LIGHT, row, [(3.85, 62.4), (4.1, 62.6), (4.1, 63.6), (3.85, 63.8)], 20)
    return g.m


def flamer(magazine=True):
    g = Gun()
    # the barrel in its shroud, vents along the underside
    g.side(BODY, kit.soft([(4, 5), (36, 5), (36, 11), (12, 11), (4, 9)], (.6, .3, .3, 1, .6)), 2.6, .8)
    g.cyl(TUBE, 7.2, 2.6, 37, 2.7, 18, .4)
    g.muzzle(7.2, 1.8, 2.9, .8, LIGHT, 3, 18)
    for k in range(5):
        g.flanks(DARK, kit.soft([(7 + k * 5.4, 8.8), (10.4 + k * 5.4, 8.8), (10.4 + k * 5.4, 10.2), (7 + k * 5.4, 10.2)], .4), 2.5, .3)
    # the igniter below it
    g.line(DARK, [(0, 13.6, 13), (0, 13.2, 6), (0, 11, 2.6)], .75, 8)
    g.cyl(LIGHT, 11.2, 2.0, 3.6, .9, 10, .2)
    if magazine:                                            # the fuel tank
        g.tube(TUBE, 15.8, [(0, 12.6), (1.6, 12.7), (3.4, 13.5), (4.4, 15), (4.6, 16.5), (4.6, 42), (4.2, 44), (3, 45.4), (0, 46)], 22)
        for c in (18, 38):
            g.tube(DARK, 15.8, [(4.5, c), (4.95, c + .2), (4.95, c + 1.6), (4.5, c + 1.8)], 22)
    else:                                                   # its empty cradle: a rail, two open clamps and the coupling
        g.side(BODY, kit.soft([(14, 10.4), (36, 10.4), (36, 11.8), (14, 11.8)], .3), 1.7, .3)
        for c in (18.8, 34.6):
            arc = [math.radians(a) for a in range(-20, 201, 20)]
            g.line(DARK, [(5.0 * math.cos(a), 15.8 - 5.0 * math.sin(a), c) for a in arc], .7, 8)
        g.cyl(LIGHT, 15.8, 31.6, 34.4, 1.3, 16, .3)
        g.cyl(DARK, 15.8, 31.4, 32, .8, 12, .1)
    g.action(34, 47, 5, 17.6, 3.4)
    g.rear(31, 3, ribs=False)
    row, back = SIGHTS[8][:2]
    g.post(row, 8, 5.2, .5, 3.2)
    g.notch(row, back, 5.2, 2.7, 1.25, 1.4)
    # the pipe: out of the tank, under it, up across the flank and over the top to the rear
    over = [(3.2, 22, 34), (5.0, 17, 37.4), (4.6, 10.6, 42.4), (4.0, 5.6, 46.8), (2.2, 3, 51)]
    if magazine:
        over = [(4.4, 14.4, 21.6), (5.2, 18, 22.2), (3.6, 21.8, 25), (1.6, 23.4, 29.6)] + over
    else:
        over = [(2.6, 16.6, 35)] + over[1:]
    g.line(HOSE, kit.curve(over, 40), .68, 8)
    g.cyl(DARK, 3.0, 45.6, 49.6, 1.7, 14, .4)
    g.line(HOSE, kit.curve([(2.2, 3, 50), (0, 2.2, 55), (0, 2, 59), (0, 4.6, 64.6)], 14), 1.15, 10)
    return g.m


def molotov():
    """Upright: y = 41 - icon row."""
    m = core.Mesh()
    kit.turned(m, BOTTLE, (0, 0, 0), (0, 1, 0), [(0, .8), (3.4, .4), (4.4, 0), (4.8, .7), (4.8, 17.4), (4.5, 19.6), (3.2, 21.6), (2.2, 23.2),
                                                 (1.9, 25), (1.9, 27), (2.3, 27.2), (2.3, 28.4), (1.8, 28.6), (0, 28.6)], 22)
    kit.turned(m, RAG, (0, 0, 0), (0, 1, 0), [(4.75, 5), (4.95, 5.2), (4.95, 13.6), (4.75, 13.8)], 22)     # the label
    kit.turned(m, DARK, (0, 0, 0), (0, 1, 0), [(4.9, 7.4), (5.05, 7.5), (5.05, 9.6), (4.9, 9.7)], 22)
    kit.turned(m, RAG, (0, 0, 0), (0, 1, 0), [(1.6, 28), (1.5, 30), (2.0, 31), (1.2, 32.4), (0, 33)], 9)
    kit.pipe(m, RAG, kit.curve([(1.2, 29.4, 0), (2.8, 28.4, .3), (3.1, 26, .6), (2.7, 24.2, .8)], 8), .75, 6, ry=.35)
    for mat, r0, y0, tall, lean, turn in ((FLAME, 2.3, 29, 7.6, 1.2, 0), (FLAME_RED, 1.5, 30.4, 10.6, 2.4, .6), (FLAME, 1.2, 30, 7.4, -2.6, 2.1)):
        n, rows = 9, []
        for t in np.linspace(0, 1, 8):
            r = r0 * math.sin(math.pi * min(1, .2 + t * .8)) ** .85
            a = np.arange(n) * 2 * math.pi / n + t * 1.3 + turn
            rows.append(np.stack([lean * t * t + np.cos(a) * r, np.full(n, y0 + t * tall), np.sin(a) * r + .5 * math.sin(3 * t + turn)], 1))
        p = np.array(rows)
        m.grid(mat, p, close_v=True, flip=True)
    return m


def grenade():
    """Upright: a pineapple of chequered iron, the fuse head and its lever on +x."""
    m = core.Mesh()
    rows, cols = 22, 32
    t = np.linspace(0, 1, rows)
    r = 5.4 * np.sqrt(np.clip(1 - np.abs(2 * t - 1) ** 2.7, 0, 1))
    r[0], r[-1] = 1.6, 2.0
    y = t * 11.4
    groove_t = np.minimum.reduce([np.abs(t - g) for g in (.2, .4, .6, .8)])
    a = np.arange(cols) * 2 * np.pi / cols
    groove_a = np.abs((np.arange(cols) % 4) - 0)
    d = np.where((groove_t[:, None] < .024) | (groove_a[None] == 0), .88, 1.0)
    d[[0, 1, -2, -1]] = 1.0
    rr = r[:, None] * d
    p = np.stack([rr * np.cos(a), np.repeat(y[:, None], cols, 1), rr * np.sin(a)], -1)
    n = core.grid_normals(np.concatenate([p, p[:, :1]], 1), close_v=True)[:, :-1, 1, 1]
    m.grid(OLIVE, p, close_v=True, flip=bool(np.einsum('ijk,ijk->', n, p - [0, 5.7, 0]) < 0))
    m.poly(OLIVE, p[0], (0, -1, 0))
    kit.turned(m, BODY, (0, 0, 0), (0, 1, 0), [(0, 10.8), (2.6, 10.8), (2.7, 11.2), (2.7, 12.4), (2.1, 12.8), (2.1, 14.4), (1.7, 14.8), (0, 14.8)], 18)
    side = kit.Frame((1, 0, 0), (0, 1, 0), (0, 0, 1))
    lever = kit.soft([(-1.4, 14.2), (3.2, 14.2), (6.0, 11.8), (6.6, 4.4), (6.1, 3.6), (5.8, 4.4), (5.2, 11.2), (2.8, 13.3), (-1.4, 13.3)], .5)
    kit.plate(m, LIGHT, lever, -.9, .9, .2, side)
    kit.pipe(m, LIGHT, [(-2.9 + 1.5 * math.cos(b), 12.7 + 1.5 * math.sin(b), .25 * math.sin(b)) for b in np.arange(14) * 2 * math.pi / 14], .3, 6,
             up=(0, 0, 1), closed=True)
    kit.rod(m, LIGHT, (0, 13.6, -2.4), (0, 13.6, 2.4), .4, 8)
    return m


# weapon_type -> (row of the line of sight, column of the rear sight). The game puts the player's eye on that line when he looks
# through the sights: `GunSights` in port/3D/models3d_draw.cpp has the same places as `sight_point` gives them, and changes with them.
SIGHTS = {0: (.2, 32), 1: (-.6, 44), 2: (3.6, 44), 3: (-1.0, 43), 6: (-1.7, 67), 8: (-1.6, 43.4), 9: (-.6, 59), 10: (.2, 32)}

# weapon_type -> (drawing, the icon point in the fist, model units per icon pixel). Every two-handed gun has its
# magazine, pump or tank 0.042 ahead of the grip: that is where the renderer's arm pose puts the left palm.
GUNS = {0: (pistol, (30.2, 17.6), .00140), 1: (smg, (40.6, 17.6), .00200), 2: (launcher, (42.8, 24.4), .00200),
        3: (shocker, (42.4, 21.8), .00150), 6: (shotgun, (66.4, 16.4), .00166), 7: (baton, (50, 3.4), .00125),
        8: (flamer, (61.4, 20.4), .00140), 9: (silenced, (55.6, 17.6), .00200), 10: (pistol, (30.2, 17.6), .00150)}
# weapon_type -> (drawing, the height of the drawing that lies in the middle of the fist, model units per icon pixel)
THROWN = {4: (molotov, 8.2, .00173), 5: (grenade, 5.0, .00180)}
# The fist closes round an axis across the hand, thumb on -z, not along the forearm (+y is the wrist): a thrown weapon
# stands in it with its neck past the thumb, leant forward so that it is upright while the forearm is held out. The
# point is the middle of the channel of a hand opened to 0.75 (models3d_draw.cpp kThrownGrip, pedpose.py THROWN_GRIP).
THROWN_FIST = np.array([-.0565, .1640, 0.0])
THROWN_LEAN = .25
FIST = np.array([-.062, .1836, 0.0])                    # Hand.R's fist in the pedestrian's rest pose, with the ground lift
PALM = np.array([-.0577, .1418, .0058])                 # the left palm of a two-handed hold
PICKUP_PX = {0: 26, 1: 28, 2: 46, 3: 34, 4: 24, 5: 16, 6: 46, 7: 26, 8: 36, 9: 38, 10: 28}
TWO_HANDED = (1, 2, 6, 8, 9)


# What a VR player's left hand brings from his belt (port/vr/vr_play.cpp, MagazineModel): drawn like the guns, standing
# in the fist with its top past the thumb.
BRASS = colour("wpn_brass", 176, 132, 60)


def upright(m, mat, c, profile, sides=20):
    """A turned part on the vertical through column c: [(radius, row)], from the bottom up."""
    kit.turned(m, mat, (0, 0, c), (0, 1, 0), [(r, -row) for r, row in profile], sides)


def clip_rounds(g, c0, c1, row, r):
    """The two uppermost rounds between the lips of a magazine, lying along the barrel."""
    for k, x in ((0, .35), (1, -.35)):
        g.tube(BRASS, row + k * r * 1.5, [(0, c0 + .8), (r * .5, c0 + 1.1), (r, c0 + 2.2), (r, c1 - .5), (0, c1 - .5)], 12, x=x)


def pistol_clip():
    g = Gun()
    g.side(BODY, kit.soft([(0, 1.6), (6, .6), (6, 17), (0, 17)], .4), 1.75, .4)
    for k in range(4):
        g.pin(BRASS, 6 + k * 2.4, 3, .55, 1.7, .08, 10)
    clip_rounds(g, 0, 6, .9, 1.1)
    g.side(DARK, kit.soft([(-.6, 16.6), (6.6, 16.6), (6.6, 18.2), (-.6, 18.2)], .4), 2.2, .3)
    return g.m


def smg_clip():
    g = Gun()
    g.magazine(0, 6, 1, 21)
    clip_rounds(g, 0, 6, .5, 1.2)
    return g.m


def shell():
    m = core.Mesh()
    upright(m, BRASS, 0, [(0, 10.4), (1.75, 10.4), (1.75, 9.9), (1.5, 9.8), (1.5, 7.4), (0, 7.4)])
    upright(m, FLAME_RED, 0, [(0, 7.6), (1.46, 7.6), (1.46, .5), (1.2, .1), (0, .1)])
    return m


def rocket():
    m = core.Mesh()
    upright(m, TUBE, 0, [(0, 34), (3.0, 34), (3.2, 33.4), (3.2, 14), (0, 14)], 24)
    upright(m, LIGHT, 0, [(0, 14.4), (3.6, 14.4), (3.6, 12.2), (0, 12.2)], 24)
    upright(m, BODY, 0, [(0, 12.6), (3.4, 12.6), (3.2, 8), (2.2, 3.4), (.9, .6), (0, .3)], 24)
    side = kit.Frame((1, 0, 0), (0, 1, 0), (0, 0, 1))
    across = kit.Frame((0, 0, 1), (0, 1, 0), (1, 0, 0))
    for s in (-1, 1):
        fin = [(s * 2.6, -27), (s * 5.1, -30.5), (s * 5.1, -34.5), (s * 2.6, -34)]
        for f in (side, across):
            kit.plate(m, DARK, fin if s > 0 else fin[::-1], -.3, .3, .1, f)
    return m


def fuel():
    """The flamethrower's own tank (flamer), stood up."""
    m = core.Mesh()
    tank = [(0, 0), (1.6, .1), (3.4, .9), (4.4, 2.4), (4.6, 3.9), (4.6, 29.4), (4.2, 31.4), (3, 32.8), (0, 33.4)]
    upright(m, TUBE, 0, tank[::-1], 24)
    for row in (6.3, 26.3):
        upright(m, DARK, 0, [(4.5, row + .9), (4.95, row + .7), (4.95, row - .7), (4.5, row - .9)], 24)
    return m


# model number -> (drawing, the point in the fist as (column, row), model units per pixel): the pistols', the two smgs',
# the shotgun's, the rocket launcher's and the flamethrower's
SPARE = {20: (pistol_clip, (3, 13.5), .00140), 21: (smg_clip, (3, 15.5), .00200), 22: (shell, (0, 6.5), .00190),
         23: (rocket, (0, 22), .00170), 24: (fuel, (0, 16.7), .00140)}

# A gun with its magazine out (OwnBody::mGunOpen): its number is the gun's own and 30.
OPEN = (0, 1, 2, 6, 8, 9, 10)


def draw(kind):
    if kind - 30 in OPEN:
        return GUNS[kind - 30][0](magazine=False)
    if kind in SPARE:
        return SPARE[kind][0]()
    return (GUNS.get(kind) or THROWN[kind])[0]()


def in_hand(kind, mesh):
    """The pedestrian's rest frame: the arm hangs, so the barrel points down (-y) and the gun's top forward (-z)."""
    if kind in THROWN:
        _, hold, k = THROWN[kind]
        up = np.array([0, -THROWN_LEAN, -1.0]) / math.hypot(1, THROWN_LEAN)
        turn = np.stack([[1.0, 0, 0], up, np.cross([1.0, 0, 0], up)], 1)
        return kit.moved(mesh, turn, k, THROWN_FIST - up * hold * k)
    _, (c, r), k = GUNS.get(kind if kind < 30 else kind - 30) or SPARE[kind]
    turn = np.array([[1, 0, 0], [0, 0, 1], [0, -1, 0]], float)
    return kit.moved(mesh, turn, k, FIST - np.array([0, c, r]) * k)


def tank_shell(spent=False):
    """A round of the tank (carsmith/turret.py `shell`, the same measures), held round its middle with its point past the thumb; `spent`: the empty case."""
    m = core.Mesh()
    brass, steel = kit.colour("round_case", 158, 112, 41), kit.colour("round_point", 87, 92, 77)        # plain, as those in the rack
    foot, up = FIST + np.array([0, 0, .050]), np.array([0, 0, -1.0])
    case = [(.0002, 0), (.0118, 0), (.0118, .0022), (.0108, .0030), (.0108, .060), (.0092, .066)]
    core.lathe(m, brass, foot, up, case + ([(.0084, .066), (.0090, .058), (.0002, .050)] if spent else []), 18, crease=(1, 2, 3))
    if not spent:
        core.lathe(m, steel, foot, up, [(.0092, .066), (.0090, .074), (.0066, .088), (.0026, .098), (.0002, .100)], 18)
    return m


def cigarette(thrown=False):
    """7.7 cm. In the hand: across the first bones of the index and the middle finger, the mouth's end on the palm's side
    (vr_play.cpp, ForCigarette, has the same two ends). Thrown: its middle where the fist would be, the lit end ahead."""
    paper, tip, ember = kit.colour("cig_paper", 224, 221, 210), kit.colour("cig_filter", 196, 132, 66), kit.colour("cig_flame", 250, 92, 24)
    if thrown:
        a, b = FIST + (0, .0093, 0), FIST - (0, .0093, 0)
    else:
        a, b = np.array([-.0629, .1730, -.0005]), np.array([-.0795, .1647, -.0005])
    way = (b - a) / np.linalg.norm(b - a)
    m = core.Mesh()
    at = lambda s: s * float(np.linalg.norm(b - a))
    kit.turned(m, tip, a, way, [(0, 0), (.00062, 0), (.00066, at(.03)), (.00066, at(.30))], 12)
    kit.turned(m, paper, a, way, [(.00064, at(.30)), (.00064, at(.93))], 12)
    kit.turned(m, ember, a, way, [(.00062, at(.93)), (.00058, at(.97)), (.0003, at(1.0)), (0, at(1.0))], 12)
    return m


def sight_point(kind):
    """The rear sight from the fist in the weapon's file: (along the barrel towards the wrist, up), in model units."""
    (row, back), (_, (c, r), k) = SIGHTS[kind], GUNS[kind]
    return (back - c) * k, (r - row) * k


def pickup_cells(px):
    """How long the pickup is: the sprite's longest side, small ones helped a little."""
    return .30 + (px / 64.0 - .42) * .55


def pickup(kind, mesh, shades=GREEN):
    def name(mat):
        return shades[SHADE[mat]] if mat in SHADE else mat
    if kind == 10:                                                        # two pistols, crossed as the icon shows them
        a = kit.moved(mesh, shift=(-3.7, 0, 0))
        mesh = kit.join(a, kit.moved(mesh, shift=(3.7, -9, -7)))
    if kind in THROWN:
        rot = kit.rotation((0, 0, 1), -24)
    else:
        rot = kit.rotation((0, 0, 1), 18) @ kit.rotation((1, 0, 0), 25)
    return kit.stand(kit.moved(mesh, rot, names=name), longest=pickup_cells(PICKUP_PX[kind]))


def palm_gap(mesh):
    """From the left palm to the nearest triangle, in model units (sampled)."""
    best = 1e9
    for chunks in mesh.parts.values():
        for p, _, _ in chunks:
            t = p.reshape(-1, 3, 3)
            for u, v in ((1 / 3, 1 / 3), (0, 0), (1, 0), (0, 1), (.5, .5), (.5, 0), (0, .5), (.2, .2), (.6, .2), (.2, .6)):
                q = t[:, 0] * (1 - u - v) + t[:, 1] * u + t[:, 2] * v
                best = min(best, float(np.linalg.norm(q - PALM, axis=1).min()))
    return best
