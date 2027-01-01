"""The street props the levels really place: phone booth, bollard, cone, roadblock, traffic light, crusher, crane mast.

In cells, y up, the front on -z (the phone's on -x, the way the game turns it). Footprints are the sprites' own.
"""
import math

import numpy as np

import kit
from kit import colour, core

X_SIDE = kit.Frame((0, 0, 1), (0, 1, 0), (1, 0, 0))          # drawn in (z, y), thick along x
Z_SIDE = kit.Frame((1, 0, 0), (0, 1, 0), (0, 0, 1))          # drawn in (x, y), thick along z


def rect(x0, y0, x1, y1, r=0.0):
    q = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    return kit.soft(q, r) if np.any(r) else np.array(q, float)


# ---------------------------------------------------------------- the phone (code_obj1 510..512)

HOOK = (.076, .275, -.1238)      # the middle of the receiver on its hook in the headset (kReceiver in port/vr/vr_play.hpp)


def phone(receiver=True):
    """The sprite from above is a U of the gang's colour open to the west, a beige payphone across it and, on top of
    the back third, the receiver: here that is the hood with a big receiver on it, and it lights up when it rings.
    `frame` and `handset` in a material's name take the sprite's own colours at run time (ObjSlot)."""
    frame, inner = colour("booth_frame", 66, 132, 206), colour("booth_dark", 16, 24, 40)
    steel, cream = colour("booth_steel", 128, 132, 136), colour("booth_cream", 198, 180, 160)
    keys, light = colour("booth_keys", 92, 88, 84), colour("booth_display", 174, 226, 242)
    hand, pane = colour("booth_handset", 206, 189, 173), colour("booth_pane", 34, 56, 84)
    m = core.Mesh()
    x0, x1, z0, z1, top = -.140625, .25, -.234375, .21875, .446
    zc = (z0 + z1) / 2
    # the plinth and the two side walls, each a frame round a dark pane
    kit.box(m, inner, (x0 + .012, x1 - .006), (0, .022), (z0 + .008, z1 - .008), .005)
    wall = lambda k: kit.soft([(x0 + k, .012 + k), (x1 - k, .012 + k), (x1 - k, .43 - k), (x0 + .052 + k * .4, .43 - k), (x0 + k, .365 - k)],
                              (.01, .01, .012, .05, .05), 4)
    for s, z in ((-1, z0), (1, z1)):
        a, b = sorted((z, z - s * .034))
        kit.plate(m, frame, wall(0), a, b, .006, Z_SIDE)
        for face in (z + s * .0015, z - s * .0355):
            a, b = sorted((face, face - math.copysign(.006, face - (z - s * .017))))
            kit.plate(m, pane, kit.soft([(x0 + .04, .15), (.055, .15), (.055, .385), (x0 + .07, .385), (x0 + .04, .345)], (.012, .012, .012, .03, .03), 3), a, b, .001, Z_SIDE)
            kit.plate(m, inner, rect(x0 + .04, .05, .055, .125, .01), a, b, .001, Z_SIDE)
    # the back wall and the hood over the console, with a lit strip along its front edge
    kit.box(m, frame, (x1 - .034, x1 - .003), (.012, .37), (z0 + .02, z1 - .02), .004)
    kit.plate(m, frame, kit.soft([(.075, .372), (.105, .352), (x1, .352), (x1, top - .012), (.115, top - .012), (.075, .408)], (.008, .006, .002, .01, .03, .014), 3),
              z0 + .002, z1 - .002, .006, Z_SIDE)
    kit.box(m, light, (.071, .082), (.378, .402), (z0 + .055, z1 - .055), .004)
    # the receiver on the hood, as the art shows it from above
    kit.pipe(m, hand, kit.curve([(.166, top - .012, zc - .098), (.196, top - .004, zc - .06), (.205, top - .001, zc), (.196, top - .004, zc + .06), (.166, top - .012, zc + .098)], 14),
             .0155, 10, round_ends=2)
    for s in (-1, 1):
        kit.turned(m, hand, (.158, top - .012, zc + s * .096), (-.35, .2, s * .5), [(0, -.02), (.024, -.018), (.027, -.008), (.024, .012), (.012, .018), (0, .018)], 14)
    # the payphone: a beige case on the back wall
    cx = .098                                                            # its face
    kit.plate(m, cream, kit.soft([(cx + .03, .10), (x1 - .02, .10), (x1 - .02, .352), (cx + .02, .352), (cx, .325), (cx, .225), (cx + .014, .20), (cx + .014, .12)],
                                 (.01, .004, .004, .014, .012, .01, .008, .01), 3), zc - .178, zc + .178, .007, Z_SIDE)
    kit.box(m, inner, (cx - .003, cx + .01), (.215, .335), (zc - .052, zc + .162), .004)              # the dark instrument panel
    kit.box(m, light, (cx - .006, cx + .006), (.304, .326), (zc - .036, zc + .062), .003)            # display
    for r in range(4):
        for c in range(3):
            kit.box(m, cream if r < 3 or c == 1 else keys, (cx - .009, cx + .004), (.2265 + r * .0185, .2405 + r * .0185),
                    (zc - .036 + c * .034, zc - .012 + c * .034), .003, n=1)
    kit.box(m, steel, (cx - .007, cx + .006), (.228, .326), (zc + .084, zc + .148), .004)            # coin plate, slot, lever
    kit.box(m, inner, (cx - .009, cx), (.30, .306), (zc + .1, zc + .132), .001, n=1)
    kit.rod(m, steel, (cx - .012, .262, zc + .116), (cx, .262, zc + .116), .012, 12)
    kit.box(m, steel, (cx + .004, cx + .024), (.13, .188), (zc + .062, zc + .148), .005)             # coin return
    kit.box(m, inner, (cx + .001, cx + .01), (.138, .168), (zc + .074, zc + .136), .003)
    kit.box(m, steel, (.062, cx + .03), (.105, .114), (zc - .178, zc + .178), .003)                    # the shelf
    # the receiver on its hook, left of the panel, and its cord
    hz = zc - .116
    kit.box(m, steel, (cx - .012, cx + .006), (.232, .322), (hz - .034, hz + .034), .006)
    if not receiver:
        return m
    kit.pipe(m, hand, kit.curve([(cx - .018, .222, hz), (cx - .036, .245, hz), (cx - .038, .275, hz), (cx - .036, .306, hz), (cx - .018, .328, hz)], 12), .0115, 10)
    for y, d in ((.226, -.3), (.324, .3)):
        kit.turned(m, hand, (cx - .022, y, hz), (1, d * .4, 0), [(0, -.013), (.017, -.011), (.019, -.002), (.016, .008), (0, .009)], 12)
    kit.pipe(m, keys, kit.curve([(cx - .026, .213, hz), (cx - .03, .16, hz + .012), (cx - .02, .128, hz + .05), (cx + .004, .15, hz + .08), (cx + .034, .185, hz + .07)], 18), .0045, 6)
    return m


def phone_headset():
    """The same booth for the player in it: its hook is empty, the receiver is `receiver`, of a real one's size."""
    m = phone(False)
    steel, keys = colour("booth_steel", 128, 132, 136), colour("booth_keys", 92, 88, 84)
    x, y, z = HOOK
    for s in (-1, 1):                                                    # the cradle the two cups lie on
        kit.box(m, steel, (x + .003, x + .012), (y + s * .024 - .003, y + s * .024 + .003), (z - .011, z + .011), .001)
        kit.box(m, steel, (x - .009, x + .010), (y + s * .024 - .0125 - .002, y + s * .024 - .0125), (z - .008, z + .008), .0008)
    kit.turned(m, keys, (x + .012, y - .052, z), (-1, 0, 0), [(0, 0), (.006, 0), (.005, .008), (0, .009)], 10)      # where the cord comes out
    return m


def receiver():
    """A telephone's receiver, 24 cm: upright round the middle of its handle, the ear's end up, the cups to +x."""
    hand, dark = colour("booth_handset", 206, 189, 173), colour("booth_dark", 16, 24, 40)
    m = core.Mesh()
    kit.pipe(m, hand, kit.curve([(.0035, -.0245, 0), (.0008, -.016, 0), (0, 0, 0), (.0008, .016, 0), (.0035, .0245, 0)], 16), .0036, 14, ry=.0030)
    for s in (-1, 1):
        at, way = (.0035, s * .0235, 0), (1, -s * .16, 0)
        kit.turned(m, hand, at, way, [(0, -.0045), (.0045, -.0040), (.0066, -.0015), (.0074, .0025), (.0070, .0055), (.0060, .0062), (0, .0062)], 24)
        kit.turned(m, dark, at, way, [(.0050, .0060), (.0046, .0066), (0, .0064)], 20)
    kit.turned(m, dark, (.0035, -.0300, 0), (0, -1, 0), [(0, -.002), (.0016, -.002), (.0014, .003), (0, .003)], 10)
    return m


def cord_link():
    """A short piece of the receiver's cord along -z, laid end to end from the box to the hand (frame3d.cpp, AddCord)."""
    keys = colour("booth_keys", 92, 88, 84)
    m = core.Mesh()
    kit.pipe(m, keys, [(0, 0, .0065), (0, 0, -.0065)], .0013, 8)
    for z in (-.0045, -.0015, .0015, .0045):                             # its coils
        kit.turned(m, keys, (0, 0, z), (0, 0, 1), [(.0010, -.0011), (.0021, 0), (.0010, .0011)], 8)
    return m


# ---------------------------------------------------------------- blocks, cones

def bollard():
    """map_obj 21, 36 x 12 px: a pale top, a grey face, a dark foot. A low concrete barrier with a waisted section."""
    c, dark, pale = colour("prop_concrete", 128, 118, 110), colour("prop_concrete_dark", 70, 60, 64), colour("prop_concrete_light", 158, 164, 148)
    steel = colour("prop_steel_dark", 44, 48, 48)
    m = core.Mesh()
    hx, hz = .28125, .09375
    section = kit.soft([(-hz, 0), (hz, 0), (hz, .062), (.054, .128), (.044, .30), (-.044, .30), (-.054, .128), (-hz, .062)], (.006, .006, .012, .03, .012, .012, .03, .012), 3)
    kit.plate(m, c, section, -hx + .012, hx - .012, .010, X_SIDE)
    kit.plate(m, dark, kit.soft([(-hz - .001, -.0), (hz + .001, 0), (hz + .001, .040), (-hz - .001, .040)], .005), -hx, hx, .006, X_SIDE)
    kit.plate(m, pale, kit.soft([(-.049, .286), (.049, .286), (.049, .306), (.040, .315), (-.040, .315), (-.049, .306)], .004), -hx + .006, hx - .006, .005, X_SIDE)
    for s in (-1, 1):
        for x in (-.16, 0, .16):                                         # drain mouths in the foot
            kit.plate(m, steel, rect(x - .03, .006, x + .03, .026, .008), s * hz - .004, s * hz + .0025, .001, Z_SIDE)
    for x in (-.17, .17):
        kit.pipe(m, steel, [(x - .02, .31, 0), (x - .018, .33, 0), (x, .338, 0), (x + .018, .33, 0), (x + .02, .31, 0)], .0045, 6, up=(0, 0, 1))
    return m


def cone():
    """map_obj 28..31: an orange cone with a pale sleeve on a square foot."""
    o, dark, white = colour("prop_cone", 224, 92, 34), colour("prop_cone_dark", 120, 46, 18), colour("prop_white", 214, 212, 206)
    m = core.Mesh()
    kit.plate(m, dark, rect(-.092, -.092, .092, .092, .026), 0, .010, .003, kit.PLAN)
    kit.plate(m, o, rect(-.088, -.088, .088, .088, .026), .008, .022, .005, kit.PLAN)
    r = lambda y: .064 + (.017 - .064) * (y - .02) / (.24 - .02)
    kit.turned(m, o, (0, 0, 0), (0, 1, 0), [(.074, .02), (.069, .027), (r(.034), .034), (r(.24), .24), (.013, .245), (.011, .244), (.009, .22), (0, .22)], 20)
    for a, b in ((.085, .135), (.165, .195)):
        kit.turned(m, white, (0, 0, 0), (0, 1, 0), [(r(a) - .001, a), (r(a) + .0016, a + .001), (r(b) + .0016, b - .001), (r(b) - .001, b)], 20)
    return m


def cone_down():
    m = cone()
    lean = math.degrees(math.atan2(.092 - .017, .245))
    m = kit.moved(m, kit.rotation((1, 0, 0), 90 - lean))
    return kit.stand(m, y0=0)


def roadblock():
    """map_obj 76..83: a red and white board on two white trestles."""
    red, white, dark = colour("prop_red", 200, 8, 8), colour("prop_white", 214, 212, 206), colour("prop_steel_dark", 44, 48, 48)
    amber = colour("prop_lamp_amber", 246, 150, 30)
    m = core.Mesh()
    hx, y0, y1, w = .25, .205, .292, .085
    kit.box(m, white, (-hx + .003, hx - .003), (y0 + .002, y1 - .002), (-.011, .011), .003)
    lean = .05                                                            # slanted stripes, cut to the board
    x = -hx - lean
    k = 0
    while x < hx:
        if k % 2 == 0:
            q = [(x, y0), (x + w * .72, y0), (x + w * .72 + lean, y1), (x + lean, y1)]
            q = clip(clip(np.array(q), hx, 1), -hx, -1)
            if len(q) > 2:
                kit.plate(m, red, q, -.0135, .0135, .0015, Z_SIDE)
        x += w * .72
        k += 1
    for s in (-1, 1):                                                    # the trestles
        for f in (-1, 1):
            a, b = np.array([s * .185, .30, f * .012]), np.array([s * .205, .012, f * .118])
            core.sweep(m, white, np.array([a, b]), (1, 0, 0), core.rrect(.013, .007, .003, 1))
            kit.box(m, dark, (s * .205 - .018, s * .205 + .018), (0, .014), (f * .118 - .014, f * .118 + .014), .004)
        core.sweep(m, white, np.array([(s * .1985, .11, -.084), (s * .1985, .11, .084)]), (1, 0, 0), core.rrect(.009, .007, .002, 1))
        kit.rod(m, dark, (s * .186, .248, -.018), (s * .186, .248, .018), .008, 8)
        kit.turned(m, dark, (s * .186, .296, 0), (0, 1, 0), [(0, 0), (.016, 0), (.016, .008), (0, .008)], 12)
        kit.turned(m, amber, (s * .186, .302, 0), (0, 1, 0), [(.014, 0), (.016, .006), (.0145, .015), (.008, .021), (0, .022)], 12, 60)
    core.sweep(m, white, np.array([(-.198, .11, 0), (.198, .11, 0)]), (0, 1, 0), core.rrect(.007, .009, .002, 1))
    return m


def clip(q, x, side):
    """The part of an outline on one side of a vertical line."""
    out = []
    for i in range(len(q)):
        a, b = q[i], q[(i + 1) % len(q)]
        ina, inb = (x - a[0]) * side >= 0, (x - b[0]) * side >= 0
        if ina:
            out.append(a)
        if ina != inb:
            t = (x - a[0]) / (b[0] - a[0])
            out.append(a + (b - a) * t)
    return np.array(out)


# ---------------------------------------------------------------- the traffic light (code_obj1 548..551)

LENS_Y, LENS_X, LENS_R = .0625, .09375, .036


def traffic_light():
    """The housing: three hooded lenses in a row low on the front (the game hangs the lit one, obj_255, there)."""
    body, panel, dark = colour("traffic_body", 34, 60, 74), colour("traffic_panel", 52, 92, 114), colour("traffic_dark", 14, 18, 22)
    steel = colour("traffic_steel_dark", 74, 84, 90)
    lens = (colour("traffic_lens_red", 92, 14, 10), colour("traffic_lens_amber", 104, 56, 8), colour("traffic_lens_green", 14, 74, 22))
    m = core.Mesh()
    kit.plate(m, dark, rect(-.172, 0, .172, .30, .03), -.030, -.018, .004, Z_SIDE)                    # the back board
    kit.plate(m, steel, rect(-.1779, .0 - .0, .1779, .306, .034), -.024, -.021, .001, Z_SIDE)
    kit.box(m, body, (-.156, .156), (.012, .288), (-.078, .062), .016)
    kit.box(m, dark, (-.146, .146), (.018, .108), (-.0835, -.05), .012)
    kit.box(m, panel, (-.128, .128), (.128, .272), (-.086, -.05), .012)
    for k in range(4):
        kit.box(m, dark, (-.1, .1), (.150 + k * .028, .160 + k * .028), (-.0885, -.07), .003, n=1)
    for x in (-.112, .112):
        for y in (.142, .258):
            kit.rod(m, steel, (x, y, -.084), (x, y, -.0895), .007, 8)
    for i, x in enumerate((-LENS_X, 0, LENS_X)):
        c = (x, LENS_Y, 0)
        kit.turned(m, body, c, (0, 0, -1), [(LENS_R + .001, .078), (LENS_R + .001, .092), (LENS_R + .006, .092), (LENS_R + .009, .086), (LENS_R + .009, .076)], 20)
        kit.turned(m, lens[i], c, (0, 0, -1), [(LENS_R + .002, .080), (LENS_R * .7, .0855), (0, .088)], 20, 70)
        a = np.radians(np.linspace(-20, 200, 13))                         # the hood: a cut tube, longest at the top
        r0, r1 = LENS_R + .003, LENS_R + .0075
        reach = .088 + .048 * (.5 + .5 * np.sin(a)) ** .8
        ring = lambda r, z: np.stack([x + np.cos(a) * r, LENS_Y + np.sin(a) * r, np.broadcast_to(-z, a.shape)], 1)
        shell = np.array([ring(r1, .08), ring(r1, reach), ring(r0, reach), ring(r0, .08)])
        m.grid(dark, shell, flip=False, crease=())
    kit.box(m, steel, (-.055, .055), (.284, .302), (-.045, .045), .005)                              # the hanger
    kit.rod(m, steel, (0, .298, 0), (0, .3205, 0), .022, 14)
    kit.box(m, dark, (-.07, .07), (.07, .23), (.058, .090), .008)
    return m


def traffic_lamp():
    """The one lit lens: its colour and glow come from the sprite the game shows."""
    lamp = colour("traffic_lamp", 255, 116, 36)
    m = core.Mesh()
    kit.turned(m, lamp, (0, LENS_Y, 0), (0, 0, -1), [(LENS_R + .0015, -.002), (LENS_R * .8, .004), (LENS_R * .4, .007), (0, .008)], 20, 70)
    return m


# ---------------------------------------------------------------- the car crusher (code_obj1 268, 269)

def crusher_colours():
    return (colour("prop_press", 32, 66, 64), colour("prop_press_dark", 14, 26, 28), colour("prop_press_light", 62, 98, 92),
            colour("prop_rail", 146, 112, 112), colour("prop_hazard", 206, 168, 62), colour("prop_steel", 112, 124, 122))


def crusher_ram():
    """The ram: two pink rails either side of the piston, a broad foot at the back (+z) with its yellow wedge."""
    body, dark, light, rail, hazard, steel = crusher_colours()
    m = core.Mesh()
    P = lambda px, row: ((px - 32) / 64.0, (row - 28) / 64.0 + .0)
    def plan(mat, pts, y0, y1, r=.01, b=.012):
        kit.plate(m, mat, kit.soft([P(*q) for q in pts], r), y0, y1, b, kit.PLAN)
    plan(dark, [(14, 1), (50, 1), (50, 32), (51, 41), (62, 43), (64, 48), (64, 56), (0, 56), (0, 48), (2, 43), (13, 41), (14, 32)], 0, .09, .02)
    plan(body, [(15, 1), (49, 1), (49, 42), (15, 42)], .08, .30)
    plan(body, [(1.5, 45), (62.5, 45), (62.5, 55), (1.5, 55)], .08, .26, .03, .02)
    plan(body, [(13, 38), (51, 38), (51, 55), (13, 55)], .2, .42, .03, .025)
    for x in (18, 46):
        plan(dark, [(x - 3, .5), (x + 3, .5), (x + 3, 30), (x - 3, 30)], .28, .335, .004, .006)
        plan(rail, [(x - 1.8, 0), (x + 1.8, 0), (x + 1.8, 28), (x - 1.8, 28)], .32, .375, .004, .008)
        plan(light, [(x - 4, 28), (x + 4, 28), (x + 4, 39), (x - 4, 39)], .28, .44, .02, .015)
        px, pz = P(x, 47)
        kit.turned(m, light, (px, .40, pz), (0, 1, 0), [(0, 0), (.045, 0), (.045, .05), (.036, .06), (0, .06)], 16)
        kit.turned(m, dark, (px, .455, pz), (0, 1, 0), [(0, 0), (.02, 0), (.02, .012), (0, .012)], 6)
    zf, zb = P(0, 0)[1], P(0, 44)[1]                                       # the piston: rod, cylinder, collar
    kit.rod(m, steel, (0, .33, zf + .004), (0, .33, zb), .058, 22, bevel=.006)
    kit.rod(m, body, (0, .33, P(0, 13)[1]), (0, .33, zb), .092, 24, bevel=.012)
    for row in (15, 24, 33):
        kit.rod(m, dark, (0, .33, P(0, row)[1]), (0, .33, P(0, row + 2.4)[1]), .102, 24, bevel=.006)
    kit.box(m, light, (-.10, .10), (.05, .47), (P(0, 2)[1] - .03, P(0, 2)[1] + .012), .012)            # the pressing head
    kit.box(m, dark, (-.21, .21), (.03, .30), (-.4375, -.405), .008)
    # the yellow wedge on the back
    kit.plate(m, hazard, kit.soft([P(24.5, 41), P(39.5, 41), P(36, 45.4), P(28, 45.4)], .004), .41, .428, .004, kit.PLAN)
    kit.plate(m, dark, rect(-.17, .10, .17, .245, .01), .4325, .4405, .002, Z_SIDE)
    for k in range(5):
        kit.plate(m, hazard, np.array([(-.165 + k * .066, .108), (-.13 + k * .066, .108), (-.105 + k * .066, .237), (-.14 + k * .066, .237)]), .434, .4425, .001, Z_SIDE)
    for x in (-.4, -.27, .27, .4):
        kit.turned(m, steel, (x, .255, P(0, 50)[1]), (0, 1, 0), [(0, 0), (.016, 0), (.016, .012), (0, .012)], 6)
    return m


def crusher_base():
    """The housing behind a ram: an arched back, a ribbed spine down the middle with rows of yellow marks."""
    body, dark, light, rail, hazard, steel = crusher_colours()
    m = core.Mesh()
    P = lambda px, row: ((px - 21) / 64.0, (row - 23) / 64.0)
    def plan(mat, pts, y0, y1, r=.01, b=.012):
        kit.plate(m, mat, kit.soft([P(*q) for q in pts], r, 4), y0, y1, b, kit.PLAN)
    plan(dark, [(8, 0), (34, 0), (34, 4), (42, 10), (42, 33), (29, 33), (29, 46), (13, 46), (13, 33), (0, 33), (0, 10), (8, 4)], 0, .06, (.01, .01, .03, .08, .01, .01, .01, .01, .01, .01, .08, .03))
    plan(body, [(8.6, 1), (33.4, 1), (33.4, 4.6), (41, 11), (41, 32), (1, 32), (1, 11), (8.6, 4.6)], .05, .30, (.01, .01, .03, .08, .02, .02, .08, .03), .025)
    plan(body, [(14, 30), (28, 30), (28, 45), (14, 45)], .05, .28, .012, .016)
    for a, b in ((2.6, 12), (30, 39.4)):
        plan(light, [(a, 13), (b, 13), (b, 24), (a, 24)], .29, .325, .025, .012)
        for r in (15.4, 18, 20.6):
            plan(dark, [(a + 1.4, r), (b - 1.4, r), (b - 1.4, r + 1), (a + 1.4, r + 1)], .318, .331, .003, .002)
        plan(dark, [(a, 26.6), (b, 26.6), (b, 28), (a, 28)], .295, .306, .003, .003)
    kit.rod(m, body, (0, .27, P(0, 9.5)[1]), (0, .27, P(0, 44)[1]), .118, 26, bevel=.02)                 # the spine: the arch in the art
    for row in (12, 24):
        kit.rod(m, dark, (0, .27, P(0, row)[1]), (0, .27, P(0, row + 2)[1]), .126, 26, bevel=.006)
    kit.rod(m, steel, (0, .27, P(0, 45.8)[1]), (0, .27, P(0, 43)[1]), .07, 20, bevel=.006)
    kit.turned(m, light, (0, .38, P(0, 18)[1]), (0, 1, 0), [(0, 0), (.05, 0), (.05, .02), (.035, .036), (0, .04)], 20)
    kit.box(m, dark, (-.066, .066), (.36, .392), (P(0, 27)[1], P(0, 42)[1]), .008)
    for row in (29.6, 34.6, 39):
        for x in (-.042, -.014, .014, .042):
            kit.box(m, hazard, (x - .009, x + .009), (.385, .397), (P(0, row - .7)[1], P(0, row + .7)[1]), .002, n=1)
    for s in (-1, 1):                                                       # the thin guide bars of the art
        kit.box(m, steel, (s * .3125, s * .328), (0, .045), (P(0, 28)[1], P(0, 46)[1]), .004)
    return m


# ---------------------------------------------------------------- the crane's mast

def crane_mast():
    """One cell of lattice tower on its casting; the arm above stays the game's art."""
    y, yd = colour("crane_yellow", 214, 140, 14), colour("crane_yellow_dark", 142, 84, 8)
    steel, dark, base = colour("crane_steel_dark", 84, 88, 80), colour("crane_dark", 30, 32, 28), colour("crane_base", 34, 48, 46)
    m = core.Mesh()
    h = .34
    kit.plate(m, base, rect(-.46, -.46, .46, .46, .05), 0, .05, .012, kit.PLAN)
    kit.plate(m, dark, rect(-.40, -.40, .40, .40, .04), .045, .075, .010, kit.PLAN)
    for sx in (-1, 1):
        for sz in (-1, 1):
            kit.box(m, base, (sx * h - .07, sx * h + .07), (.07, .105), (sz * h - .07, sz * h + .07), .012)
            kit.box(m, y, (sx * h - .034, sx * h + .034), (.09, .90), (sz * h - .034, sz * h + .034), .008)
            for dx, dz in ((-.05, -.05), (.05, -.05), (-.05, .05), (.05, .05)):
                kit.turned(m, steel, (sx * h + dx, .103, sz * h + dz), (0, 1, 0), [(0, 0), (.012, 0), (.012, .014), (0, .014)], 6)
    for level in (.12, .49, .86):
        for s in (-1, 1):
            kit.box(m, y, (-h, h), (level - .02, level + .02), (s * h - .018, s * h + .018), .005)
            kit.box(m, y, (s * h - .018, s * h + .018), (level - .02, level + .02), (-h, h), .005)
    for a, b in ((.14, .47), (.51, .84)):
        for s in (-1, 1):
            for f in (-1, 1):
                kit.rod(m, yd, (-h * f, a, s * h), (h * f, b, s * h), .013, 8)
                kit.rod(m, yd, (s * h, a, -h * f), (s * h, b, h * f), .013, 8)
            kit.turned(m, steel, (0, (a + b) / 2, s * (h + .012)), (0, 0, s), [(0, -.02), (.03, -.02), (.03, .004), (0, .004)], 12)
            kit.turned(m, steel, (s * (h + .012), (a + b) / 2, 0), (s, 0, 0), [(0, -.02), (.03, -.02), (.03, .004), (0, .004)], 12)
    kit.rod(m, steel, (0, .07, 0), (0, .90, 0), .10, 18, bevel=.01)                                     # the pipes seen through the turntable
    for x, z in ((.17, 0), (-.17, 0), (0, .17)):
        kit.rod(m, dark, (x, .07, z), (x, .90, z), .035, 10)
    kit.turned(m, dark, (0, .5, 0), (0, 1, 0), [(.1, -.02), (.112, -.018), (.112, .018), (.1, .02)], 18)
    for x in (.10, .20):                                                    # a ladder up the front
        kit.rod(m, steel, (x, .07, -h - .045), (x, .92, -h - .045), .009, 6)
    for k in range(9):
        kit.rod(m, steel, (.10, .13 + k * .09, -h - .045), (.20, .13 + k * .09, -h - .045), .007, 6)
    kit.plate(m, yd, rect(-.44, -.44, .44, .44, .05), .895, .925, .008, kit.PLAN)
    kit.plate(m, dark, rect(-.41, -.41, .41, .41, .05), .92, .94, .006, kit.PLAN)
    kit.turned(m, steel, (0, .93, 0), (0, 1, 0), [(0, 0), (.32, 0), (.33, .008), (.33, .03), (.31, .04), (0, .04)], 32)
    return m


MODELS = {"obj_0": phone, "obj_400": phone_headset, "obj_401": lambda: kit.moved(receiver(), shift=HOOK), "obj_402": cord_link, "obj_2": bollard, "obj_3": cone, "obj_53": cone_down, "obj_21": roadblock, "obj_137": crane_mast,
          "obj_142": crusher_ram, "obj_150": crusher_base, "obj_170": traffic_light, "obj_255": traffic_lamp}
