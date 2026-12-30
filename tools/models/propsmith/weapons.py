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

    def rear(self, dc, dr, half=3.5, sight=True):
        """The rear half every gun in the art shares, moved by (columns, rows) from where the pistol's icon has it."""
        q = lambda *p: np.array([(a + dc, b + dr) for a, b in p], float)
        self.side(BODY, kit.soft(q((16, 2), (37, 2), (37, 12), (31.6, 12), (31, 15), (16, 15)), (.2, 1.2, 1.2, 1, .4, .3)), half - .5, .8)
        self.cyl(BODY, 6.6 + dr, 25.6 + dc, 38.2 + dc, 4.5, 28, .9, sx=.96)                 # the round rear end
        self.cyl(DARK, 6.6 + dr, 37.9 + dc, 38.6 + dc, 3.3, 28, .2, sx=.96)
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
        self.side(DARK, kit.soft(q((30.2, 29.4), (37.6, 28), (37.4, 29.2), (33.4, 30.7), (30.4, 30.7)), .4), 3.0, .3)
        if sight:                                                                             # the same block from the side, a notch from behind
            for s in (-1, 1):
                self.side(DARK, q((30.6, 2.2), (31.2, .8), (32.8, .8), (33.4, 2.2)), .5, .15, s * .95)
            self.side(DARK, q((30.6, 2.3), (30.9, 1.5), (33.1, 1.5), (33.4, 2.3)), 1.4, .1)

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


def pistol():
    g = Gun()
    g.side(BODY, kit.soft([(1.6, 3), (16.5, 3), (16.5, 12.6), (9, 12.6), (8.4, 11.4), (1.6, 11.4)], (.9, .2, .2, .5, .3, .9)), 3.1, .8)
    g.flanks(DARK, [(2.6, 9), (16.4, 9), (16.4, 10), (2.6, 10)], 2.95, .22)
    g.flanks(TUBE, kit.soft([(5, 4.6), (15.4, 4.6), (15.4, 8), (5, 8)], .5), 3.0, .3)
    for k in range(4):
        g.flanks(DARK, kit.bar(6.4 + k * 1.3, 5, 6.0 + k * 1.3, 7.6, .5), 3.25, .15, .05)
    g.muzzle(6.4, 1.0, 2.1, .7, LIGHT, 3.0, 24)
    g.side(DARK, [(3, 3.2), (3.4, 2), (4.8, 2), (5.4, 3.2)], .7, .15)
    g.rear(0, 0)
    return g.m


def smg_body(g, d=0, magazine=True):
    g.action(14 + d, 26 + d)
    g.side(BODY, kit.soft([(15.2 + d, 13), (25.4 + d, 13), (25.4 + d, 18.6), (24.4 + d, 20.4), (17 + d, 20.4), (15.2 + d, 18)], .5), 3.0, .6)
    if magazine:
        g.magazine(18 + d, 24 + d, 19, 39)
    else:                                                   # the empty well
        g.side(DARK, [(18.4 + d, 19.6), (23.6 + d, 19.6), (23.6 + d, 20.9), (18.4 + d, 20.9)], 1.9, .2)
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
    g = Gun()
    row = 13.6
    g.tube(TUBE, row, [(5.0, 1.4), (5.3, 1.8), (5.3, 16), (4.9, 16.4), (4.9, 85)], 24)
    g.tube(DARK, row, [(3.9, 6), (3.9, 1.2), (4.2, 1), (4.9, 1), (5.1, 1.5)], 24)
    g.tube(DARK, row, [(0, 5.6), (4, 5.6)], 24)
    g.tube(LIGHT, row, [(0, 9), (1.2, 8.6), (2.6, 5.8), (0, 2.2)][::-1], 14)                      # the warhead, just inside
    g.tube(BODY, row, [(4.8, 84), (6, 85.4), (6, 87.6), (5.6, 88), (4.2, 88), (4, 84)], 24)     # the rear flange
    g.tube(DARK, row, [(4.1, 86), (0, 86)], 24)
    for c in (48, 64):
        g.tube(BODY, row, [(4.8, c), (5.25, c + .3), (5.25, c + 1.7), (4.8, c + 2)], 24)
    g.side(BODY, kit.soft([(49, 15), (62, 13.6), (84, 12.4), (84, 13.8), (62, 15.2), (49, 17.4)], .4), 5.05, .3)
    g.action(17, 29, 9, 21, 5.4)
    g.side(BODY, kit.soft([(17, 20), (28.4, 20), (28.4, 26.4), (26.6, 27.6), (19, 27.6), (17, 25)], .6), 3.4, .7)
    if magazine:
        g.magazine(20, 26, 26, 46, 2.2)
    g.rear(12, 7, 5.6, sight=False)
    g.side(BODY, [(28, 9.4), (33, 6), (42, 6), (46, 9.4)], 1.7, .4)                              # the scope's saddle
    g.tube(BODY, 4.4, [(1.6, 25), (1.7, 24.2), (2.6, 24.2), (2.6, 30), (2.1, 31), (2.1, 43), (2.4, 46), (2.8, 50), (2.8, 52), (1.8, 52.2), (1.8, 51)], 18)
    for c in (24.7, 51.6):
        g.tube(COIL if c < 30 else DARK, 4.4, [(0, c), (1.75, c)], 18)
    for c in (27.6, 42):
        g.tube(DARK, 4.4, [(2.1, c), (3.1, c + .2), (3.1, c + 1.7), (2.1, c + 1.9)], 18)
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
    g.rear(12, 4, sight=False)
    # The lamps of the concept render: a row of four on the round rear end and a strip along the lower frame.
    for c in (42, 44.1, 46.2, 48.3):
        g.pin(COIL, 9.4, c, .62, 4.2, .3, 12)
    g.flanks(COIL, kit.soft([(18.2, 17.4), (28.6, 17.4), (28.6, 18.4), (18.2, 18.4)], .4), 3.6, .25)
    g.cyl(TUBE, 3.2, 14.6, 45, 1.9, 16, .5)
    for c in (20, 35.4, 40.6):
        g.tube(DARK, 3.2, [(1.8, c), (2.35, c + .2), (2.35, c + 1.6), (1.8, c + 1.8)], 16)
        g.side(DARK, [(c + .1, 3.4), (c + 1.7, 3.4), (c + 1.7, 6), (c + .1, 6)], 1.2, .2)
    return g.m


def shotgun():
    g = Gun()
    g.cyl(BODY, 6.6, 2.8, 40, 2.5, 18, .2)
    g.muzzle(6.6, 2.4, 2.65, .7, LIGHT, 2.5, 18)
    g.cyl(BODY, 12.4, 1.2, 52, 2.4, 18, .5)
    g.cyl(LIGHT, 12.4, .8, 2.2, 1.7, 16, .3)
    g.side(DARK, kit.soft([(6, 3.4), (8.8, 3.4), (8.8, 15.4), (6, 15.4)], .8), 2.9, .5)          # the barrel clamp
    g.side(DARK, [(6.6, 3.6), (7, 2), (8, 2), (8.4, 3.6)], .7, .15)
    g.cyl(TUBE, 5.8, 31.6, 39.5, 3.5, 24, .8)
    prof = [(0, 28), (3.0, 28)]
    for k in range(5):                                                                            # the ribbed pump
        prof += [(3.7, 28.5 + k * 3.1), (3.7, 30.6 + k * 3.1), (3.0, 30.8 + k * 3.1), (3.0, 31.4 + k * 3.1)]
    g.tube(WOOD, 12.6, prof + [(0, 43.6)], 18, sy=1.05)
    g.action(38.6, 52.6, .8, 14.4, 3.4)
    g.rear(36, -1, sight=False)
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


def flamer():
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
    # the fuel tank
    g.tube(TUBE, 15.8, [(0, 12.6), (1.6, 12.7), (3.4, 13.5), (4.4, 15), (4.6, 16.5), (4.6, 42), (4.2, 44), (3, 45.4), (0, 46)], 22)
    for c in (18, 38):
        g.tube(DARK, 15.8, [(4.5, c), (4.95, c + .2), (4.95, c + 1.6), (4.5, c + 1.8)], 22)
    g.action(34, 47, 5, 17.6, 3.4)
    g.rear(31, 3, sight=False)
    # the pipe: out of the tank, under it, up across the flank and over the top to the rear
    g.line(HOSE, kit.curve([(4.4, 14.4, 21.6), (5.2, 18, 22.2), (3.6, 21.8, 25), (1.6, 23.4, 29.6), (3.2, 22, 34), (5.0, 17, 37.4),
                            (4.6, 10.6, 42.4), (4.0, 5.6, 46.8), (2.2, 3, 51)], 40), .68, 8)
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
        fin = [(s * 2.6, -27), (s * 5.6, -30.5), (s * 5.6, -34.5), (s * 2.6, -34)]
        for f in (side, across):
            kit.plate(m, DARK, fin if s > 0 else fin[::-1], -.3, .3, .1, f)
    return m


def fuel():
    m = core.Mesh()
    upright(m, TUBE, 0, [(0, 26), (4.6, 26), (5.8, 24.8), (5.8, 7), (4.4, 4.6), (2, 3.8), (0, 3.8)], 24)
    for row in (9, 21):
        upright(m, DARK, 0, [(5.7, row + .9), (6.1, row + .7), (6.1, row - .7), (5.7, row - .9)], 24)
    upright(m, LIGHT, 0, [(0, 4), (1.5, 4), (1.5, 1.4), (2.1, 1.2), (2.1, .2), (0, .2)], 16)
    return m


# model number -> (drawing, the point in the fist as (column, row), model units per pixel): the pistols', the two smgs',
# the shotgun's, the rocket launcher's and the flamethrower's
SPARE = {20: (pistol_clip, (3, 13.5), .00140), 21: (smg_clip, (3, 15.5), .00200), 22: (shell, (0, 6.5), .00190),
         23: (rocket, (0, 22), .00170), 24: (fuel, (0, 17), .00170)}

# A gun with its magazine out (OwnBody::mGunOpen): its number is the gun's own and 30.
OPEN = (1, 2, 9)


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
