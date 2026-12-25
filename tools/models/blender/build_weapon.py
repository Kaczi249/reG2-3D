# Builds the weapon models the 3D view puts in the hands of armed pedestrians (NPCs and the player):
#
#   blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_weapon.py [-- out_dir]
#
#   wpn_<n>.glb   the hand weapon of game `weapon_type` n (Source/enums.hpp):
#     0 pistol           1 smg (compact machine pistol)   2 rocket launcher   3 shocker
#     4 molotov          5 grenade                        6 shotgun           7 electro baton
#     8 flamethrower     9 silenced smg                  10 dual pistol
#
# Every weapon is authored in the pedestrian rig's rest-pose coordinates (the same frame the GLB of
# tools/models/blender/build_ped.py uses: x lateral with the ped's left on +x, y up, the front on -z) and the shapes follow
# the game's own weapon icons — the HUD art at user_085..user_095 of the sprite atlas: the SMG's magazine stands in
# front of the trigger guard, the shotgun has a pump fore-end and a wooden stock, the rocket launcher is a tube with
# a scope on top, the flamethrower a belly tank under its vented shroud and a gas pipe on the top rail, the
# shocker has a live coil, the silenced SMG
# a long can, the baton is a short rod.
#
# The right hand bone `Hand.R` rests at (-0.062, 0.1799, 0) and the fist the ped rig builds hangs from y = 0.150 to
# 0.180, so the grip sits in that fist and the barrel points down along the hanging arm (-y): the renderer draws the
# weapon with the hand bone's own skinning matrix (`uAttachMatrix`), so when the arm comes up to the aim the barrel
# swings forward with it — at the aim pose the ped faces -z, which is exactly where the barrel points once the arm is
# raised. The gun's own top (its sights) is -z, so it comes up facing the sky, and its magazine or pump (+z) ends
# up underneath.
#
# The two-handed weapons (`wpn_1`, `wpn_2`, `wpn_6`, `wpn_8`, `wpn_9`, `wpn_10`) all carry the part the left hand
# holds — magazine, pump, fore grip — at the same place, SUPPORT below, because the renderer holds every one of them
# with the same solved pair of arm poses (models3d_draw.cpp kTwoHandCarry / kTwoHandAim).
#
# A weapon is seen at arm's length on a body of ~200 px: the silhouette is what has to read, and the triangle budget
# is spent on it. Turn 452: a chamfer is now an octagonal cross-section (the 4 long edges of a block, 28 tris) instead
# of a fully rounded box (56 tris with 8 sub-millimetre corner triangles), tiny parts (trigger, guard, grip, pins) are
# plain boxes, thin tubes are 8-sided, every tube says explicitly whether its ends are capped (a tube entering a body
# is not), the coils are one wavy tube instead of stacked rings, the pin ring is one oval, and the three duplicate
# SMG magazines are a shared helper. Each weapon stays under BUDGET tris (finish() checks).
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
out_dir = args[0] if args else os.path.join(
    os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))), "assets", "models",
    "weapons")
os.makedirs(out_dir, exist_ok=True)

# The triangle budget of one weapon model (the NPC stands 1-3 cells away, a weapon is 4-10 cm on screen).
# Turn 738: 700 -> 900 — every tube is a closed solid with crease-split rings, the profile plates are closed slabs
# and the models gained the detail the review asked for (a profiled fore grip, the launcher's nozzle and clamps).
# Turn 831: 900 -> 2400 — the boxy brushes give way to rounded sections and bevels (a slide with a rounded crown,
# a receiver with a 2-step fillet, pins, serrations, ports): 11 weapon models, ~20 k triangles for the whole arsenal
# against 633 k the game already draws (the peds, cars and the map).
BUDGET = 2400

# The right fist in the ped rest pose (Hand.R is at x -0.062, y 0.1799): the grip of every weapon is centred here.
HX = -0.062
HY = 0.164
HZ = 0.0
# The bore rides on top of the hand rather than through it: the slide, the receiver and the barrel are above -z.
BZ = HZ - 0.0060
# Where the left hand holds a two-handed weapon, in the design space the weapons are drawn in: 5.8 cm down the
# barrel from the fist and a little under the bore (4.2 cm once SCALE is applied, the point models3d_draw.cpp solves
# the left arm for and tools/models/pedpose.py checks).
SUPPORT = (HX + 0.0060, HY - 0.0580, HZ + 0.0080)
# The HUD icons are drawn oversized, and a weapon read off them at their own mm/px came out life-size for a man
# 4.2 m tall: the pistol was 28 cm long with a 6 cm slide and the SMG 55 cm by 45 cm, all of it a third bigger than
# the ped's own hand. Every model is built below in that icon design space (the coordinates are the icon's pixels and
# are what the outlines were read at) and the mesh that leaves the builder is scaled by this about the fist, so the
# grip stays in the hand and the barrel shrinks with everything else: 20 cm pistol, 39 cm SMG, 14 cm grenade.
# SUPPORT scales with it — SUPPORT_POSED is where the left palm has to be, and models3d_draw.cpp
# (kTwoHandCarry/kTwoHandAim, the left arm's four numbers) and pedpose.py are solved to that point.
SCALE = 0.72


def posed(p):
    """A point of the design space (every coordinate in this file) after SCALE, in the ped's rest frame."""
    return (HX + (p[0] - HX) * SCALE, HY + (p[1] - HY) * SCALE, HZ + (p[2] - HZ) * SCALE)


SUPPORT_POSED = posed(SUPPORT)
# The lift every ped model carries (tools/models/blender/build_ped.py, the spec's ground_lift): the weapon shares it.
PED_LIFT = 0.0196
SUPPORT_POSED_LIFTED = (SUPPORT_POSED[0], SUPPORT_POSED[1] + PED_LIFT, SUPPORT_POSED[2])

BASE_COLOUR = {
    "wpn_metal": (0.320, 0.340, 0.370),      # bright steel: barrels, bolts, levers
    "wpn_blued": (0.110, 0.120, 0.145),      # blued steel: slides, receivers (bright enough to read under the GTA2 camera)
    "wpn_dark": (0.026, 0.027, 0.030),       # black polymer, sights, bores
    "wpn_grip": (0.055, 0.048, 0.040),       # the dark checkered grip
    "wpn_wood": (0.255, 0.155, 0.070),       # wooden stock and pump handle
    "wpn_brass": (0.520, 0.400, 0.140),      # shell cases, caps, ferrules
    "wpn_bottle": (0.100, 0.215, 0.098),     # green glass
    "wpn_rag": (0.700, 0.680, 0.600),        # the rag in the bottle's neck
    "wpn_flame": (0.960, 0.540, 0.110),      # the lit rag / the pilot flame
    "wpn_coil": (0.620, 0.740, 0.960),       # the shocker's live coil
    "wpn_grenade": (0.100, 0.120, 0.076),    # olive drab
    "wpn_tank": (0.140, 0.165, 0.120),       # the flamethrower's fuel tanks and the launcher tube
    "wpn_hose": (0.042, 0.042, 0.045),       # rubber hose
    "wpn_label": (0.560, 0.500, 0.340),      # the molotov's paper label (a light band on the dark bottle)
    "wpn_orange": (0.760, 0.440, 0.110),     # the car smg pickup (weapon_type 18): the smg in the car-weapon brass
    "wpn_orange_light": (0.900, 0.620, 0.220),
    # The hand weapons' street pickups (turn 743): the original code_obj1 pickup icons are green whatever the gun
    # is, so the whole pickup is painted in four shades of that green (PickupGreen picks one per material by its
    # brightness) — the gun in the hand keeps its own materials.
    "pck_g_dark": (0.055, 0.140, 0.055),
    "pck_g_mid": (0.130, 0.330, 0.115),
    "pck_g_light": (0.300, 0.560, 0.215),
    "pck_g_bright": (0.520, 0.800, 0.350),
}
ROUGHNESS = {"wpn_metal": 0.36, "wpn_blued": 0.30, "wpn_dark": 0.55, "wpn_grip": 0.78, "wpn_wood": 0.62,
             "wpn_brass": 0.30, "wpn_bottle": 0.14, "wpn_rag": 0.90, "wpn_flame": 0.85, "wpn_coil": 0.25,
             "wpn_grenade": 0.62, "wpn_tank": 0.50, "wpn_hose": 0.85, "wpn_label": 0.80, "wpn_orange": 0.34,
             "wpn_orange_light": 0.30, "pck_g_dark": 0.55, "pck_g_mid": 0.48, "pck_g_light": 0.42,
             "pck_g_bright": 0.40}
METALLIC = {"wpn_metal": 0.70, "wpn_blued": 0.72, "wpn_dark": 0.25, "wpn_grip": 0.0, "wpn_wood": 0.0,
            "wpn_brass": 0.85, "wpn_bottle": 0.05, "wpn_rag": 0.0, "wpn_flame": 0.0, "wpn_coil": 0.55,
            "wpn_grenade": 0.12, "wpn_tank": 0.35, "wpn_hose": 0.0, "wpn_label": 0.0, "wpn_orange": 0.70,
            "wpn_orange_light": 0.75, "pck_g_dark": 0.15, "pck_g_mid": 0.28, "pck_g_light": 0.45,
            "pck_g_bright": 0.55}


# A fixed lift of every design z while a model is built: the flamethrower's icon rows sit the whole gun 21 mm too
# low (the grip reached through the thumb while the fingers closed on air), and the lift is applied where the
# coordinates are read, so the outline constants, DIM8 and the builder's own positions are in the same space.
DESIGN_Z = 0.0


def to_blender(p):
    """glTF/ped-rest space (x lateral, y up, z depth) -> Blender (Z up, -Y forward)."""
    return Vector((p[0], -(p[2] + DESIGN_Z), p[1]))


def add_face(verts, material, outward, smooth=False):
    """One face, wound so its normal points along `outward` (game axes)."""
    f = bm.faces.new(verts)
    f.material_index = material
    f.smooth = smooth
    f.normal_update()
    if f.normal.dot(to_blender(outward)) < 0.0:
        f.normal_flip()
    return f


# ---- what the triangle budget is spent on, counted per kind of geometry ------------------------------------------
PARTS = {}
_KIND = [None]


def _faces_tris():
    return sum(len(f.verts) - 2 for f in bm.faces)


def part(kind):
    """Decorator: books the triangles the wrapped helper adds to PARTS[kind]. The outermost helper of a call wins
    (slab builds its box through plain_box and books it as slab; coil builds through tube and books it as coil), so
    the parts of one gun add up to its triangles."""
    def wrap(fn):
        def inner(*args, **kwargs):
            top = _KIND[0] is None
            if top:
                _KIND[0] = kind
            before = _faces_tris()
            try:
                return fn(*args, **kwargs)
            finally:
                if top:
                    PARTS[kind] = PARTS.get(kind, 0) + (_faces_tris() - before)
                    _KIND[0] = None
        inner.__name__ = fn.__name__
        inner.__doc__ = fn.__doc__
        return inner
    return wrap


@part("box")
def plain_box(x0, x1, y0, y1, z0, z1, material, smooth=False):
    """A sharp box, 12 tris: the small parts that never read as anything but a box at arm's length."""
    corners = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
               (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    v = [bm.verts.new(to_blender(c)) for c in corners]
    quads = ((1, 2, 6, 5, (1, 0, 0)), (0, 4, 7, 3, (-1, 0, 0)), (3, 7, 6, 2, (0, 1, 0)),
             (0, 1, 5, 4, (0, -1, 0)), (4, 5, 6, 7, (0, 0, 1)), (0, 3, 2, 1, (0, 0, -1)))
    for a, b, c, d, outward in quads:
        add_face([v[a], v[b], v[c], v[d]], material, Vector(outward), smooth)


def _rrect(hx, hz, r, segs):
    """A rounded rectangle section in the x/z plane around (0, 0): four corner arcs of radius r sampled with `segs`
    steps, counter-clockwise from the bottom-right corner. segs=1 is a plain octagon (the old chamfer)."""
    r = max(0.0, min(r, hx * 0.98, hz * 0.98))
    pts = []
    for sx, sz, a0 in ((1.0, -1.0, -90.0), (1.0, 1.0, 0.0), (-1.0, 1.0, 90.0), (-1.0, -1.0, 180.0)):
        ox, oz = sx * (hx - r), sz * (hz - r)
        for i in range(segs + 1):
            a = math.radians(a0 + 90.0 * i / segs)
            pts.append((ox + r * math.cos(a), oz + r * math.sin(a)))
    return pts


@part("slab")
def slab(x0, x1, y0, y1, z0, z1, material, chamfer=0.0, smooth=False, round_r=0.0, segs=2, end=0.0):
    """An axis-aligned block along the barrel (y). With `chamfer` its four long edges are cut and the cross-section is
    an octagon (28 tris, the bevel that catches the light along a slide or a receiver); without, a plain box (12).
    The old full chamfer rounded all twelve edges and spent 56 tris — 28 of them in sub-millimetre corner triangles
    nobody can see on a body 200 px tall.

    Turn 831: `round_r` builds the section as a rounded rectangle with `segs` steps per corner (the corner arcs
    shade smooth, the flats stay crisp — the fillet of a machined slide instead of a cut octagon) and `end` bevels
    the two end faces by `end` (the cap is pulled in and the block tapers into it)."""
    cx, cy, cz = (x0 + x1) * 0.5, (y0 + y1) * 0.5, (z0 + z1) * 0.5
    hx, hy, hz = (x1 - x0) * 0.5, (y1 - y0) * 0.5, (z1 - z0) * 0.5
    if round_r > 0.0:
        # the corner radius and the end bevel both stay under a third of the section: a thin detail (a 0.6 mm flank
        # plate) gets small chamfers, never a collapsed or inverted section (the ear-clip caps of a collapsed
        # section are zero-area slivers)
        r = min(round_r, hx * 0.35, hz * 0.35)
        q = min(end, hy * 0.6, hx * 0.35, hz * 0.35)
        if q > 1e-6:
            ys, ins = [y0, y0 + q, y1 - q, y1], [q, 0.0, 0.0, q]
        else:
            ys, ins = [y0, y1], [0.0, 0.0]
        secs = [_rrect(hx - k, hz - k, r, segs) for k in ins]
        rings = [[bm.verts.new(to_blender((cx + dx, yy, cz + dz))) for dx, dz in sec] for yy, sec in zip(ys, secs)]
        n = len(secs[0])
        for k in range(len(rings) - 1):
            a, sa = rings[k], secs[k]
            b, sb = rings[k + 1], secs[k + 1]
            for i in range(n):
                j = (i + 1) % n
                out = Vector((sa[i][0] + sa[j][0] + sb[i][0] + sb[j][0], 0.0, sa[i][1] + sa[j][1] + sb[i][1] + sb[j][1]))
                out.y = 4.0 * (0.5 * (ys[k] + ys[k + 1]) - cy)
                arc = smooth or (i % (segs + 1)) != segs
                add_face([a[i], a[j], b[j], b[i]], material, out, arc)
        add_face(list(reversed(rings[0])), material, Vector((0.0, -1.0, 0.0)), False)
        add_face(list(rings[-1]), material, Vector((0.0, 1.0, 0.0)), False)
        return
    r = min(chamfer, hx * 0.7, hz * 0.7)
    if r <= 1e-5:
        plain_box(x0, x1, y0, y1, z0, z1, material, smooth)
        return
    # Octagonal section in x/z, swept along y: 8 vertices at each end.
    def section(y):
        return [(cx + sx * hx, y, cz + sz * (hz - r)) for sx, sz in ((-1, -1), (1, -1))] + \
               [(cx + sx * (hx - r), y, cz + sz * hz) for sx, sz in ((1, -1), (1, 1))] + \
               [(cx + sx * hx, y, cz + sz * (hz - r)) for sx, sz in ((1, 1), (-1, 1))] + \
               [(cx + sx * (hx - r), y, cz + sz * hz) for sx, sz in ((-1, 1), (-1, -1))]
    a = [bm.verts.new(to_blender(p)) for p in section(y0)]
    b = [bm.verts.new(to_blender(p)) for p in section(y1)]
    # Outward direction of facet i of the octagon, corners (-1,-1) -> (1,-1) -> (1,1) -> (-1,1) counter-clockwise in
    # x/z: 0 flat -z, 1 chamfer (+x,-z), 2 flat +x, 3 chamfer (+x,+z), 4 flat +z, 5 chamfer (-x,+z), 6 flat -x, 7
    # chamfer (-x,-z).
    dirs = [(0, -1), (1, -1), (1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0), (-1, -1)]
    for i in range(8):
        j = (i + 1) % 8
        add_face([a[i], a[j], b[j], b[i]], material, Vector((dirs[i][0] + dirs[j][0], 0.0, dirs[i][1] + dirs[j][1])),
                 smooth)
    add_face(list(reversed(a)), material, Vector((0.0, -1.0, 0.0)), False)
    add_face(list(b), material, Vector((0.0, 1.0, 0.0)), False)


@part("bevel_box")
def bevel_box(x0, x1, y0, y1, z0, z1, material, c=0.0008, smooth=False):
    """A block with every edge cut by `c`: the 4 long edges are chamfered and both end faces pulled in (four
    octagonal rings, 60 tris) — the small solid (a sight block, a clamp, a plate) that reads as a machined part
    instead of a brick."""
    slab(x0, x1, y0, y1, z0, z1, material, smooth=smooth, round_r=c, segs=1, end=c)



@part("tube")
def tube(stations, material, sides=8, cap=(True, True), smooth=True):
    """A tube along the barrel's own axis (-y). A station is (y, rx, rz) — an ellipse across x and z — or
    (y, rx, rz, cx, cz) to offset that ring's centre (a stock that drops at the butt, a tube hung under the bore).
    Both ends are capped by default: every tube is a closed solid (edges_used_once == 0 in modelsheet's analyse),
    so a pickup seen from any side has no holes. A ring where the profile turns sharper than 35 degrees (a collar,
    a rib, the base of a bottle) gets its own copy of the vertex ring on each side, so the smooth shading breaks at
    the step instead of ballooning across it; around the circumference the faces stay smooth."""
    rings = []
    for station in stations:
        y, rx, rz = station[0], station[1], station[2]
        cx = station[3] if len(station) > 3 else HX
        cz = station[4] if len(station) > 4 else HZ
        rings.append((y, rx, rz, cx, cz))

    def loop(st):
        y, rx, rz, cx, cz = st
        return [bm.verts.new(to_blender((cx + rx * math.cos(2.0 * math.pi * i / sides), y,
                                         cz + rz * math.sin(2.0 * math.pi * i / sides)))) for i in range(sides)]

    def slope(a, b):
        return b[0] - a[0], 0.5 * ((b[1] + b[2]) - (a[1] + a[2]))

    crease = math.radians(35.0)
    start_loops, end_loops = [], []
    for k, st in enumerate(rings):
        split = False
        if 0 < k < len(rings) - 1:
            dy0, dr0 = slope(rings[k - 1], st)
            dy1, dr1 = slope(st, rings[k + 1])
            l0, l1 = math.hypot(dy0, dr0) or 1.0, math.hypot(dy1, dr1) or 1.0
            split = (dy0 * dy1 + dr0 * dr1) / (l0 * l1) < math.cos(crease)
        if split:
            end_loops.append(loop(st))
            start_loops.append(loop(st))
        else:
            one = loop(st)
            end_loops.append(one)
            start_loops.append(one)
    for k in range(len(rings) - 1):
        a, b = start_loops[k], end_loops[k + 1]
        for i in range(sides):
            j = (i + 1) % sides
            # The outward side of a ring facet is its radial direction at the middle angle of the facet — robust
            # for a displaced or swelling station, where a face-centre-minus-centre test is not.
            am = 2.0 * math.pi * (i + 0.5) / sides
            add_face([a[i], a[j], b[j], b[i]], material, Vector((math.cos(am), 0.0, math.sin(am))), smooth)
    # The caps face away from the tube's own length: the stations run rear-to-front (decreasing y) on every gun
    # except a bottle or a scope tube that was listed the other way round.
    forward = Vector((0.0, 1.0 if rings[-1][0] < rings[0][0] else -1.0, 0.0))
    if cap[0]:
        add_face(list(reversed(end_loops[0])), material, forward, False)
    if cap[1]:
        add_face(list(start_loops[-1]), material, Vector((-forward.x, -forward.y, -forward.z)), False)


@part("coil")
def coil(y0, y1, r_core, r_peak, material, bumps=3, sides=8, cx=HX, cz=HZ, rx_scale=1.0):
    """A live coil: one corrugated tube — the radius swells and falls `bumps` times between y0 and y1 — sampled
    four times per bump so the turns come out round (two samples only hit the peaks and valleys and drew a zigzag),
    `rx_scale` squashes the section across x, and both ends are capped so the turn is a closed solid."""
    stations = []
    steps = bumps * 4
    for k in range(steps + 1):
        t = k / float(steps)
        y = y0 + (y1 - y0) * t
        r = r_core + (r_peak - r_core) * (0.5 - 0.5 * math.cos(2.0 * math.pi * bumps * t))
        stations.append((y, r * rx_scale, r, cx, cz))
    tube(stations, material, sides=sides, cap=(True, True))


@part("wedge")
def wedge(y0, y1, r0, r1, material, smooth=False):
    """A tapered block between two rectangular sections, r = (x0, x1, z0, z1) — a slide that narrows at the muzzle,
    a stock comb, a pump that swells."""
    a = [bm.verts.new(to_blender((r0[0], y0, r0[2]))), bm.verts.new(to_blender((r0[1], y0, r0[2]))),
         bm.verts.new(to_blender((r0[1], y0, r0[3]))), bm.verts.new(to_blender((r0[0], y0, r0[3])))]
    b = [bm.verts.new(to_blender((r1[0], y1, r1[2]))), bm.verts.new(to_blender((r1[1], y1, r1[2]))),
         bm.verts.new(to_blender((r1[1], y1, r1[3]))), bm.verts.new(to_blender((r1[0], y1, r1[3])))]
    add_face(a, material, Vector((0.0, -1.0, 0.0)), smooth)
    add_face(b, material, Vector((0.0, 1.0, 0.0)), smooth)
    add_face([a[0], a[1], b[1], b[0]], material, Vector((0.0, 0.0, -1.0)), smooth)
    add_face([a[2], a[3], b[3], b[2]], material, Vector((0.0, 0.0, 1.0)), smooth)
    add_face([a[0], a[3], b[3], b[0]], material, Vector((-1.0, 0.0, 0.0)), smooth)
    add_face([a[1], a[2], b[2], b[1]], material, Vector((1.0, 0.0, 0.0)), smooth)


@part("wedge_z")
def wedge_z(z0, z1, r0, r1, material, smooth=False):
    """A tapered block between two rectangular sections at z0 and z1, r = (x0, x1, y0, y1) — a magazine hanging under
    the gun that leans forward towards its base plate."""
    a = [bm.verts.new(to_blender((r0[0], r0[2], z0))), bm.verts.new(to_blender((r0[1], r0[2], z0))),
         bm.verts.new(to_blender((r0[1], r0[3], z0))), bm.verts.new(to_blender((r0[0], r0[3], z0)))]
    b = [bm.verts.new(to_blender((r1[0], r1[2], z1))), bm.verts.new(to_blender((r1[1], r1[2], z1))),
         bm.verts.new(to_blender((r1[1], r1[3], z1))), bm.verts.new(to_blender((r1[0], r1[3], z1)))]
    add_face(a, material, Vector((0.0, 0.0, -1.0)), smooth)
    add_face(b, material, Vector((0.0, 0.0, 1.0)), smooth)
    add_face([a[0], a[1], b[1], b[0]], material, Vector((0.0, -1.0, 0.0)), smooth)
    add_face([a[2], a[3], b[3], b[2]], material, Vector((0.0, 1.0, 0.0)), smooth)
    add_face([a[0], a[3], b[3], b[0]], material, Vector((-1.0, 0.0, 0.0)), smooth)
    add_face([a[1], a[2], b[2], b[1]], material, Vector((1.0, 0.0, 0.0)), smooth)


@part("prism_z")
def prism_z(levels, material, segs=2, smooth=False):
    """A loft along z of rounded-rectangle sections in the x/y plane: levels = [(z, cx, cy, hx, hy, r), ...].
    The rounded bar of a magazine (tapering towards its base plate) instead of two wedge_z / plain_box bricks."""
    rings, secs = [], []
    for z, cx, cy, hx, hy, r in levels:
        pts = _rrect(hx, hy, r, segs)
        secs.append([(cx + dx, cy + dy) for dx, dy in pts])
        rings.append([bm.verts.new(to_blender((cx + dx, cy + dy, z))) for dx, dy in pts])
    n = len(secs[0])
    cx_mid = 0.5 * (levels[0][1] + levels[-1][1])
    cy_mid = 0.5 * (levels[0][2] + levels[-1][2])
    cz_mid = 0.5 * (levels[0][0] + levels[-1][0])
    for k in range(len(rings) - 1):
        a, sa = rings[k], secs[k]
        b, sb = rings[k + 1], secs[k + 1]
        zm = 0.5 * (levels[k][0] + levels[k + 1][0])
        for i in range(n):
            j = (i + 1) % n
            out = Vector((sa[i][0] + sa[j][0] + sb[i][0] + sb[j][0] - 4.0 * cx_mid,
                          sa[i][1] + sa[j][1] + sb[i][1] + sb[j][1] - 4.0 * cy_mid, 4.0 * (zm - cz_mid)))
            arc = smooth or (i % (segs + 1)) != segs
            add_face([a[i], a[j], b[j], b[i]], material, out, arc)
    add_face(list(reversed(rings[0])), material, Vector((0.0, 0.0, -1.0 if levels[-1][0] > levels[0][0] else 1.0)), False)
    add_face(list(rings[-1]), material, Vector((0.0, 0.0, 1.0 if levels[-1][0] > levels[0][0] else -1.0)), False)


def _outline_offset(profile, d):
    """The outline moved `d` inward along the mitre of each corner (for a counter-clockwise outline in the (y, z)
    plane, the inward normal of an edge (dy, dz) is (-dz, dy)). Works for a concave outline — a receiver with a
    dust-cover step, a frame with the guard under it — where the old centroid shrink would fold the corners in."""
    n = len(profile)
    out = []
    for i in range(n):
        p0, p1, p2 = profile[(i - 1) % n], profile[i], profile[(i + 1) % n]
        e0 = (p1[0] - p0[0], p1[1] - p0[1])
        e1 = (p2[0] - p1[0], p2[1] - p1[1])
        l0 = math.hypot(e0[0], e0[1]) or 1.0
        l1 = math.hypot(e1[0], e1[1]) or 1.0
        n0 = (-e0[1] / l0, e0[0] / l0)
        n1 = (-e1[1] / l1, e1[0] / l1)
        det = n0[0] * n1[1] - n0[1] * n1[0]
        if abs(det) < 1e-9:
            m = (n0[0] * d, n0[1] * d)
        else:
            m = ((d * n1[1] - d * n0[1]) / det, (n0[0] * d - n1[0] * d) / det)
            ml = math.hypot(m[0], m[1])
            if ml > 2.6 * abs(d):
                m = (m[0] * 2.6 * abs(d) / ml, m[1] * 2.6 * abs(d) / ml)
        out.append((p1[0] + m[0], p1[1] + m[1]))
    return out


def _outline_min_thickness(pts):
    """The thinnest local width of a simple CCW polygon in the (y, z) plane: for each edge midpoint a ray along the
    inward normal to the nearest other edge. `profile_x` clamps its inset to 30 % of this, so a thin strap (the
    grenade's spoon, 0.8 mm at the hinge) cannot have its outline turned inside out by a 1 mm inward offset."""
    n = len(pts)
    best = float("inf")
    for i in range(n):
        y0, z0 = pts[i]
        y1, z1 = pts[(i + 1) % n]
        dy, dz = y1 - y0, z1 - z0
        length = math.hypot(dy, dz)
        if length < 1e-9:
            continue
        my, mz = (y0 + y1) * 0.5, (z0 + z1) * 0.5
        best = min(best, length)  # a short edge is itself a thin place (the spoon's 0.8 mm tip)
        ny, nz = -dz / length, dy / length
        for j in range(n):
            if j == i or j == (i + 1) % n:
                continue
            ay, az = pts[j]
            by, bz = pts[(j + 1) % n]
            ey, ez = by - ay, bz - az
            det = ny * (-ez) - (-ey) * nz
            if abs(det) < 1e-12:
                continue
            qy, qz = ay - my, az - mz
            t = (qy * (-ez) - (-ey) * qz) / det
            u = (ny * qz - nz * qy) / det
            if t > 1e-9 and -1e-9 <= u <= 1.0 + 1e-9:
                best = min(best, t)
    return best


@part("profile")
def profile_x(profile, material, half_x=0.0045, chamfer=0.0018, inset=0.0014, panel=None, panel_scale=0.80,
              panel_out=0.00035, x=HX, smooth=False, edge_steps=2):
    """A solid whose side silhouette is `profile` — a polygon of (y, z) points in order, read off the game's icon —
    extruded across x: a grip, the wrist of a stock, a slide with its rear step, a frame with its dust cover.
    The outline may be concave. Four rings: the two long edges are bevelled (the outer faces are the outline moved
    `inset` inwards by `inset`'s mitre, `chamfer` inside the full outline), and `panel` (a material) lays the
    grip's plate on both flanks, a hair proud of the bevelled face so it catches the light. Returns nothing; the
    faces go into the module's `bm`."""
    pts = list(profile)
    area = 0.0
    for i in range(len(pts)):
        y0, z0 = pts[i]
        y1, z1 = pts[(i + 1) % len(pts)]
        area += y0 * z1 - y1 * z0
    if area < 0.0:
        pts.reverse()

    def ring(outline, xk):
        return [bm.verts.new(to_blender((xk, y, z))) for (y, z) in outline]

    min_thick = _outline_min_thickness(pts)
    if min_thick < 1e8:
        inset = min(inset, 0.30 * min_thick)
    # The edge of the solid is a quarter ellipse from the flank (|x| = half_x, the outline moved `inset` in) to the
    # side wall (|x| = half_x - chamfer, the full outline): `edge_steps` samples along it. One step is the straight
    # chamfer of the old builds; two or three give the fillet that shades round (turn 831).
    steps = max(1, int(edge_steps))
    rings, ths, sgns = [], [], []
    for sgn in (-1.0, 1.0):
        order = range(steps, -1, -1) if sgn < 0.0 else range(0, steps + 1)
        for i in order:
            th = 0.5 * math.pi * i / steps
            d = inset * (1.0 - math.cos(th))
            xo = half_x - chamfer * (1.0 - math.sin(th))
            rings.append(ring(_outline_offset(pts, d) if d > 1e-9 else pts, x + sgn * xo))
            ths.append(th)
            sgns.append(sgn)
    # the outward side of each outline edge (a counter-clockwise outline in (y, z): the outward normal of (dy, dz)
    # is (dz, -dy)); the bevel bands lean outwards in x as well as along that normal
    outwards = []
    for i in range(len(pts)):
        y0, z0 = pts[i]
        y1, z1 = pts[(i + 1) % len(pts)]
        length = math.hypot(y1 - y0, z1 - z0) or 1.0
        outwards.append(((z1 - z0) / length, -(y1 - y0) / length))
    iu, ic = max(inset, 1e-6), max(chamfer, 1e-6)
    for k in range(len(rings) - 1):
        a, b = rings[k], rings[k + 1]
        mid = 0.5 * (ths[k] + ths[k + 1])
        xw = sgns[k] * math.sin(mid) / ic
        uw = math.cos(mid) / iu
        # the rounded edge bands shade smooth (a fillet), the equal angle rim band between the two sides is the
        # flat face and stays crisp unless the caller asks for a fully smooth solid
        arc = smooth or ths[k] > 1e-9 or ths[k + 1] > 1e-9
        for i in range(len(pts)):
            j = (i + 1) % len(pts)
            oy, oz = outwards[i]
            add_face([a[i], a[j], b[j], b[i]], material, Vector((xw, oy * uw, oz * uw)), arc)
    caps = [add_face(list(reversed(rings[0])), material, Vector((-1.0, 0.0, 0.0)), False),
            add_face(list(rings[-1]), material, Vector((1.0, 0.0, 0.0)), False)]
    if panel is not None:
        ys = [q[0] for q in pts]
        zs = [q[1] for q in pts]
        half_span = 0.5 * min(max(ys) - min(ys), max(zs) - min(zs))
        plate_inset = inset + (1.0 - panel_scale) * half_span
        if min_thick < 1e8:
            plate_inset = min(plate_inset, 0.45 * min_thick)
        plate = _outline_offset(pts, plate_inset)
        # The plate is a thin closed slab (its outer face a hair proud of the bevelled flank, its inner face buried
        # inside the solid): a single face laid on the flank counted as two open edges per vertex and vanished from
        # the back.
        p_out = []
        for i in range(len(plate)):
            y0, z0 = plate[i]
            y1, z1 = plate[(i + 1) % len(plate)]
            length = math.hypot(y1 - y0, z1 - z0) or 1.0
            p_out.append(((z1 - z0) / length, -(y1 - y0) / length))
        for sx in (-1.0, 1.0):
            vo = ring(plate, x + sx * (half_x + panel_out))
            vi = ring(plate, x + sx * (half_x - 0.0006))
            caps.append(add_face(vo if sx > 0.0 else list(reversed(vo)), panel, Vector((sx, 0.0, 0.0)), False))
            caps.append(add_face(list(reversed(vi)) if sx > 0.0 else vi, panel, Vector((-sx, 0.0, 0.0)), False))
            for i in range(len(plate)):
                j = (i + 1) % len(plate)
                oy, oz = p_out[i]
                cap = add_face([vo[i], vo[j], vi[j], vi[i]], panel, Vector((0.0, oy, oz)), False)
                caps.append(cap)
    # The end caps are concave N-gons on the spoon, the fore grip and the frame: ear-clip them here so the software
    # rasterisers and the export cannot triangulate them with a wrong fan (the blender triangulates on export either
    # way, the triangle count does not change).
    bmesh.ops.triangulate(bm, faces=caps, quad_method='BEAUTY', ngon_method='EAR_CLIP')


@part("guard")
def trigger_guard(material, y_front, y_back, z_top, z_bottom, half_x=0.0025, thick=0.0020):
    """The trigger guard: a strap in front of the trigger at `y_front` and the bow under it running back to the
    grip at `y_back`, from the frame's underside `z_top` down to `z_bottom`. Turn 831: one rounded L-shaped
    extrusion (profile_x) with the outer corner and the inner corner rolled instead of two butt-jointed boxes —
    no seam across the bow and a fillet the highlight runs round."""
    t = thick
    ro = min(0.55 * t, 0.30 * (z_bottom - z_top), 0.30 * (y_back - y_front))     # outer corner roll
    ri = min(0.45 * t, 0.30 * (z_bottom - z_top), 0.30 * (y_back - y_front))     # inner corner roll
    outline = [(y_front, z_top),
               (y_front + t, z_top),
               (y_front + t, z_bottom - t - ri),
               (y_front + t + 0.29 * ri, z_bottom - t - 0.29 * ri),
               (y_front + t + ri, z_bottom - t),
               (y_back, z_bottom - t),
               (y_back, z_bottom),
               (y_front + ro, z_bottom),
               (y_front + 0.29 * ro, z_bottom - 0.29 * ro),
               (y_front, z_bottom - ro)]
    profile_x(outline, material, half_x=half_x, chamfer=min(0.0007, half_x * 0.35),
              inset=min(0.0005, half_x * 0.25), edge_steps=2)


@part("trigger")
def trigger(material, y, z_top, length=0.0060, half_x=0.0014):
    """The trigger blade: a curved finger piece (convex towards the guard's front) in the same place the box had."""
    outline = [(y - 0.0016, z_top), (y + 0.0016, z_top), (y + 0.0022, z_top + 0.42 * length),
               (y + 0.0016, z_top + 0.78 * length), (y + 0.0006, z_top + length), (y - 0.0002, z_top + length),
               (y - 0.0011, z_top + 0.70 * length), (y - 0.0018, z_top + 0.32 * length)]
    profile_x(outline, material, half_x=half_x, chamfer=min(0.0004, half_x * 0.35),
              inset=min(0.0003, half_x * 0.25), edge_steps=2)


def weapon_frame(guard_material, trigger_material, grip_material, z_top, z_bottom, y_guard, y_back, y_trigger,
                 half_x=0.0025, trigger_len=0.0060, grip_profile=None, grip_panel=None, grip_thick=0.0046):
    """The grip in the fist, the trigger guard and the trigger: every gun has them in the same order at the same
    place, and the seven weapons that call this keep them identical. `grip_profile` is the grip's side silhouette
    (a convex polygon of (y, z) points read off the game's icon): a bevelled `profile_x` solid, `grip_panel` on its
    flanks, its front strap meeting the guard's bow at `y_back` and its top running up into the frame."""
    assert grip_profile is not None, "weapon_frame: the grip needs its icon outline (grip_profile)"
    profile_x(grip_profile, grip_material, half_x=grip_thick, panel=grip_panel)
    trigger_guard(guard_material, y_guard, y_back, z_top, z_bottom, half_x=half_x)
    trigger(trigger_material, y_trigger, z_top, trigger_len)


@part("magazine")
def magazine_hanging(material, body_material, top_z, bottom_z, y0, y1, lean=0.0020, half_x=0.0036, base=0.0032,
                     base_chamfer=0.0005):
    """A box magazine under the gun at the support point: a rounded bar leaning a little forward towards its base
    plate (`lean` is how far the base is pulled forward, -y), the plate a wider rounded step on its end — one
    lofted solid each (turn 831), instead of a flat-sided wedge and a box."""
    cy, hy = 0.5 * (y0 + y1), 0.5 * (y1 - y0)
    r = min(half_x * 0.45, 0.0010)
    prism_z([(top_z, HX, cy, half_x, hy, r),
             (bottom_z - base, HX, cy - lean, half_x, hy, r)], material, segs=2)
    prism_z([(bottom_z - base, HX, cy - lean, half_x + 0.0008, hy + 0.0012, min(r + 0.0003, 0.0012)),
             (bottom_z, HX, cy - lean, half_x + 0.0008, hy + 0.0012, min(r + 0.0003, 0.0012))],
            body_material, segs=2)


@part("sights")
def sights(material, y_rear, y_front, z_rear, z_front=None, rear_half=0.0040, mid=0.0018, rear_len=0.0040,
           front_len=0.0030):
    """A rear notch and a front post, each standing on the surface it sits on (`z_rear` the slide's or receiver's
    top, `z_front` the barrel's or suppressor's where that is the higher one). Turn 831: beveled blocks (every
    edge cut by 0.35 mm) instead of raw boxes."""
    if z_front is None:
        z_front = z_rear
    bevel_box(HX - rear_half, HX - mid, y_rear, y_rear + rear_len, z_rear - 0.0022, z_rear, material, 0.00035)
    bevel_box(HX + mid, HX + rear_half, y_rear, y_rear + rear_len, z_rear - 0.0022, z_rear, material, 0.00035)
    bevel_box(HX - 0.0011, HX + 0.0011, y_front, y_front + front_len, z_front - 0.0020, z_front, material, 0.00030)


@part("flank")
def flank(x_hi, x_lo, y0, y1, z0, z1, material, c=0.0):
    """The same detail on both flanks of a gun: the game looks down on a walking body from every side, so a slide
    stop or an ejection port on one flank only is half the time a blank plate (a port sits on the top instead:
    `plain_box` across the slide). `c` bevels the detail (bevel_box) where it is a lever or a boss, not a groove."""
    if c > 0.0:
        for sgn in (-1.0, 1.0):
            a, b = HX + sgn * x_lo, HX + sgn * x_hi
            bevel_box(min(a, b), max(a, b), y0, y1, z0, z1, material, c)
    else:
        plain_box(HX + x_lo, HX + x_hi, y0, y1, z0, z1, material)
        plain_box(HX - x_hi, HX - x_lo, y0, y1, z0, z1, material)


@part("pin")
def pin(y, z, r, material, x=0.0060, h=0.0007, sides=6, both=True, x0=HX, head=0.72):
    """A round pin head / rivet / screw on a flank: a short stud standing `h` proud of the surface at |x| = x, its
    top a smaller disc so the rim bevels (x - 0.8 mm inside the body for the closed shell). `both` puts the same
    stud on the other flank."""
    ang = [2.0 * math.pi * i / sides for i in range(sides)]
    for sgn in ((1.0, -1.0) if both else (1.0,)):
        base = x0 + sgn * (x - 0.0008)
        top = x0 + sgn * (x + h)
        a = [bm.verts.new(to_blender((base, y + r * math.cos(t), z + r * math.sin(t)))) for t in ang]
        b = [bm.verts.new(to_blender((top - sgn * 0.00015, y + r * head * math.cos(t),
                                      z + r * head * math.sin(t)))) for t in ang]
        for i in range(sides):
            j = (i + 1) % sides
            am = 0.5 * (ang[i] + ang[j])
            add_face([a[i], a[j], b[j], b[i]], material,
                     Vector((sgn, math.cos(am) * 0.6, math.sin(am) * 0.6)), True)
        add_face(list(b) if sgn > 0.0 else list(reversed(b)), material, Vector((sgn, 0.0, 0.0)), False)
        add_face(list(reversed(a)) if sgn > 0.0 else list(a), material, Vector((-sgn, 0.0, 0.0)), False)


@part("bore")
def bore(y, z, r, material, sides=8, x=None, depth=0.0006):
    """The dark mouth of the barrel on a squared or flat muzzle: a disc a hair in front of the face it sits in, so
    the front of the slide or the tube reads as an opening rather than a flat plate."""
    x = HX if x is None else x
    tube([(y + depth, r, r, x, z), (y, r, r, x, z)], material, sides=sides, cap=(True, True))


@part("ball")
def ball(y, z, rx, rz, material, sides=8, x=None, rings=4):
    """A ball at (y, z) — half-axis rx along the barrel, rz across — as stations of a circle along y: the live
    electrode tip of the shocker and the baton. The two poles are kept at a tiny radius (a cap, not a zero ring)."""
    x = HX if x is None else x
    stations = []
    for k in range(rings + 1):
        a = math.pi * k / rings
        stations.append((y - rx * math.cos(a), max(rz * math.sin(a), 0.0004), max(rz * math.sin(a), 0.0004), x, z))
    tube(stations, material, sides=sides, cap=(True, True))


@part("torus")
def torus(y, z, radius, wire, material, x=None, seg=8, sides=4):
    """A ring standing in the y/z plane — the grenade's pin ring: a closed octagonal torus (the old ring was four
    square blocks), `seg` turns round the ring, `sides` round its own wire."""
    x = HX if x is None else x
    loops = []
    for k in range(seg):
        a = 2.0 * math.pi * k / seg
        cy = y + radius * math.cos(a)
        cz = z + radius * math.sin(a)
        radial = Vector((0.0, math.cos(a), math.sin(a)))
        loop = []
        for i in range(sides):
            b = 2.0 * math.pi * i / sides
            p = Vector((x, cy, cz)) + radial * (wire * math.cos(b)) + Vector((wire * math.sin(b), 0.0, 0.0))
            loop.append(bm.verts.new(to_blender((p.x, p.y, p.z))))
        loops.append((loop, radial))
    for k in range(seg):
        a, ra = loops[k]
        b, rb = loops[(k + 1) % seg]
        am = 2.0 * math.pi * (k + 0.5) / seg
        radial_mid = Vector((0.0, math.cos(am), math.sin(am)))
        for i in range(sides):
            j = (i + 1) % sides
            bm_ang = 2.0 * math.pi * (i + 0.5) / sides
            outward = radial_mid * math.cos(bm_ang) + Vector((math.sin(bm_ang), 0.0, 0.0))
            add_face([a[i], a[j], b[j], b[i]], material, outward, True)


def make_materials(names):
    for name in names:
        mat = bpy.data.materials.new(name)
        mat.use_nodes = True
        bsdf = mat.node_tree.nodes.get("Principled BSDF")
        if bsdf:
            r, g, b = BASE_COLOUR[name]
            bsdf.inputs["Base Color"].default_value = (r, g, b, 1.0)
            bsdf.inputs["Metallic"].default_value = METALLIC.get(name, 0.0)
            bsdf.inputs["Roughness"].default_value = ROUGHNESS.get(name, 0.5)
        mat.diffuse_color = BASE_COLOUR[name] + (1.0,)


TOTALS = []

# The pickup models (weapon_type 0..18 on the street): obj_<object>.glb next to the other authored objects
# (assets/models/objects, the game's object definition index, the same numbering as obj_0/obj_2/obj_21/...).
PICKUP_DIR = os.path.join(os.path.dirname(out_dir), "objects")
os.makedirs(PICKUP_DIR, exist_ok=True)
# The code_obj1 pickup sprite's longest side in px (the 8 frames of each object; 64 px = 1 cell). The 3D pickup is
# scaled to that many cells with a light compression and shrunk a little against the flat sprite (turn 743: a 3D
# solid reads bigger than its picture, 0.30 + (px/64 - 0.42) * 0.55 is ~25 % under the first pass), so the grenade
# does not vanish and the launcher does not fill a block.
PICKUP_PX = {0: 26, 1: 28, 2: 46, 3: 34, 4: 24, 5: 16, 6: 46, 7: 26, 8: 36, 9: 38, 10: 28}
# The display tilt of a pickup (the icon photo pose): nose up and rolled, so the silhouette reads while it spins.
PICKUP_PITCH = 25.0
PICKUP_ROLL = 18.0
# The green of the original code_obj1 pickup icons, by the brightness of the material being painted (a dark polymer
# part nearly black-green, steel a leaf green, brass and the molotov's paper band pale).
PICKUP_GREENS = ((0.06, "pck_g_dark"), (0.22, "pck_g_mid"), (0.45, "pck_g_light"), (9.0, "pck_g_bright"))
# The lit rag of the molotov and the shocker's live coil keep their own colour (they glow in the 3D pickup, as the
# orange flame tip and the cyan coil do in the sprite).
PICKUP_KEEP = ("flame", "coil")


def pickup_cells(px):
    return round(0.30 + (px / 64.0 - 0.42) * 0.55, 3)


def pickup_green(names):
    """The material remap that paints a hand weapon as its street pickup: every material takes the shade of the
    code_obj1 green that matches its own brightness."""
    out = {}
    for n in names:
        if any(k in n for k in PICKUP_KEEP):
            continue
        luma = sum(c * w for c, w in zip(BASE_COLOUR[n], (0.299, 0.587, 0.114)))
        for limit, green in PICKUP_GREENS:
            if luma < limit:
                out[n] = green
                break
    return out


def export_pickup(bm_src, names, name, weapon, object_idx, px, remap=None):
    """The weapon as a street pickup: centered in x/z with its lowest point on y = 0 (the renderer hovers it and
    spins it about the vertical axis), turned from the hand frame (barrel down -y, the gun's top on -z) so the top
    is +y and the muzzle -z (a pure +90 degree turn about x), pitched nose-up and rolled so the spinning pickup
    shows its flank, and scaled to the code_obj1 sprite's own size in cells. `remap` recolours the materials (the
    car smg is the smg in the car-weapon brass)."""
    remap = remap or {}
    out_names = []
    for n in names:
        nn = remap.get(n, n)
        if nn not in out_names:
            out_names.append(nn)
    slots = [out_names.index(remap.get(n, n)) for n in names]
    a = math.radians(PICKUP_PITCH)
    b = math.radians(PICKUP_ROLL)
    ca, sa, cb, sb = math.cos(a), math.sin(a), math.cos(b), math.sin(b)
    pts = []
    for v in bm_src.verts:
        co = v.co
        x, y, z = co.x, co.z, -co.y        # Blender -> rest space (x lateral, y up, z depth)
        pts.append((x, -z, y))             # +90 about x: the top (-z) up (+y), the barrel (-y) forward (-z)
    lo = [min(p[i] for p in pts) for i in range(3)]
    hi = [max(p[i] for p in pts) for i in range(3)]
    cc = [(lo[i] + hi[i]) * 0.5 for i in range(3)]

    def tilt(p):
        x, y, z = p[0] - cc[0], p[1] - cc[1], p[2] - cc[2]
        y1 = y * ca - z * sa
        z1 = y * sa + z * ca
        return (x * cb - y1 * sb, x * sb + y1 * cb, z1)
    turned = [tilt(p) for p in pts]
    tlo = [min(p[i] for p in turned) for i in range(3)]
    thi = [max(p[i] for p in turned) for i in range(3)]
    k = pickup_cells(px) / max(thi[i] - tlo[i] for i in range(3))
    cxz0 = (tlo[0] + thi[0]) * 0.5
    cxz2 = (tlo[2] + thi[2]) * 0.5
    final = [((p[0] - cxz0) * k, (p[1] - tlo[1]) * k, (p[2] - cxz2) * k) for p in turned]
    out = bmesh.new()
    bm_src.verts.index_update()
    vmap = {}
    for v, p in zip(bm_src.verts, final):
        vmap[v.index] = out.verts.new(Vector((p[0], -p[2], p[1])))
    for f in bm_src.faces:
        nf = out.faces.new([vmap[v.index] for v in f.verts])
        nf.material_index = slots[f.material_index]
        nf.smooth = f.smooth
    for n in out_names:
        if n not in BASE_COLOUR:
            raise SystemExit("pickup material %s has no colour" % n)
        if n not in bpy.data.materials:
            make_materials([n])
    me = bpy.data.meshes.new(name + "Pickup%d" % object_idx)
    out.to_mesh(me)
    out.free()
    for n in out_names:
        me.materials.append(bpy.data.materials[n])
    ob = bpy.data.objects.new(name + "Pickup%d" % object_idx, me)
    bpy.context.scene.collection.objects.link(ob)
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    path = os.path.join(PICKUP_DIR, "obj_%d.glb" % object_idx)
    bpy.ops.export_scene.gltf(filepath=path, export_format='GLB', use_selection=True, export_yup=True,
                              export_apply=True, export_animations=False)
    tris = sum(len(p.vertices) - 2 for p in me.polygons)
    print("@@JSON@@" + json.dumps({"file": path, "tris": tris, "object": object_idx, "px": px,
                                  "size_cells": pickup_cells(px),
                                  "materials": out_names}))
    bpy.data.objects.remove(ob, do_unlink=True)
    bpy.data.meshes.remove(me)


def finish(bm, names, name, out_glb, dim=None):
    me = bpy.data.meshes.new(name)
    # Every primitive is a closed solid, so the winding both faces can be settled per shell: the n-gon caps of the
    # octagonal slabs and the profile_x solids came out of the exporter wound against their own normal (16 faces on
    # the smg alone), which bites once a model is seen from every side as a pickup and in backface-culled passes.
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    # The n-gon caps (the octagonal slabs, the tube ends) are triangulated here: left to the exporter, its fan
    # wound them against the face's own normal (the cap's normals pointed out, its triangles the other way).
    ngons = [f for f in bm.faces if len(f.verts) > 4]
    if ngons:
        bmesh.ops.triangulate(bm, faces=ngons, quad_method='BEAUTY', ngon_method='EAR_CLIP')
        for f in bm.faces:
            f.normal_update()
    # The street pickup for the same weapon: obj_<200+weapon_type>.glb, the gun painted in the original icons' green
    # (the car smg, weapon_type 18, is the smg's own geometry in the car-weapon brass: obj_218.glb).
    base = os.path.basename(out_glb)
    if base.startswith("wpn_") and base.endswith(".glb"):
        k = int(base[4:-4])
        if k in PICKUP_PX:
            export_pickup(bm, names, name, k, 200 + k, PICKUP_PX[k], remap=pickup_green(names))
            if k == 1:
                export_pickup(bm, names, name, k, 218, PICKUP_PX[k],
                              remap={"wpn_blued": "wpn_orange", "wpn_metal": "wpn_orange_light"})
    # The design space the weapons are drawn in -> life size in the ped's hand (SCALE, about the fist).
    anchor = Vector((HX, -HZ, HY))
    for v in bm.verts:
        v.co = anchor + (v.co - anchor) * SCALE
        # The ped model is lifted so its boot soles stand on y = 0 (build_ped.py: the spec's ground_lift), and the
        # hand moves with it: the weapon takes the same lift, or a gun drawn in the ped's rest frame would hang
        # 19.6 mm below the fist that holds it. Blender z is the game's up axis.
        v.co.z += PED_LIFT
    bm.to_mesh(me)
    bm.free()
    for n in names:
        me.materials.append(bpy.data.materials[n])
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.export_scene.gltf(filepath=out_glb, export_format='GLB', use_selection=True,
                              export_yup=True, export_apply=True, export_animations=False)
    tris = sum(len(p.vertices) - 2 for p in me.polygons)
    verts = len(me.vertices)
    # A material slot nobody drew a face with is a free extra draw range in the renderer: say so.
    used = set(p.material_index for p in me.polygons)
    unused = [m.name for i, m in enumerate(me.materials) if i not in used]
    TOTALS.append((os.path.basename(out_glb), tris, verts, len(me.materials), len(used)))
    mins = [min(v.co[i] for v in me.vertices) for i in range(3)]
    maxs = [max(v.co[i] for v in me.vertices) for i in range(3)]
    if tris > BUDGET:
        print("!! %s: %d tris over the %d budget" % (os.path.basename(out_glb), tris, BUDGET))
    if unused:
        print("!! %s: unused material slots %s" % (os.path.basename(out_glb), ", ".join(unused)))
    # The left hand's support point (SUPPORT_POSED, 42 mm down the barrel from the fist) has to sit on geometry: a gun
    # whose grip or fore-end moved is found here instead of in the game, where the left palm holds air.
    support_gap = None
    if dim and dim.get("support"):
        # the distance from the palm's SUPPORT point to the nearest triangle (not the nearest vertex: the middle of
        # a magazine's flank is far from every corner), in the game's own frame
        from mathutils.geometry import intersect_point_tri

        palm = Vector((SUPPORT_POSED_LIFTED[0], -SUPPORT_POSED_LIFTED[2],
                       SUPPORT_POSED_LIFTED[1]))  # game -> Blender (x, -z, y)
        best = 1e9
        for poly in me.polygons:
            corners = [me.vertices[i].co for i in poly.vertices]
            for k in range(1, len(corners) - 1):
                tri = (corners[0], corners[k], corners[k + 1])
                near = intersect_point_tri(palm, tri[0], tri[1], tri[2])
                if near is None:
                    # the point projects sideways off the triangle: the nearest point is on one of its edges
                    near = min((u + (v - u) * max(0.0, min(1.0, (palm - u).dot(v - u) /
                                                               max((v - u).length_squared, 1e-12)))
                                for u, v in ((tri[0], tri[1]), (tri[1], tri[2]), (tri[2], tri[0]))),
                               key=lambda q: (q - palm).length)
                best = min(best, (near - palm).length)
        support_gap = best
        # the ped's mitten is ~8 mm across the palm, so a gun surface within that of the point is held; a wider gap
        # is a palm holding air
        if best > 0.008:
            print("!! %s: the left palm's SUPPORT point is %.1f mm from the gun" % (os.path.basename(out_glb),
                                                                                    best * 1000.0))
    parts = dict(sorted(PARTS.items(), key=lambda kv: -kv[1]))
    total_parts = sum(parts.values())
    if parts:
        # profile_x and coil are the two helpers that can quietly eat a gun: the outlines and the corrugation are
        # easy to give one point too many. A tube-only object (the bottle, the grenade, the baton) is naturally all
        # tubes, so those two are the ones worth a warning.
        for kind in ("profile", "coil"):
            if parts.get(kind, 0) * 5 > tris * 3:
                print("!! %s: %s is %d of %d tris (over 60 %%)" % (os.path.basename(out_glb), kind,
                                                                    parts[kind], tris))
        if total_parts != tris:
            print("!! %s: parts add up to %d, the mesh has %d tris" % (os.path.basename(out_glb), total_parts, tris))
    print("@@PARTS@@ %s %s" % (os.path.basename(out_glb), " ".join("%s %d" % kv for kv in parts.items())))
    print("@@JSON@@" + json.dumps({
        "file": out_glb, "tris": tris, "verts": verts, "faces": len(me.polygons),
        "materials": [m.name for m in me.materials], "materials_used": len(used), "parts": parts,
        "dim": dim, "support_gap_mm": None if support_gap is None else round(support_gap * 1000.0, 2),
        "dims_blender": [round(maxs[i] - mins[i], 3) for i in range(3)],
        "min_blender": [round(x, 3) for x in mins], "max_blender": [round(x, 3) for x in maxs]}))


def start(names):
    """A fresh mesh with its material slots: returns the name -> slot index map."""
    global bm
    reset()
    PARTS.clear()
    make_materials(names)
    bm = bmesh.new()
    return {n: i for i, n in enumerate(names)}


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = 'METRIC'


# ---- wpn_0: pistol (icon 085: a squared automatic; every dimension is the icon's pixel row/column at 1.51 mm/px) ----
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"])
BLUED, METAL, DARK, GRIP = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"]
# the headline numbers of this gun: the muzzle (its y), the width across the slide, whether it is a two-handed
# gun (its left hand's SUPPORT gap is checked in finish())
DIM0 = dict(muzzle=HY - 0.0501, width=0.0118, support=None)
# The grip's side silhouette read off the icon: it leans back, the backstrap swells at z 0.008 and the butt rounds
# off 19 mm below the frame. The fist (z -0.008..0.008) closes round its upper third, the rest shows below it.
GRIP0 = [(HY - 0.0142, -0.0034), (HY + 0.0005, -0.0034), (HY + 0.0035, 0.0035), (HY + 0.0080, 0.0095),
         (HY + 0.0080, 0.0150), (HY + 0.0010, 0.0190), (HY - 0.0056, 0.0190), (HY - 0.0106, 0.0104),
         (HY - 0.0132, 0.0020)]
trigger_guard(BLUED, HY - 0.0229, HY - 0.0125, -0.0032, 0.0028, half_x=0.0024, thick=0.0018)
trigger(METAL, HY - 0.0168, -0.0032, length=0.0042, half_x=0.0013)
profile_x(GRIP0, GRIP, half_x=0.0046, panel=DARK)
# The frame is one outline: the icon's step under the barrel — a 3 mm rail running 12 mm forward of the dust cover
# (out to HY-38 mm, where the slide overhangs it as the "beak") stepping down into the 6 mm body that meets the grip.
FRAME0 = [(HY - 0.0380, -0.0092), (HY + 0.0010, -0.0092), (HY + 0.0010, -0.0032),
          (HY - 0.0290, -0.0032), (HY - 0.0290, -0.0062), (HY - 0.0380, -0.0062)]
# The slide is one outline too: 59 mm long, 15.1 mm tall, the rear 1.5 mm higher (the icon's step at x = 14), the
# bottom front corner cut back as the nose bevel.
SLIDE0 = [(HY - 0.0501, -0.0240), (HY - 0.0290, -0.0240), (HY - 0.0290, -0.0255), (HY + 0.0089, -0.0255),
          (HY + 0.0089, -0.0089), (HY - 0.0472, -0.0089), (HY - 0.0501, -0.0108)]
profile_x(FRAME0, BLUED, half_x=0.0054, chamfer=0.0013, inset=0.0012, edge_steps=2)
profile_x(SLIDE0, BLUED, half_x=DIM0["width"] * 0.5, chamfer=0.0022, inset=0.0016, edge_steps=3)
bore(DIM0["muzzle"], -0.0165, 0.0021, DARK)
sights(DARK, HY - 0.0045, HY - 0.0460, -0.0255, -0.0240, rear_half=0.0030, rear_len=0.0034)
pin(HY - 0.0252, -0.0058, 0.0015, METAL, x=0.0054, h=0.0005)      # the take-down pin on the frame
pin(HY - 0.0102, 0.0022, 0.0013, METAL, x=0.0046, h=0.0005)      # the magazine release behind the trigger guard
pin(HY - 0.0022, 0.0118, 0.0016, DARK, x=0.0046, h=0.0004)       # the grip screw
# the hammer spur and the beavertail stay inside the icon's rear face (col 38 = the slide's own back, HY+8.9 mm):
# the t742 wedges ran 5 and 8 mm behind it and were the pistol silhouette's 3-4 px overhang
wedge(HY + 0.0010, HY + 0.0070, (HX - 0.0016, HX + 0.0016, -0.0232, -0.0178),
      (HX - 0.0012, HX + 0.0012, -0.0218, -0.0186), BLUED)                       # the hammer spur
wedge(HY - 0.0040, HY + 0.0010, (HX - 0.0036, HX + 0.0036, -0.0096, -0.0050),
      (HX - 0.0022, HX + 0.0022, -0.0086, -0.0058), BLUED)                       # the beavertail
# The ejection port is a bright plate on the slide's TOP face (the icon's bright row): the old box lay at
# z -0.0244..-0.0236, below the top surface at -0.0255 and inside its half width 0.0059 — all of it buried in the
# slide. It now sits 0.3 mm proud of the top (-0.0258..-0.0253), across the flat (|x| <= 0.0051).
bevel_box(HX - 0.0034, HX + 0.0034, HY - 0.0270, HY - 0.0180, -0.0258, -0.0253, METAL, 0.0003)  # ejection port
for k in range(5):  # the serrations behind the port: on the flanks, where the slide is seen from the side
    flank(0.0064, 0.0058, HY - 0.0100 + k * 0.0021, HY - 0.0092 + k * 0.0021, -0.0226, -0.0126, DARK)
flank(0.0066, 0.0058, HY - 0.0244, HY - 0.0093, -0.0186, -0.0160, METAL)                 # slide stop
bevel_box(HX - 0.0049, HX + 0.0049, HY - 0.0060, HY + 0.0012, 0.0170, 0.0196, DARK, 0.0005)   # magazine base plate
# the recoil spring guide rod under the dust cover
tube([(HY - 0.0366, 0.0015, 0.0015, HX, -0.0072), (HY - 0.0270, 0.0015, 0.0015, HX, -0.0072)], METAL, sides=6)
# the muzzle crown ring: a steel lip 0.4 mm proud of the slide's face around the recessed bore
tube([(DIM0["muzzle"] - 0.0004, 0.0030, 0.0030, HX, -0.0165), (DIM0["muzzle"] + 0.0018, 0.0030, 0.0030, HX, -0.0165)],
     METAL, sides=10)
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponPistol", os.path.join(out_dir, "wpn_0.glb"),
       dim=DIM0)

# ---- wpn_1: smg (icon 086: a tall square receiver, a long forward magazine, a short barrel; 2.69 mm/px) -----------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"])
BLUED, METAL, DARK, GRIP = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"]
DIM1 = dict(muzzle=HY - 0.1132, width=0.0140, support=0.058)
# the grip: a long straight handle under the receiver, 33 mm of it below the frame, leaning back to its butt
GRIP1 = [(HY - 0.0220, -0.0060), (HY + 0.0060, -0.0060), (HY + 0.0150, 0.0120), (HY + 0.0170, 0.0240),
         (HY + 0.0100, 0.0360), (HY - 0.0030, 0.0390), (HY - 0.0104, 0.0240), (HY - 0.0170, 0.0080)]
weapon_frame(BLUED, METAL, GRIP, -0.0060, 0.0080, HY - 0.0419, HY - 0.0170, HY - 0.0350, trigger_len=0.0065,
             grip_profile=GRIP1, grip_panel=DARK, grip_thick=0.0044)
# the receiver: 21.6 mm tall from the muzzle step back to the rear — a rounded section (turn 831: filleted
# corners, the ends eased) instead of the chamfered block
slab(HX - DIM1["width"] * 0.5, HX + DIM1["width"] * 0.5, HY - 0.0745, HY + 0.0161, -0.0276, -0.0060, BLUED,
     round_r=0.0032, segs=2, end=0.0012)
# the raised rear top (the icon's hump): 10.8 mm over the receiver; the solid block the old model used reached to
# HY - 0.0809, 6.4 mm in front of the receiver's face as a bare cube. The icon's forward part is the folded wire
# stock over the top, so the cover now ends over the receiver and a wire frame carries on to the butt plate.
slab(HX - 0.0060, HX + 0.0060, HY - 0.0700, HY + 0.0161, -0.0384, -0.0276, BLUED, round_r=0.0019, segs=2,
     end=0.0008)
bevel_box(HX - 0.0030, HX + 0.0030, HY - 0.0057, HY + 0.0024, -0.0435, -0.0384, DARK, 0.0005)  # rear sight
for sx in (-1.0, 1.0):  # the two folded stock rails over the top — round wire rods now
    slab(HX + sx * 0.0050 - 0.0007, HX + sx * 0.0050 + 0.0007, HY - 0.0809, HY + 0.0161, -0.0402, -0.0372, METAL,
         round_r=0.0007, segs=2)
bevel_box(HX - 0.0058, HX + 0.0058, HY - 0.0834, HY - 0.0809, -0.0408, -0.0250, METAL, 0.0008)  # stock butt plate
bevel_box(HX - 0.0011, HX + 0.0011, HY - 0.0670, HY - 0.0640, -0.0416, -0.0384, DARK, 0.0004)  # front sight post
flank(0.0078, 0.0066, HY - 0.0290, HY - 0.0180, -0.0360, -0.0320, METAL, c=0.0006)          # cocking knob
pin(HY - 0.0560, -0.0138, 0.0018, METAL, x=0.0070, h=0.0006)       # the receiver's two rivets (both flanks)
pin(HY - 0.0120, -0.0130, 0.0018, METAL, x=0.0070, h=0.0006)
# the barrel: a 13.4 mm tube out of the receiver's front, 39 mm of it showing (12-sided)
tube([(HY - 0.0700, 0.0072, 0.0072, HX, -0.0222), (HY - 0.1132, 0.0072, 0.0072, HX, -0.0222)], BLUED, sides=12)
# the barrel nut: the icon's fat 26 mm collar sits 5 px behind the muzzle (cols 5..12 of the icon, rows 2..12) — the
# t742 tube had a slim 17.6 mm ring at the very muzzle instead, so the front read as a plain tube with a bump.
# Turn 831: two knurl grooves turned into its skirt, 12 sides
tube([(HY - 0.0824, 0.0073, 0.0073, HX, -0.0235), (HY - 0.0836, 0.0130, 0.0130, HX, -0.0235),
      (HY - 0.0866, 0.0130, 0.0130, HX, -0.0235), (HY - 0.0872, 0.0123, 0.0123, HX, -0.0235),
      (HY - 0.0890, 0.0123, 0.0123, HX, -0.0235), (HY - 0.0896, 0.0130, 0.0130, HX, -0.0235),
      (HY - 0.0930, 0.0130, 0.0130, HX, -0.0235), (HY - 0.0936, 0.0123, 0.0123, HX, -0.0235),
      (HY - 0.0954, 0.0123, 0.0123, HX, -0.0235), (HY - 0.0960, 0.0130, 0.0130, HX, -0.0235),
      (HY - 0.1000, 0.0130, 0.0130, HX, -0.0235), (HY - 0.1024, 0.0104, 0.0104, HX, -0.0235),
      (HY - 0.1036, 0.0073, 0.0073, HX, -0.0235)], METAL, sides=12)
bore(DIM1["muzzle"], -0.0222, 0.0036, DARK, sides=12)
# the magazine: the icon's long straight box in front of the trigger, and the tapered well it leaves (the front
# wall of the well leans back 3 mm towards the bottom, so the transition from the receiver to the magazine is a
# chamfer instead of a step)
magazine_hanging(BLUED, DARK, -0.0060, 0.0660, HY - 0.0674, HY - 0.0486, lean=0.0020, half_x=0.0044, base=0.0032)
WELL1 = [(HY - 0.0760, -0.0060), (HY - 0.0430, -0.0060), (HY - 0.0460, 0.0120), (HY - 0.0725, 0.0120)]
profile_x(WELL1, BLUED, half_x=0.0064, chamfer=0.0008, inset=0.0008)
flank(0.0074, 0.0068, HY - 0.0300, HY - 0.0140, -0.0262, -0.0222, METAL, c=0.0005)        # ejection port
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponSmg", os.path.join(out_dir, "wpn_1.glb"),
       dim=DIM1)

# ---- wpn_2: rocket launcher (icon 087: a fat tube, a big scope over the middle, a long fore grip; 2.82 mm/px) -----
M = start(["wpn_tank", "wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"])
TANK, BLUED, METAL, DARK, GRIP = M["wpn_tank"], M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"]
DIM2 = dict(muzzle=HY - 0.1195, width=0.0310, support=0.058)
TUBE_Z = -0.0270
R = DIM2["width"] * 0.5
# Turn 767: the icon's tube is 11 rows (31 mm, was 33.6) and spans cols 0..88 — the collar face 2 mm forward and the
# Venturi 10 mm past the icon's rear rim
tube([(DIM2["muzzle"], R, R, HX, TUBE_Z), (HY + 0.1200, R, R, HX, TUBE_Z)], TANK, sides=16)
# the muzzle collar: a rim 2.6 mm proud of the tube and 1 mm past its face, its mouth a dark disc on the collar's face
tube([(HY - 0.1205, R + 0.0008, R + 0.0008, HX, TUBE_Z), (HY - 0.1110, R + 0.0008, R + 0.0008, HX, TUBE_Z)],
     BLUED, sides=16)
tube([(HY - 0.1210, R * 0.78, R * 0.78, HX, TUBE_Z), (HY - 0.1203, R * 0.78, R * 0.78, HX, TUBE_Z)], DARK, sides=16)
# the rear: a flared Venturi nozzle over the tube's end (the old 2 mm collar ended in a flat cap), with two clamp
# bands and a shoulder pad on top — the icon's thick rear rim and the pad the launcher rests on
tube([(HY + 0.1280, R + 0.0034, R + 0.0034, HX, TUBE_Z), (HY + 0.1220, R + 0.0034, R + 0.0034, HX, TUBE_Z),
      (HY + 0.1150, R + 0.0022, R + 0.0022, HX, TUBE_Z), (HY + 0.1050, R + 0.0022, R + 0.0022, HX, TUBE_Z)], BLUED,
     sides=16)
tube([(HY + 0.1274, R * 0.80, R * 0.80, HX, TUBE_Z), (HY + 0.1284, R * 0.80, R * 0.80, HX, TUBE_Z)], DARK, sides=16)
for y in (HY + 0.0800, HY + 0.1010):  # the two clamp bands
    tube([(y + 0.0035, R + 0.0006, R + 0.0006, HX, TUBE_Z), (y - 0.0035, R + 0.0006, R + 0.0006, HX, TUBE_Z)], METAL,
         sides=16)
slab(HX - 0.0074, HX + 0.0074, HY + 0.0900, HY + 0.1120, TUBE_Z - R - 0.0042, TUBE_Z - R + 0.0010, DARK,
     round_r=0.0014, segs=2, end=0.0008)
# the scope: a 20.4 mm tube 86 mm long on top of the launcher; its ends sit inside the two bells, which taper
# into it (the old bells were plain cylinders open around the tube at one end, and the rear one's cap lay on the
# same plane as the inner tube's cap). Front lens a dark disc 0.4 mm proud of the hood, the eyepiece 0.4 mm proud
# of the rear rim.
SCOPE_Z = TUBE_Z - R - 0.0102
tube([(HY - 0.0580, 0.0102, 0.0102, HX, SCOPE_Z), (HY + 0.0260, 0.0102, 0.0102, HX, SCOPE_Z)], DARK, sides=12)
tube([(HY - 0.0600, 0.0146, 0.0146, HX, SCOPE_Z), (HY - 0.0480, 0.0146, 0.0146, HX, SCOPE_Z),
      (HY - 0.0440, 0.0104, 0.0104, HX, SCOPE_Z)], METAL, sides=12)
bore(HY - 0.0604, SCOPE_Z, 0.0108, DARK, sides=12, depth=0.0012)
tube([(HY + 0.0120, 0.0104, 0.0104, HX, SCOPE_Z), (HY + 0.0160, 0.0146, 0.0146, HX, SCOPE_Z),
      (HY + 0.0280, 0.0146, 0.0146, HX, SCOPE_Z)], METAL, sides=12)
tube([(HY + 0.0274, 0.0108, 0.0108, HX, SCOPE_Z), (HY + 0.0284, 0.0108, 0.0108, HX, SCOPE_Z)], DARK, sides=12)
for y in (HY - 0.0330, HY - 0.0100):
    bevel_box(HX - 0.0045, HX + 0.0045, y, y + 0.0090, SCOPE_Z, TUBE_Z - R + 0.0008, BLUED, 0.0007)  # the two mounts
# the housing under the tube, its trigger guard, and the two hands — rounded section, bolts on its flanks
slab(HX - 0.0052, HX + 0.0052, HY - 0.0763, HY + 0.0055, -0.0104, 0.0078, BLUED, round_r=0.0014, segs=2,
     end=0.0008)
for y in (HY - 0.0700, HY - 0.0300, HY - 0.0060):
    pin(y, -0.0013, 0.0018, METAL, x=0.0052, h=0.0005)
for y in (HY + 0.0800, HY + 0.1010):  # the clamp bands' bolts, on the tube's flank where the band is
    pin(y, TUBE_Z, 0.0014, METAL, x=R + 0.0006, h=0.0004)
pin(HY - 0.1180, TUBE_Z, 0.0016, METAL, x=R + 0.0008, h=0.0004)
pin(HY - 0.1100, TUBE_Z, 0.0016, METAL, x=R + 0.0008, h=0.0004)
trigger_guard(BLUED, HY - 0.0411, HY - 0.0180, 0.0078, 0.0128, half_x=0.0024, thick=0.0018)
trigger(METAL, HY - 0.0320, 0.0078, length=0.0042)
# the rear grip: the icon's slanted handle 36 mm down from the housing, the fist round its top
GRIP2 = [(HY - 0.0220, 0.0000), (HY + 0.0060, 0.0000), (HY + 0.0150, 0.0160), (HY + 0.0145, 0.0300),
         (HY + 0.0060, 0.0400), (HY - 0.0050, 0.0372), (HY - 0.0140, 0.0200)]
profile_x(GRIP2, GRIP, half_x=0.0046, panel=DARK)
# the fore grip: the icon's long vertical handle, profiled (a bevelled slab with its dark plate) instead of the
# two plain boxes, the left palm on its top (SUPPORT at HY - 0.058, z +0.008)
FOREGRIP2 = [(HY - 0.0660, -0.0060), (HY - 0.0490, -0.0060), (HY - 0.0470, 0.0040), (HY - 0.0492, 0.0180),
             (HY - 0.0510, 0.0400), (HY - 0.0560, 0.0600), (HY - 0.0610, 0.0600), (HY - 0.0660, 0.0400),
             (HY - 0.0672, 0.0180), (HY - 0.0680, 0.0040)]
profile_x(FOREGRIP2, GRIP, half_x=0.0050, panel=DARK)
finish(bm, ["wpn_tank", "wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponRocket",
       os.path.join(out_dir, "wpn_2.glb"), dim=DIM2)

# ---- wpn_3: shocker (icon 088: a boxy body with a ribbed live emitter narrowing to the front; 1.84 mm/px) ---------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip", "wpn_coil"])
BLUED, METAL, DARK, GRIP, COIL = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"], M["wpn_coil"]
DIM3 = dict(muzzle=HY - 0.0756, width=0.0196, support=None)
# the grip: 27 mm below the body, leaning back to the butt as the icon's does (its rear strap at HY+19 mm, the butt
# reaching z 29 mm — the t742 outline ended at HY+12 / z 25.8, 5 px short of the icon's rear edge)
GRIP3 = [(HY - 0.0210, -0.0054), (HY + 0.0050, -0.0054), (HY + 0.0125, 0.0060), (HY + 0.0185, 0.0180),
         (HY + 0.0150, 0.0250), (HY + 0.0060, 0.0290), (HY + 0.0000, 0.0260), (HY - 0.0120, 0.0080)]
weapon_frame(BLUED, METAL, GRIP, -0.0054, 0.0060, HY - 0.0230, HY - 0.0080, HY - 0.0150, trigger_len=0.0060,
             grip_profile=GRIP3, grip_panel=DARK, grip_thick=0.0044)
# the body: the icon's rear top corner is stepped in — the top 9 mm of the body ends at HY+10 mm, the rest at HY+20
BODY3 = [(HY - 0.0479, -0.0330), (HY + 0.0100, -0.0330), (HY + 0.0100, -0.0243), (HY + 0.0203, -0.0243),
         (HY + 0.0203, -0.0054), (HY - 0.0479, -0.0054)]
profile_x(BODY3, BLUED, half_x=DIM3["width"] * 0.5, chamfer=0.0022, inset=0.0018, edge_steps=3)   # body
# The body was 9.2 mm wide with a 4.6 x 11 mm emitter: from the GTA2 camera that read as a thin plate, while the
# icon and the pickup frames show a fat, round generator tapering to a point. The body is now 19.6 mm across and
# the emitter keeps the same elliptical ratio as the body's flank (rx = 0.85 * rz), ending in a ball electrode.
# the emitter: the live core and the cage of rings around it (the icon's lit core shows between the ribs).
# Turn 767: the emitter is the icon's fat generator, not the needle the t742 cone had: half-height 10 mm at the
# shroud (rows 6..16), still 9.2 mm 16 mm ahead (col 5) and a blunt 7.6 mm tip (the ball). The old cone fell to
# 6.6 mm at HY-0.051 and 3 mm at HY-0.061, 1/3 under the icon's silhouette.
EMIT_Z = -0.0151
tube([(HY - 0.0479, 0.0094, 0.0110, HX, EMIT_Z), (HY - 0.0498, 0.0091, 0.0106, HX, EMIT_Z),
      (HY - 0.0512, 0.0085, 0.0100, HX, EMIT_Z)], METAL, sides=12)           # the shroud
tube([(HY - 0.0479, 0.0077, 0.0090, HX, EMIT_Z), (HY - 0.0620, 0.0078, 0.0092, HX, EMIT_Z),
      (HY - 0.0670, 0.0062, 0.0074, HX, EMIT_Z), (HY - 0.0710, 0.0040, 0.0047, HX, EMIT_Z)],
     COIL, sides=12)
for y, rx, rz in ((HY - 0.0536, 0.0086, 0.0102), (HY - 0.0582, 0.0085, 0.0100),
                  (HY - 0.0628, 0.0080, 0.0094), (HY - 0.0674, 0.0064, 0.0076)):
    tube([(y + 0.0013, rx, rz, HX, EMIT_Z), (y - 0.0013, rx, rz, HX, EMIT_Z)], METAL, sides=12)
ball(HY - 0.0722, EMIT_Z, 0.0038, 0.0040, COIL, sides=12)
bevel_box(HX - 0.0022, HX + 0.0022, HY - 0.0369, HY - 0.0314, -0.0354, -0.0330, DARK, 0.0005)   # front sight
bevel_box(HX - 0.0020, HX + 0.0020, HY - 0.0110, HY - 0.0048, -0.0356, -0.0330, DARK, 0.0005)   # the rear sight block
for y in (HY - 0.0443, HY - 0.0369):  # the live bands the body shows behind the emitter (proud all round the body)
    bevel_box(HX - 0.0102, HX + 0.0102, y, y + 0.0038, -0.0334, -0.0058, COIL, 0.0010)
bevel_box(HX - 0.0026, HX + 0.0026, HY + 0.0000, HY + 0.0111, -0.0356, -0.0330, METAL, 0.0006)  # the top knob
pin(HY - 0.0120, -0.0150, 0.0020, METAL, x=DIM3["width"] * 0.5, h=0.0006)     # the body's two side screws
pin(HY - 0.0260, -0.0150, 0.0020, METAL, x=DIM3["width"] * 0.5, h=0.0006)
for k in range(3):   # three cooling slots on each flank of the body behind the bands
    flank(0.0100, 0.0090, HY - 0.0324, HY - 0.0280, -0.0300 + k * 0.0046, -0.0274 + k * 0.0046, DARK)
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip", "wpn_coil"], "WeaponShocker",
       os.path.join(out_dir, "wpn_3.glb"), dim=DIM3)

# ---- wpn_4: molotov bottle (icon 089: a wide green bottle, a short neck, a leaning flame; 2.26 mm/px) ------------
M = start(["wpn_bottle", "wpn_rag", "wpn_flame", "wpn_label"])
GLASS, RAG, FLAME, LABEL = (M["wpn_bottle"], M["wpn_rag"], M["wpn_flame"], M["wpn_label"])
# The bottle: the body, a four-step shoulder (the icon's glass bending into the neck) and the neck to the lip.
# The body is 19.6 mm across at the old radius and sat on HZ = 0, right through the thumb and the back of the hand;
# its radius is now 0.0092 (13 mm at life size) and its axis stands at z +0.004 so it sits in the palm's grip
# channel (z -0.003..+0.0125 posed).
Z4 = HZ + 0.0040
tube([(HY - 0.0300, 0.0092, 0.0092, HX, Z4), (HY + 0.0176, 0.0092, 0.0092, HX, Z4),
      (HY + 0.0204, 0.0086, 0.0086, HX, Z4), (HY + 0.0232, 0.0066, 0.0066, HX, Z4),
      (HY + 0.0258, 0.0050, 0.0050, HX, Z4), (HY + 0.0286, 0.0046, 0.0046, HX, Z4),
      (HY + 0.0404, 0.0046, 0.0046, HX, Z4), (HY + 0.0420, 0.0058, 0.0058, HX, Z4),
      (HY + 0.0436, 0.0046, 0.0046, HX, Z4)], GLASS, sides=14)
# the moulded foot ring of the glass (a rolled base the bottle stands on, 0.35 mm proud)
tube([(HY - 0.0300, 0.00955, 0.00955, HX, Z4), (HY - 0.0280, 0.00955, 0.00955, HX, Z4),
      (HY - 0.0272, 0.0092, 0.0092, HX, Z4)], GLASS, sides=14)
# the label: a light paper band 0.6 mm proud of the glass (a capped ring, not a paper tube with both ends open);
# wpn_dark read as an almost black stripe and the label was invisible in the pickup
tube([(HY - 0.0120, 0.0098, 0.0098, HX, Z4), (HY + 0.0020, 0.0098, 0.0098, HX, Z4)], LABEL, sides=14)
# the rag: knotted round the neck, a swollen bead with a tail
tube([(HY + 0.0416, 0.0050, 0.0050, HX, Z4), (HY + 0.0440, 0.0062, 0.0062, HX, Z4),
      (HY + 0.0468, 0.0058, 0.0058, HX, Z4), (HY + 0.0492, 0.0038, 0.0038, HX, Z4)], RAG, sides=10)
# the flame: two tongues that start at the rag and curve over to one side (the icon's flame leans), built from
# stations whose centres walk sideways as the radius falls, so it is an arc and not a straight cone
tube([(HY + 0.0476, 0.0052, 0.0052, HX, Z4 + 0.0002), (HY + 0.0530, 0.0046, 0.0046, HX + 0.0012, Z4 + 0.0006),
      (HY + 0.0586, 0.0036, 0.0036, HX + 0.0030, Z4 + 0.0010), (HY + 0.0640, 0.0022, 0.0022, HX + 0.0050, Z4 + 0.0012),
      (HY + 0.0686, 0.0008, 0.0008, HX + 0.0068, Z4 + 0.0010)], FLAME, sides=8)
tube([(HY + 0.0476, 0.0036, 0.0036, HX + 0.0006, Z4 - 0.0004), (HY + 0.0520, 0.0030, 0.0030, HX + 0.0016, Z4 - 0.0006),
      (HY + 0.0564, 0.0020, 0.0020, HX + 0.0028, Z4 - 0.0006), (HY + 0.0600, 0.0007, 0.0007, HX + 0.0040, Z4 - 0.0004)],
     FLAME, sides=8)
finish(bm, ["wpn_bottle", "wpn_rag", "wpn_flame", "wpn_label"], "WeaponMolotov", os.path.join(out_dir, "wpn_4.glb"))

# ---- wpn_5: grenade (icon 090: the ribbed body with a wide cap, the spoon and the pin ring; 2.0 mm/px) ------------
M = start(["wpn_grenade", "wpn_blued", "wpn_metal", "wpn_dark"])
BODY, BLUED, METAL, DARK = M["wpn_grenade"], M["wpn_blued"], M["wpn_metal"], M["wpn_dark"]
# The body is 25 mm across — wider than the mitten of the ped's fist — and sits forward of the palm, so the
# pineapple shows round the fingers and out past the knuckles instead of disappearing inside the hand.
# The pineapple was 17.6 mm across on HZ = 0 (through thumb and back of hand); it is now 13 mm across and its axis
# sits at z +0.004 inside the palm's grip channel, like the bottle.
Z5 = HZ + 0.0040
tube([(HY - 0.0260, 0.0040, 0.0040, HX, Z5), (HY - 0.0246, 0.0076, 0.0076, HX, Z5),
      (HY - 0.0222, 0.0092, 0.0092, HX, Z5), (HY - 0.0204, 0.0084, 0.0084, HX, Z5),
      (HY - 0.0162, 0.0094, 0.0094, HX, Z5), (HY - 0.0144, 0.0084, 0.0084, HX, Z5),
      (HY - 0.0102, 0.0094, 0.0094, HX, Z5), (HY - 0.0084, 0.0084, 0.0084, HX, Z5),
      (HY - 0.0042, 0.0092, 0.0092, HX, Z5), (HY - 0.0024, 0.0082, 0.0082, HX, Z5),
      (HY + 0.0010, 0.0070, 0.0070, HX, Z5)], BODY, sides=12)   # the ribbed pineapple, round lobes (turn 831)
# the cap: a wide flat collar with the fuse stem on it
tube([(HY + 0.0010, 0.0068, 0.0068, HX, Z5), (HY + 0.0022, 0.0074, 0.0074, HX, Z5),
      (HY + 0.0052, 0.0074, 0.0074, HX, Z5), (HY + 0.0060, 0.0042, 0.0042, HX, Z5)], BLUED, sides=12)
tube([(HY + 0.0034, 0.0034, 0.0034, HX, Z5), (HY + 0.0080, 0.0028, 0.0028, HX, Z5)], METAL, sides=12)
flank(0.0030, 0.0020, HY + 0.0058, HY + 0.0084, Z5 - 0.0022, Z5 + 0.0022, METAL, c=0.0005)   # the hinge block
tube([(HY - 0.0260, 0.0040, 0.0040, HX, Z5), (HY - 0.0270, 0.0026, 0.0026, HX, Z5),
      (HY - 0.0278, 0.0022, 0.0022, HX, Z5)], DARK, sides=12)                                # the base plug
# the spoon: the icon's lever is a strap that leaves the hinge, bends over the cap's rim and runs down the flank of
# the pineapple — one outline (in the y/z side view) extruded 5.2 mm across, so it shows from the side instead of
# sinking into the body as the old 1.4 mm plate did
SPOON5 = [(HY + 0.0080, Z5 - 0.0022), (HY + 0.0072, Z5 - 0.0080), (HY - 0.0120, Z5 - 0.0096),
          (HY - 0.0132, Z5 - 0.0076), (HY + 0.0040, Z5 - 0.0064), (HY + 0.0072, Z5 - 0.0014)]
profile_x(SPOON5, METAL, half_x=0.0026, chamfer=0.0005, inset=0.0005)
# the pin ring: a closed octagonal torus beside the fuse (four plain blocks before)
torus(HY + 0.0053, Z5 - 0.0012, 0.0034, 0.0008, METAL, x=HX - 0.0046, seg=10, sides=5)
torus(HY + 0.0053, Z5 - 0.0012, 0.0012, 0.0010, DARK, x=HX - 0.0046, seg=10, sides=5)   # the pin eye on the hinge
finish(bm, ["wpn_grenade", "wpn_blued", "wpn_metal", "wpn_dark"], "WeaponGrenade", os.path.join(out_dir, "wpn_5.glb"))

# ---- wpn_6: shotgun (icon 091: barrel and magazine tube, a ribbed pump, the stock dropping; 2.39 mm/px) -----------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_wood", "wpn_brass"])
BLUED, METAL, DARK, WOOD, BRASS = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_wood"], M["wpn_brass"]
DIM6 = dict(muzzle=HY - 0.1324, width=0.0148, support=0.058)
# The grip and its butt: the wood leaves the receiver's rear underside, the right fist closes round the front part,
# and the handle below the fist is a straight grip with a vertical backstrap and a shorter drop than the wedge it
# used to be (the belly sloped back to HY+42 mm and down to z 0.0295 — the user: "bardziej prosta rękojeść",
# turn 496's handoff item 5). The front strap still meets the trigger guard's bow at (HY - 0.005, 0.0125) so the
# guard stays closed; the backstrap is flush with the receiver's rear face (HY + 0.0300).
# The receiver and the barrel sit 4 mm higher (-z) so the receiver ends in front of the thumb instead of inside it.
REC6_Z = -0.0040
# The grip's top edge and the guard's/trigger's top (z_top of weapon_frame) run up into the receiver's underside
# (0.0016 + REC6_Z = -0.0024): when the receiver moved up in turn 578 the wood and the trigger were left at
# +0.0020 / +0.0016 and hung 4.4 mm in the air under it. The top edge now sits at -0.0034, 1 mm inside the receiver,
# and the straight backstrap of turn 590 is unchanged.
WRIST6 = [(HY - 0.0150, -0.0034), (HY + 0.0280, -0.0034), (HY + 0.0300, 0.0050), (HY + 0.0300, 0.0205),
          (HY + 0.0265, 0.0245), (HY + 0.0060, 0.0245), (HY + 0.0010, 0.0210), (HY - 0.0050, 0.0125)]
weapon_frame(BLUED, METAL, WOOD, -0.0030, 0.0095, HY - 0.0274, HY - 0.0070, HY - 0.0177, trigger_len=0.0062,
             grip_profile=WRIST6, grip_thick=0.0052)
# the receiver: the icon's hump over the top (rows 0..2: 25 px long at the crown, its two ends sloping down to
# the receiver's top — the t742 slab was flat at the crown height across the whole length, 1 px high at the front
# and 3 px at the rear)
slab(HX - DIM6["width"] * 0.5, HX + DIM6["width"] * 0.5, HY - 0.0583, HY + 0.0300, -0.0300, -0.0024,
     BLUED, round_r=0.0030, segs=2, end=0.0012)                                                 # receiver
HUMP6 = [(HY - 0.0630, -0.0300), (HY - 0.0476, -0.0370), (HY + 0.0098, -0.0370), (HY + 0.0225, -0.0300)]
profile_x(HUMP6, BLUED, half_x=0.0056, chamfer=0.0018, inset=0.0014, edge_steps=3)            # the top rib / hump
BAR6_Z = -0.0186 + REC6_Z
tube([(HY - 0.0250, 0.0072, 0.0072, HX, BAR6_Z), (HY - 0.1324, 0.0072, 0.0072, HX, BAR6_Z)], BLUED, sides=12)
bore(DIM6["muzzle"], BAR6_Z, 0.0040, DARK, sides=12)
# the recoil pad line and the ejection port on the receiver, two pins beside the trigger
flank(0.0078, 0.0070, HY - 0.0260, HY - 0.0040, -0.0262, -0.0218, DARK, c=0.0005)
pin(HY + 0.0060, -0.0080, 0.0018, METAL, x=DIM6["width"] * 0.5, h=0.0006)
pin(HY + 0.0180, -0.0080, 0.0018, METAL, x=DIM6["width"] * 0.5, h=0.0006)
# the magazine tube: the icon's runs 2 px (6 mm) past the muzzle and 4 mm higher than the t742 tube, which left
# the barrel-to-tube gap 1 px wider than the icon's
tube([(HY - 0.0250, 0.0060, 0.0060, HX, -0.0074), (HY - 0.1350, 0.0060, 0.0060, HX, -0.0074)], BLUED, sides=12)
for y in (HY - 0.0745, HY - 0.1080):  # the two clamps: a rounded block spanning barrel and magazine tube
    slab(HX - 0.0060, HX + 0.0060, y, y + 0.0048, -0.0304, 0.0020, BLUED, round_r=0.0012, segs=2, end=0.0006)
    pin(y + 0.0024, -0.0140, 0.0014, METAL, x=0.0060, h=0.0005)      # its cross bolt
tube([(HY - 0.1350, 0.0064, 0.0064, HX, -0.0074), (HY - 0.1380, 0.0064, 0.0064, HX, -0.0074)], BRASS, sides=12)
# the pump fore-end at the support point: three ribs, thickened downward (+z) so the left palm's SUPPORT point lies
# on it instead of 4.3 mm under it
PUMP6_Z = -0.0049
tube([(HY - 0.0274, 0.0088, 0.0096, HX, PUMP6_Z), (HY - 0.0330, 0.0108, 0.0140, HX, PUMP6_Z),
      (HY - 0.0400, 0.0092, 0.0112, HX, PUMP6_Z), (HY - 0.0470, 0.0108, 0.0140, HX, PUMP6_Z),
      (HY - 0.0540, 0.0092, 0.0112, HX, PUMP6_Z), (HY - 0.0610, 0.0108, 0.0140, HX, PUMP6_Z),
      (HY - 0.0679, 0.0088, 0.0096, HX, PUMP6_Z)], WOOD, sides=12)
bevel_box(HX - 0.0060, HX + 0.0060, HY + 0.0300, HY + 0.0327, 0.0050, 0.0245, DARK, 0.0008)   # the butt plate
bevel_box(HX - 0.0012, HX + 0.0012, HY - 0.1264, HY - 0.1192, -0.0320, -0.0298, BRASS, 0.0004)  # front bead
bevel_box(HX - 0.0022, HX + 0.0022, HY - 0.0100, HY + 0.0020, -0.0373, -0.0365, DARK, 0.0003)   # loading port
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_wood", "wpn_brass"], "WeaponShotgun",
       os.path.join(out_dir, "wpn_6.glb"), dim=DIM6)

# ---- wpn_7: electro baton (icon 092: a thick ribbed handle, a collar, the live coil and the tip; 1.63 mm/px) ------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_coil", "wpn_brass"])
BLUED, METAL, DARK, COIL, BRASS = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_coil"], M["wpn_brass"]
# The baton's axis sits at z +0.0055, in the palm's grip channel: on HZ = 0 the 5.3 mm handle hooked the thumb and
# left half a centimetre of air to the closed fingers.
CZ7 = HZ + 0.0055
# Turn 767: the handle's base 14.4 mm and its ribs 15.6 mm (the icon's handle is 9 rows = 14.7 mm; the 16.8 mm ribs
# added a row above and below the handle's silhouette), the guard disc 18 mm across (the icon's collar is 11 rows,
# the old 23.2 mm disc was 3 rows taller than anything in the icon) and the tip 6.5 mm shorter (the icon's shaft
# ends at col 0, the dome reached 4 px past it)
tube([(HY + 0.0335, 0.0070, 0.00666, HX, CZ7), (HY + 0.0355, 0.0074, 0.00704, HX, CZ7),
      (HY + 0.0372, 0.0068, 0.00647, HX, CZ7)], BRASS, sides=12)                               # the pommel
# The handle carries three ribbed bands (the icon's ribbed handle; the old handle was a smooth cylinder): the ribs
# swell the tube at three points so the shading breaks at every edge (the tube's 35-degree crease split).
tube([(HY + 0.0335, 0.0070, 0.0070, HX, CZ7), (HY + 0.0298, 0.0070, 0.0070, HX, CZ7),
      (HY + 0.0284, 0.0074, 0.0074, HX, CZ7), (HY + 0.0264, 0.0074, 0.0074, HX, CZ7),
      (HY + 0.0250, 0.0070, 0.0070, HX, CZ7), (HY + 0.0160, 0.0070, 0.0070, HX, CZ7),
      (HY + 0.0146, 0.0074, 0.0074, HX, CZ7), (HY + 0.0126, 0.0074, 0.0074, HX, CZ7),
      (HY + 0.0112, 0.0070, 0.0070, HX, CZ7), (HY + 0.0010, 0.0070, 0.0070, HX, CZ7),
      (HY - 0.0004, 0.0074, 0.0074, HX, CZ7), (HY - 0.0024, 0.0074, 0.0074, HX, CZ7),
      (HY - 0.0038, 0.0070, 0.0070, HX, CZ7), (HY - 0.0150, 0.0070, 0.0070, HX, CZ7),
      (HY - 0.0260, 0.0068, 0.0068, HX, CZ7), (HY - 0.0335, 0.0068, 0.0068, HX, CZ7)], DARK, sides=12)
for y in (HY + 0.0205, HY + 0.0060):   # two steel ferrule rings between the ribs
    tube([(y + 0.0004, 0.0075, 0.0075, HX, CZ7), (y - 0.0004, 0.0075, 0.0075, HX, CZ7)], METAL, sides=12)
# the guard: a steel disc between the handle and the shaft (the old collar was 9 mm across, a narrow ring)
tube([(HY - 0.0325, 0.0074, 0.00704, HX, CZ7), (HY - 0.0340, 0.0090, 0.00856, HX, CZ7),
      (HY - 0.0368, 0.0090, 0.00856, HX, CZ7), (HY - 0.0384, 0.0070, 0.00666, HX, CZ7)], METAL, sides=12)
tube([(HY - 0.0384, 0.0048, 0.0048, HX, CZ7), (HY - 0.0655, 0.0046, 0.0046, HX, CZ7),
      (HY - 0.0705, 0.0040, 0.0040, HX, CZ7), (HY - 0.0725, 0.0030, 0.0030, HX, CZ7)], BLUED, sides=12)  # shaft
ball(HY - 0.0747, CZ7, 0.0038, 0.0042, COIL, sides=12)                         # the rounded glowing electrode dome
# the discharge zone: three compact turns at the end of the shaft, framed by a steel ring at each end so the
# glowing coil does not run the whole shaft from the collar
coil(HY - 0.0384, HY - 0.0650, 0.0080, 0.0088, COIL, bumps=4, sides=12, cz=CZ7)
for y in (HY - 0.0654,):
    tube([(y + 0.0012, 0.0068, 0.0068, HX, CZ7), (y - 0.0012, 0.0068, 0.0068, HX, CZ7)], METAL, sides=12,
         cap=(True, True))
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_coil", "wpn_brass"], "WeaponBaton",
       os.path.join(out_dir, "wpn_7.glb"))

# ---- wpn_8: flamethrower (icon 093, 1.74 mm/px) ------------------------------------------------------------------
# Rebuilt from the icon's own pixel spans (y = 0.0610 + col * 0.001743, z = -0.0472 + row * 0.001743, so the fist at
# HY is column 59): rows 4..15 / cols 1..46 the shroud (a tube 21 mm tall, the vent slots on both flanks at rows
# 7..9, the nozzle a small tube under its nose at rows 11..13 / col 0); rows 16..21 / cols 5..46 the belly tank, its
# nose a wedge under the shroud tapering forward (rows 16..17 at cols 5..10); rows 22..25 / cols 22..36 the dome
# under the tank — the top of the fore grip, carried down to the left palm (SUPPORT, HY - 58 mm and z +8 mm, is on
# it); rows 4..15 / cols 45..69 the receiver with its lighter flank band (rows 7..9, cols 47..64); rows 1..3 /
# cols 45..65 the gas pipe on the top rail and its valve block (row 0, cols 54..61); rows 16..22 / cols 48..56 the
# trigger guard; rows 23..33 / cols 55..69 the slanted rear grip, carried down to z +22.5 mm so the fist (z +-8 mm)
# does not swallow it. No pilot flame and no boxy body: the old model was a 57 mm box for the whole gun, the belly
# tank a plank and the hose crossing over the top of the body.
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_tank", "wpn_hose", "wpn_grip"])
BLUED, METAL, DARK, TANK, HOSE, GRIP = (M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_tank"], M["wpn_hose"],
                                        M["wpn_grip"])
DESIGN_Z = 0.021   # the icon-row lift, part of the coordinates now (was a vertex shift after the build)
DIM8 = dict(muzzle=HY - 0.1030, width=0.0172, support=0.058)
# the shroud: the icon's long front tube (rows 4..15), 21 mm tall and 16 mm across in x, its nose bevelled
SHROUD_Z = -0.0316
tube([(HY - 0.1013, 0.0074, 0.00742, HX, SHROUD_Z), (HY - 0.0985, 0.0100, 0.00989, HX, SHROUD_Z),
      (HY - 0.0180, 0.0100, 0.00989, HX, SHROUD_Z)], BLUED, sides=16)
# the nozzle: a short tube under the shroud's nose (rows 11..13, col 0), its bore the dark mouth
NOZZLE_Z = -0.0263
tube([(DIM8["muzzle"], 0.0026, 0.0026, HX, NOZZLE_Z), (HY - 0.0990, 0.0028, 0.0028, HX, NOZZLE_Z)], METAL, sides=12)
bore(DIM8["muzzle"], NOZZLE_Z, 0.0019, DARK, sides=12)
for k in range(4):   # the vent slots along the shroud's flanks (rows 7..9, cols 4..30)
    y = HY - 0.0880 + k * 0.0080
    flank(0.0102, 0.0092, y, y + 0.0026, -0.0352, -0.0320, DARK)
# the belly tank: rows 16..21 under the shroud (its underside is at row 21, 11 mm below the shroud's), the nose a
# wedge that hugs the shroud's underside forward to col 5 (rows 16..17 at cols 5..10 of the icon)
TANK_Z = -0.0159
RZ8 = 0.0053
tube([(HY - 0.0943, 0.0030, 0.0015, HX, -0.0205), (HY - 0.0891, 0.0052, 0.0029, HX, -0.0198),
      (HY - 0.0838, 0.0066, 0.0042, HX, -0.0180), (HY - 0.0786, 0.0074, RZ8 * 0.951, HX, TANK_Z),
      (HY - 0.0180, 0.0074, RZ8 * 0.951, HX, TANK_Z)], TANK, sides=12)
# the fore grip: the dome under the tank (rows 22..25, cols 22..36) narrowing to a compact grip the left palm
# closes on. After the +0.021 lift (DESIGN_Z) these are design z -0.0205..+0.0020, i.e. the grip runs from inside
# the belly tank (0.0005) down to +0.023 — short, with the SUPPORT point (z +0.0080) on it. The old outline ran
# down to 0.0395 with the palm landing on the tank above it.
FOREGRIP8 = [(HY - 0.0646, -0.0205), (HY - 0.0402, -0.0205), (HY - 0.0402, -0.0090), (HY - 0.0471, -0.0036),
             (HY - 0.0490, 0.0020), (HY - 0.0580, 0.0020), (HY - 0.0559, -0.0036), (HY - 0.0645, -0.0090)]
profile_x(FOREGRIP8, GRIP, half_x=0.0050, panel=DARK)
# the receiver: the rear block (rows 4..15, cols 45..69) and the lighter band on its flank (rows 7..9, cols 47..64).
# Turn 767: the icon's row 3 ends at col 65 (the block's rear top corner only reaches row 4), so the block's rear
# 8 mm (cols 65..69) sits 2 mm lower than the nose that carries the top rail
slab(HX - DIM8["width"] * 0.5, HX + DIM8["width"] * 0.5, HY - 0.0246, HY + 0.0090, -0.0425, -0.0211, BLUED,
     round_r=0.0032, segs=2, end=0.0012)
slab(HX - DIM8["width"] * 0.5, HX + DIM8["width"] * 0.5, HY + 0.0085, HY + 0.0173, -0.0403, -0.0211, BLUED,
     round_r=0.0032, segs=2, end=0.0012)
flank(0.0068, 0.0060, HY - 0.0190, HY + 0.0080, -0.0352, -0.0316, TANK, c=0.0005)
pin(HY - 0.0070, -0.0292, 0.0018, METAL, x=DIM8["width"] * 0.5, h=0.0006)   # the receiver's two side screws
pin(HY + 0.0030, -0.0292, 0.0018, METAL, x=DIM8["width"] * 0.5, h=0.0006)
# the top rail over the shroud (row 3, cols 33..45) and the gas pipe on it (rows 1..3, cols 45..64)
bevel_box(HX - 0.0030, HX + 0.0030, HY - 0.0460, HY - 0.0245, -0.0425, -0.0403, BLUED, 0.0006)
PIPE_Z = -0.0438
tube([(HY - 0.0250, 0.0016, 0.0016, HX, PIPE_Z), (HY - 0.0215, 0.0019, 0.0019, HX, PIPE_Z),
      (HY + 0.0060, 0.0019, 0.0019, HX, PIPE_Z), (HY + 0.0087, 0.0016, 0.0016, HX, PIPE_Z)], TANK, sides=12)
bevel_box(HX - 0.0018, HX + 0.0018, HY - 0.0089, HY + 0.0033, -0.0475, -0.0445, METAL, 0.0004)
# the hose: the icon's diagonal (col 46, row 5 -> col 31, row 24) from the receiver's nose down across the belly tank
# to the fore grip's neck — on BOTH flanks (x = HX -/+ 7.8 mm): the icon draws it on one side only, and the pickup
# seen from the other flank looked bare
for hx in (HX - 0.0078, HX + 0.0078):
    tube([(HY - 0.0230, 0.0016, 0.0016, hx, -0.0400), (HY - 0.0315, 0.0016, 0.0016, hx, -0.0270),
          (HY - 0.0400, 0.0016, 0.0016, hx, -0.0140), (HY - 0.0470, 0.0016, 0.0016, hx, -0.0040)], HOSE, sides=8)
# the rear grip: the icon's slanted handle (rows 23..33, cols 55..69) — front strap sloping back, the rear edge
# nearly upright, the butt rounded — carried down to z +22.5 mm (14 mm of it shows under the fist), with the guard
# and the trigger ahead of it
GRIP8 = [(HY - 0.0090 - 0.0060, -0.0260), (HY + 0.0170 - 0.0060, -0.0260), (HY + 0.0175 - 0.0060, -0.0080),
         (HY + 0.0160 - 0.0060, 0.0100), (HY + 0.0125 - 0.0060, 0.0200), (HY + 0.0065 - 0.0060, 0.0225),
         (HY + 0.0015 - 0.0060, 0.0180), (HY - 0.0035 - 0.0060, 0.0020), (HY - 0.0060 - 0.0060, -0.0110),
         (HY - 0.0080 - 0.0060, -0.0170)]
weapon_frame(BLUED, METAL, GRIP, -0.0250, -0.0105, HY - 0.0193, HY - 0.0054, HY - 0.0130, trigger_len=0.0110,
             grip_profile=GRIP8, grip_panel=DARK, grip_thick=0.0048)
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_tank", "wpn_hose", "wpn_grip"], "WeaponFlamethrower",
       os.path.join(out_dir, "wpn_8.glb"), dim=DIM8)
DESIGN_Z = 0.0

# ---- wpn_9: silenced smg (icon 094: the smg's receiver with a knurled collar and a fat can on its muzzle;
# 2.75 mm/px) -----------------------------------------------------------------------------------------------------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"])
BLUED, METAL, DARK, GRIP = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"]
DIM9 = dict(muzzle=HY - 0.1555, width=0.0140, support=0.058)
# the grip: the icon's slanted handle behind the magazine — it leaves the frame at y HY-0.019 (col 49) 13 mm under
# the receiver, bulges back to HY+0.016 at z 0.022..0.032 (col 62) and its butt is cut at z 0.0385 (row 30). The
# t742 pass had cut it to 22 mm looking at the "T" of the forward magazine, but the icon's handle runs the full
# 38 mm below the receiver, about the length of the smg's own grip.
GRIP9 = [(HY - 0.0210, -0.0060), (HY + 0.0080, -0.0060), (HY + 0.0135, 0.0090), (HY + 0.0164, 0.0220),
         (HY + 0.0158, 0.0320), (HY + 0.0030, 0.0385), (HY - 0.0030, 0.0385), (HY - 0.0058, 0.0350),
         (HY - 0.0110, 0.0242), (HY - 0.0167, 0.0159), (HY - 0.0194, 0.0132)]
weapon_frame(BLUED, METAL, GRIP, -0.0060, 0.0132, HY - 0.0450, HY - 0.0194, HY - 0.0375, trigger_len=0.0065,
             grip_profile=GRIP9, grip_panel=DARK, grip_thick=0.0044)
# the receiver: the icon's body runs from the collar (col 29) to the rear face (col 63) — 93 mm, not the 121 mm the
# t742 pass had (which pushed the rear 3 px past the icon and left the collar as a 6 mm ring)
slab(HX - DIM9["width"] * 0.5, HX + DIM9["width"] * 0.5, HY - 0.0758, HY + 0.0178, -0.0308, -0.0060, BLUED,
     round_r=0.0032, segs=2, end=0.0012)                                                        # receiver
slab(HX - 0.0060, HX + 0.0060, HY - 0.0813, HY + 0.0178, -0.0418, -0.0308, BLUED, round_r=0.0019, segs=2,
     end=0.0008)                                                                              # the raised rear top
bevel_box(HX - 0.0030, HX + 0.0030, HY - 0.0045, HY + 0.0038, -0.0445, -0.0418, DARK, 0.0005)  # rear sight
flank(0.0078, 0.0066, HY - 0.0260, HY - 0.0150, -0.0395, -0.0355, METAL, c=0.0006)          # cocking knob
pin(HY - 0.0640, -0.0112, 0.0018, METAL, x=DIM9["width"] * 0.5, h=0.0006)   # the receiver's two rivets
pin(HY - 0.0100, -0.0112, 0.0018, METAL, x=DIM9["width"] * 0.5, h=0.0006)
# the suppressor: the icon's knurled collar (10 px long, 28 mm across — rows 2..12, the tallest thing in front of
# the receiver) sits between the receiver's face and the 18.4 mm can, and the whole axis rides on z -0.0253, level
# with the icon's can (the t742 job had it 2 px low and joined by a 6 mm ring)
SUPP9_Z = -0.0253
tube([(HY - 0.0758, 0.0132, 0.0132, HX, SUPP9_Z), (HY - 0.0770, 0.0148, 0.0148, HX, SUPP9_Z),
      (HY - 0.0800, 0.0148, 0.0148, HX, SUPP9_Z), (HY - 0.0808, 0.0134, 0.0134, HX, SUPP9_Z),
      (HY - 0.0832, 0.0148, 0.0148, HX, SUPP9_Z), (HY - 0.0840, 0.0134, 0.0134, HX, SUPP9_Z),
      (HY - 0.0864, 0.0148, 0.0148, HX, SUPP9_Z), (HY - 0.0880, 0.0148, 0.0148, HX, SUPP9_Z),
      (HY - 0.0985, 0.0148, 0.0148, HX, SUPP9_Z), (HY - 0.1000, 0.0112, 0.0112, HX, SUPP9_Z),
      (HY - 0.1005, 0.0092, 0.0092, HX, SUPP9_Z)], METAL, sides=12)
tube([(HY - 0.1005, 0.0092, 0.0092, HX, SUPP9_Z), (HY - 0.1455, 0.0092, 0.0092, HX, SUPP9_Z),
      (HY - 0.1495, 0.0088, 0.0088, HX, SUPP9_Z), (HY - 0.1523, 0.0084, 0.0084, HX, SUPP9_Z)], BLUED, sides=12)
# the end ring: a steel lip at the mouth, the same 18 mm across as the can (a slimmer ring left the can's last
# 3 mm and the two silhouette rows above and below it empty)
tube([(HY - 0.1523, 0.0085, 0.0085, HX, SUPP9_Z), (HY - 0.1535, 0.0090, 0.0090, HX, SUPP9_Z),
      (HY - 0.1555, 0.0090, 0.0090, HX, SUPP9_Z)], METAL, sides=12)
bore(DIM9["muzzle"], SUPP9_Z, 0.0046, DARK, sides=12)
magazine_hanging(BLUED, DARK, -0.0060, 0.0650, HY - 0.0675, HY - 0.0480, lean=0.0008, half_x=0.0044, base=0.0032)
WELL9 = [(HY - 0.0778, -0.0060), (HY - 0.0432, -0.0060), (HY - 0.0462, 0.0120), (HY - 0.0744, 0.0120)]
profile_x(WELL9, BLUED, half_x=0.0064, chamfer=0.0008, inset=0.0008)
flank(0.0074, 0.0068, HY - 0.0350, HY - 0.0180, -0.0292, -0.0252, METAL, c=0.0005)        # ejection port
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponSilencedSmg",
       os.path.join(out_dir, "wpn_9.glb"), dim=DIM9)

# ---- wpn_10: dual pistol (icon 095: the paired long-slide automatics — one model, a pistol in each hand) ---------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"])
BLUED, METAL, DARK, GRIP = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"]
# The icon is two pistols held crossed. The renderer puts this one model in both fists (weapon_type 10 draws it
# with the right hand's matrix and again mirrored with the left's, models3d_draw.cpp), so it is one of the pair:
# the long slide (38 px of the icon, 83 mm), the frame rail under it, the guard just ahead of the grip, the hammer,
# the beavertail and the slanted handle. There is no forward magazine — the block the earlier turns took for one
# is the second pistol's own frame.
# The handle is 45 mm below the frame (the pistol's is 19): a long straight grip with a flat butt, so the pair does
# not read as two of wpn_0 from above.
DIM10 = dict(muzzle=HY - 0.0724, width=0.0118, support=None)
GRIP10 = [(HY - 0.0210, -0.0062), (HY + 0.0070, -0.0062), (HY + 0.0152, 0.0140), (HY + 0.0164, 0.0280),
          (HY + 0.0164, 0.0430), (HY - 0.0030, 0.0452), (HY - 0.0126, 0.0280), (HY - 0.0180, 0.0080)]
weapon_frame(BLUED, METAL, GRIP, -0.0062, 0.0080, HY - 0.0300, HY - 0.0180, HY - 0.0240, trigger_len=0.0052,
             grip_profile=GRIP10, grip_panel=DARK, grip_thick=0.0044)
slab(HX - 0.0054, HX + 0.0054, HY - 0.0500, HY + 0.0246, -0.0062, -0.0024, BLUED, round_r=0.0015, segs=2,
     end=0.0008)                                                                               # frame
slab(HX - DIM10["width"] * 0.5, HX + DIM10["width"] * 0.5, HY - 0.0605, HY + 0.0227, -0.0270, -0.0062, BLUED,
     round_r=0.0030, segs=2, end=0.0010)                                                        # long slide
slab(HX - 0.0048, HX + 0.0048, HY - 0.0300, HY + 0.0220, -0.0310, -0.0270, BLUED, round_r=0.0012, segs=2,
     end=0.0008)                                                                               # top rib
# the compensator: 12 mm ahead of the slide, 1.7 mm proud of it, its nose bevelled and two dark ports on top —
# the mark that tells the paired pistols apart from the service pistol at a glance
COMP10 = [(HY - 0.0605, -0.0304), (HY - 0.0700, -0.0282), (HY - 0.0724, -0.0256), (HY - 0.0724, -0.0108),
          (HY - 0.0700, -0.0094), (HY - 0.0605, -0.0094)]
profile_x(COMP10, METAL, half_x=0.0059, chamfer=0.0018, inset=0.0014, edge_steps=3)
# the two gas ports sit IN the compensator's top slope (the old DARK blocks lay flat at z -0.0312..-0.0302 on a
# DARK compensator — the first floated 2 mm over the nose and the pair was invisible)
for k in range(2):
    y0 = HY - 0.0682 + k * 0.0032
    zs = -0.0304 + 0.0022 * ((HY - 0.0605 - y0) / 0.0095)   # the slope's height at the port's rear edge
    bevel_box(HX - 0.0026, HX + 0.0026, y0, y0 + 0.0018, zs - 0.0001, zs + 0.0009, DARK, 0.0003)
bore(DIM10["muzzle"], -0.0172, 0.0026, DARK)
sights(DARK, HY + 0.0120, HY - 0.0560, -0.0310, -0.0270, rear_half=0.0032)
wedge(HY + 0.0227, HY + 0.0280, (HX - 0.0016, HX + 0.0016, -0.0232, -0.0178),
      (HX - 0.0012, HX + 0.0012, -0.0218, -0.0186), BLUED)                                  # the hammer spur
wedge(HY + 0.0200, HY + 0.0300, (HX - 0.0036, HX + 0.0036, -0.0096, -0.0050),
      (HX - 0.0022, HX + 0.0022, -0.0086, -0.0058), BLUED)                                  # the beavertail
flank(0.0064, 0.0058, HY - 0.0330, HY - 0.0240, -0.0250, -0.0202, METAL, c=0.0004)        # ejection port
flank(0.0066, 0.0058, HY - 0.0280, HY - 0.0140, -0.0210, -0.0182, METAL, c=0.0004)         # slide stop
pin(HY - 0.0400, -0.0043, 0.0010, METAL, x=0.0054, h=0.0005)      # the take-down pin on the frame
pin(HY - 0.0165, 0.0022, 0.0013, METAL, x=0.0044, h=0.0005)      # the magazine release
pin(HY - 0.0080, 0.0140, 0.0016, DARK, x=0.0044, h=0.0004)       # the grip screw
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponDualPistol",
       os.path.join(out_dir, "wpn_10.glb"), dim=DIM10)

print("@@SUMMARY@@" + json.dumps({
    "budget": BUDGET, "total_tris": sum(t[1] for t in TOTALS), "max_tris": max(t[1] for t in TOTALS),
    "weapons": [{"file": f, "tris": t, "verts": v, "materials": m, "used": u} for f, t, v, m, u in TOTALS]}))
