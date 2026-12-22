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
BUDGET = 700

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
}
ROUGHNESS = {"wpn_metal": 0.36, "wpn_blued": 0.30, "wpn_dark": 0.55, "wpn_grip": 0.78, "wpn_wood": 0.62,
             "wpn_brass": 0.30, "wpn_bottle": 0.14, "wpn_rag": 0.90, "wpn_flame": 0.85, "wpn_coil": 0.25,
             "wpn_grenade": 0.62, "wpn_tank": 0.50, "wpn_hose": 0.85}
METALLIC = {"wpn_metal": 0.70, "wpn_blued": 0.72, "wpn_dark": 0.25, "wpn_grip": 0.0, "wpn_wood": 0.0,
            "wpn_brass": 0.85, "wpn_bottle": 0.05, "wpn_rag": 0.0, "wpn_flame": 0.0, "wpn_coil": 0.55,
            "wpn_grenade": 0.12, "wpn_tank": 0.35, "wpn_hose": 0.0}


def to_blender(p):
    """glTF/ped-rest space (x lateral, y up, z depth) -> Blender (Z up, -Y forward)."""
    return Vector((p[0], -p[2], p[1]))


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


@part("slab")
def slab(x0, x1, y0, y1, z0, z1, material, chamfer=0.0, smooth=False):
    """An axis-aligned block along the barrel (y). With `chamfer` its four long edges are cut and the cross-section is
    an octagon (28 tris, the bevel that catches the light along a slide or a receiver); without, a plain box (12).
    The old full chamfer rounded all twelve edges and spent 56 tris — 28 of them in sub-millimetre corner triangles
    nobody can see on a body 200 px tall."""
    cx, cy, cz = (x0 + x1) * 0.5, (y0 + y1) * 0.5, (z0 + z1) * 0.5
    hx, hy, hz = (x1 - x0) * 0.5, (y1 - y0) * 0.5, (z1 - z0) * 0.5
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


@part("tube")
def tube(stations, material, sides=8, cap=(False, True), smooth=True):
    """A tube along the barrel's own axis (-y). A station is (y, rx, rz) — an ellipse across x and z — or
    (y, rx, rz, cx, cz) to offset that ring's centre (a stock that drops at the butt, a tube hung under the bore).
    `cap` defaults to (start open, end closed): a tube's rear end is almost always inside the body it leaves, and a
    cap buried in the receiver is a hidden face. `sides` 8 is enough for anything thinner than 6 mm."""
    loops = []
    centres = []
    for station in stations:
        y, rx, rz = station[0], station[1], station[2]
        cx = station[3] if len(station) > 3 else HX
        cz = station[4] if len(station) > 4 else HZ
        centres.append(Vector((cx, y, cz)))
        loop = []
        for i in range(sides):
            a = 2.0 * math.pi * i / sides
            loop.append(bm.verts.new(to_blender((cx + rx * math.cos(a), y, cz + rz * math.sin(a)))))
        loops.append(loop)
    for k in range(len(loops) - 1):
        a, b = loops[k], loops[k + 1]
        for i in range(sides):
            j = (i + 1) % sides
            # The outward side of a ring facet is its radial direction at the middle angle of the facet — robust
            # for a displaced or swelling station, where a face-centre-minus-centre test is not.
            am = 2.0 * math.pi * (i + 0.5) / sides
            add_face([a[i], a[j], b[j], b[i]], material, Vector((math.cos(am), 0.0, math.sin(am))), smooth)
    # The caps face away from the tube's own length: the stations run rear-to-front (decreasing y) on every gun
    # except a bottle or a scope tube that was listed the other way round, and a forced -y cap on those faced into
    # the object (a dark backface on a double-sided material, a culled hole on a single-sided one).
    forward = Vector((0.0, 1.0 if stations[-1][0] < stations[0][0] else -1.0, 0.0))
    if cap[0]:
        add_face(list(reversed(loops[0])), material, forward, False)
    if cap[1]:
        add_face(list(loops[-1]), material, Vector((-forward.x, -forward.y, -forward.z)), False)


@part("coil")
def coil(y0, y1, r_core, r_peak, material, bumps=3, sides=8, cx=HX, cz=HZ, rx_scale=1.0):
    """A live coil: one corrugated tube — the radius swells and falls `bumps` times between y0 and y1 — instead of
    three or four separate collars ('tyres' with a sharp step at each end). One tube, 8 sides, ~2·bumps·sides tris."""
    stations = []
    steps = bumps * 2
    for k in range(steps + 1):
        t = k / float(steps)
        y = y0 + (y1 - y0) * t
        r = r_core + (r_peak - r_core) * (0.5 - 0.5 * math.cos(2.0 * math.pi * bumps * t))
        stations.append((y, r, r, cx, cz))
    tube(stations, material, sides=sides, cap=(False, False))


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
def profile_x(profile, material, half_x=0.0045, chamfer=0.0012, inset=0.0012, panel=None, panel_scale=0.80,
              panel_out=0.00035, x=HX, smooth=False):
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
    shrunk = _outline_offset(pts, inset)
    rings = [ring(shrunk, x - half_x), ring(pts, x - half_x + chamfer), ring(pts, x + half_x - chamfer),
             ring(shrunk, x + half_x)]
    # the outward side of each outline edge (a counter-clockwise outline in (y, z): the outward normal of (dy, dz)
    # is (dz, -dy)); the bevel bands lean outwards in x as well as along that normal
    outwards = []
    for i in range(len(pts)):
        y0, z0 = pts[i]
        y1, z1 = pts[(i + 1) % len(pts)]
        length = math.hypot(y1 - y0, z1 - z0) or 1.0
        outwards.append(((z1 - z0) / length, -(y1 - y0) / length))
    band_x = (-1.0, 0.0, 1.0)
    for k in range(3):
        a, b = rings[k], rings[k + 1]
        for i in range(len(pts)):
            j = (i + 1) % len(pts)
            oy, oz = outwards[i]
            add_face([a[i], a[j], b[j], b[i]], material, Vector((band_x[k], oy, oz)), smooth)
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
        for sx in (-1.0, 1.0):
            verts = ring(plate, x + sx * (half_x + panel_out))
            caps.append(add_face(verts if sx > 0.0 else list(reversed(verts)), panel, Vector((sx, 0.0, 0.0)), False))
    # The end caps are concave N-gons on the spoon, the fore grip and the frame: ear-clip them here so the software
    # rasterisers and the export cannot triangulate them with a wrong fan (the blender triangulates on export either
    # way, the triangle count does not change).
    bmesh.ops.triangulate(bm, faces=caps, quad_method='BEAUTY', ngon_method='EAR_CLIP')


@part("guard")
def trigger_guard(material, y_front, y_back, z_top, z_bottom, half_x=0.0025, thick=0.0020):
    """The trigger guard: a strap in front of the trigger at `y_front` and the bow under it running back to the
    grip at `y_back`, from the frame's underside `z_top` down to `z_bottom`. Two plain boxes."""
    plain_box(HX - half_x, HX + half_x, y_front, y_front + thick, z_top, z_bottom, material)
    plain_box(HX - half_x, HX + half_x, y_front, y_back, z_bottom - thick, z_bottom, material)


@part("trigger")
def trigger(material, y, z_top, length=0.0060, half_x=0.0014):
    plain_box(HX - half_x, HX + half_x, y - 0.0017, y + 0.0017, z_top, z_top + length, material)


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
    """A box magazine under the gun at the support point: a tapered block leaning a little forward towards its base
    plate, which is a flat box on the end. `lean` is how far the base is pulled forward (-y)."""
    wedge_z(top_z, bottom_z - base, (HX - half_x, HX + half_x, y0, y1),
            (HX - half_x, HX + half_x, y0 - lean, y1 - lean), material)
    plain_box(HX - half_x - 0.0004, HX + half_x + 0.0004, y0 - lean - 0.0010, y1 - lean + 0.0010, bottom_z - base,
              bottom_z, body_material)


@part("sights")
def sights(material, y_rear, y_front, z_rear, z_front=None, rear_half=0.0040, mid=0.0018, rear_len=0.0040,
           front_len=0.0030):
    """A rear notch and a front post, each standing on the surface it sits on (`z_rear` the slide's or receiver's
    top, `z_front` the barrel's or suppressor's where that is the higher one): three plain boxes."""
    if z_front is None:
        z_front = z_rear
    plain_box(HX - rear_half, HX - mid, y_rear, y_rear + rear_len, z_rear - 0.0022, z_rear, material)
    plain_box(HX + mid, HX + rear_half, y_rear, y_rear + rear_len, z_rear - 0.0022, z_rear, material)
    plain_box(HX - 0.0011, HX + 0.0011, y_front, y_front + front_len, z_front - 0.0020, z_front, material)


@part("flank")
def flank(x_hi, x_lo, y0, y1, z0, z1, material):
    """The same detail on both flanks of a gun: the game looks down on a walking body from every side, so a slide
    stop or an ejection port on one flank only is half the time a blank plate (a port sits on the top instead:
    `plain_box` across the slide)."""
    plain_box(HX + x_lo, HX + x_hi, y0, y1, z0, z1, material)
    plain_box(HX - x_hi, HX - x_lo, y0, y1, z0, z1, material)


@part("bore")
def bore(y, z, r, material, sides=8, x=None, depth=0.0006):
    """The dark mouth of the barrel on a squared or flat muzzle: a disc a hair in front of the face it sits in, so
    the front of the slide or the tube reads as an opening rather than a flat plate."""
    x = HX if x is None else x
    tube([(y + depth, r, r, x, z), (y, r, r, x, z)], material, sides=sides, cap=(False, True))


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


def finish(bm, names, name, out_glb, dim=None):
    me = bpy.data.meshes.new(name)
    # The design space the weapons are drawn in -> life size in the ped's hand (SCALE, about the fist).
    anchor = to_blender((HX, HY, HZ))
    for v in bm.verts:
        v.co = anchor + (v.co - anchor) * SCALE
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

        palm = Vector((SUPPORT_POSED[0], -SUPPORT_POSED[2], SUPPORT_POSED[1]))  # game -> Blender (x, -z, y)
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
GRIP0 = [(HY - 0.0142, -0.0034), (HY + 0.0030, -0.0034), (HY + 0.0076, 0.0080), (HY + 0.0064, 0.0160),
         (HY - 0.0030, 0.0188), (HY - 0.0106, 0.0104), (HY - 0.0132, 0.0020)]
trigger_guard(BLUED, HY - 0.0229, HY - 0.0125, -0.0032, 0.0028, half_x=0.0024, thick=0.0018)
trigger(METAL, HY - 0.0168, -0.0032, length=0.0042, half_x=0.0013)
profile_x(GRIP0, GRIP, half_x=0.0046, panel=DARK)
# The frame is one outline: the icon's step under the barrel — a 3 mm rail running 12 mm forward of the dust cover
# (out to HY-38 mm, where the slide overhangs it as the "beak") stepping down into the 6 mm body that meets the grip.
FRAME0 = [(HY - 0.0380, -0.0092), (HY + 0.0110, -0.0092), (HY + 0.0110, -0.0032),
          (HY - 0.0290, -0.0032), (HY - 0.0290, -0.0062), (HY - 0.0380, -0.0062)]
# The slide is one outline too: 59 mm long, 15.1 mm tall, the rear 1.5 mm higher (the icon's step at x = 14), the
# bottom front corner cut back as the nose bevel.
SLIDE0 = [(HY - 0.0501, -0.0240), (HY - 0.0290, -0.0240), (HY - 0.0290, -0.0255), (HY + 0.0089, -0.0255),
          (HY + 0.0089, -0.0089), (HY - 0.0472, -0.0089), (HY - 0.0501, -0.0108)]
profile_x(FRAME0, BLUED, half_x=0.0054, chamfer=0.0007, inset=0.0007)
profile_x(SLIDE0, BLUED, half_x=DIM0["width"] * 0.5, chamfer=0.0008, inset=0.0008)
bore(DIM0["muzzle"], -0.0165, 0.0021, DARK)
sights(DARK, HY + 0.0000, HY - 0.0460, -0.0255, -0.0240, rear_half=0.0030, rear_len=0.0034)
wedge(HY + 0.0089, HY + 0.0142, (HX - 0.0016, HX + 0.0016, -0.0232, -0.0178),
      (HX - 0.0012, HX + 0.0012, -0.0218, -0.0186), BLUED)                       # the hammer spur
wedge(HY + 0.0060, HY + 0.0172, (HX - 0.0036, HX + 0.0036, -0.0096, -0.0050),
      (HX - 0.0022, HX + 0.0022, -0.0086, -0.0058), BLUED)                       # the beavertail
plain_box(HX - 0.0034, HX + 0.0034, HY - 0.0270, HY - 0.0180, -0.0244, -0.0236, METAL)  # ejection port (bright)
for k in range(3):  # the serrations behind the port
    plain_box(HX - 0.0057, HX + 0.0057, HY - 0.0100 + k * 0.0028, HY - 0.0092 + k * 0.0028, -0.0242, -0.0236, DARK)
flank(0.0066, 0.0058, HY - 0.0244, HY - 0.0093, -0.0186, -0.0160, METAL)                 # slide stop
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
# the receiver: 21.6 mm tall from the muzzle step back to the rear
slab(HX - DIM1["width"] * 0.5, HX + DIM1["width"] * 0.5, HY - 0.0745, HY + 0.0161, -0.0276, -0.0060, BLUED, 0.0010)
# the raised rear top (the icon's hump): 10.8 mm over the rear two thirds
slab(HX - 0.0060, HX + 0.0060, HY - 0.0809, HY + 0.0161, -0.0384, -0.0276, BLUED, 0.0008)
plain_box(HX - 0.0030, HX + 0.0030, HY - 0.0057, HY + 0.0024, -0.0411, -0.0384, DARK)      # rear sight
flank(0.0078, 0.0066, HY - 0.0290, HY - 0.0180, -0.0360, -0.0320, METAL)                   # cocking knob
# the barrel: a 13.4 mm tube out of the receiver's front, 39 mm of it showing
tube([(HY - 0.0700, 0.0072, 0.0072, HX, -0.0222), (HY - 0.1132, 0.0072, 0.0072, HX, -0.0222)], BLUED, sides=10)
# the muzzle collar: a lipped ring — it steps out 1.5 mm and tapers back into the bore face, so the front of the
# barrel reads as a collar and not as a plain tube end
tube([(HY - 0.1020, 0.0073, 0.0073, HX, -0.0222), (HY - 0.1032, 0.0088, 0.0088, HX, -0.0222),
      (HY - 0.1096, 0.0088, 0.0088, HX, -0.0222), (HY - 0.1112, 0.0078, 0.0078, HX, -0.0222),
      (HY - 0.1132, 0.0073, 0.0073, HX, -0.0222)], METAL, sides=10)
bore(DIM1["muzzle"], -0.0222, 0.0036, DARK)
# the magazine: the icon's long straight box in front of the trigger, and the tapered well it leaves (the front
# wall of the well leans back 3 mm towards the bottom, so the transition from the receiver to the magazine is a
# chamfer instead of a step)
magazine_hanging(BLUED, DARK, -0.0060, 0.0660, HY - 0.0674, HY - 0.0486, lean=0.0020, half_x=0.0044, base=0.0032)
WELL1 = [(HY - 0.0760, -0.0060), (HY - 0.0430, -0.0060), (HY - 0.0460, 0.0120), (HY - 0.0725, 0.0120)]
profile_x(WELL1, BLUED, half_x=0.0064, chamfer=0.0008, inset=0.0008)
flank(0.0074, 0.0068, HY - 0.0300, HY - 0.0140, -0.0262, -0.0222, METAL)                   # ejection port
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponSmg", os.path.join(out_dir, "wpn_1.glb"),
       dim=DIM1)

# ---- wpn_2: rocket launcher (icon 087: a fat tube, a big scope over the middle, a long fore grip; 2.82 mm/px) -----
M = start(["wpn_tank", "wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"])
TANK, BLUED, METAL, DARK, GRIP = M["wpn_tank"], M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"]
DIM2 = dict(muzzle=HY - 0.1215, width=0.0336, support=0.058)
TUBE_Z = -0.0270
R = DIM2["width"] * 0.5
tube([(DIM2["muzzle"], R, R, HX, TUBE_Z), (HY + 0.1295, R, R, HX, TUBE_Z)], TANK, sides=12, cap=(False, False))
bore(DIM2["muzzle"], TUBE_Z, R * 0.78, DARK, sides=12)
# the collars: 2.6 mm proud of the tube at the muzzle, 8 mm long; 2 mm at the rear — the icon shows a thicker rim
# at the mouth than along the tube
tube([(HY - 0.1215, R + 0.0026, R + 0.0026, HX, TUBE_Z), (HY - 0.1130, R + 0.0026, R + 0.0026, HX, TUBE_Z)],
     BLUED, sides=12, cap=(True, True))
tube([(HY + 0.1295, R + 0.0020, R + 0.0020, HX, TUBE_Z), (HY + 0.1230, R + 0.0020, R + 0.0020, HX, TUBE_Z)],
     BLUED, sides=12, cap=(True, True))
# The muzzle and rear mouths of the launcher: a dark disc a hair behind each cap, so the tube reads as hollow from
# both ends (the collars close the main tube's own open ends).
tube([(HY + 0.1295 + 0.0006, R * 0.78, R * 0.78, HX, TUBE_Z), (HY + 0.1295 - 0.0100, R * 0.78, R * 0.78, HX, TUBE_Z)],
     DARK, sides=12, cap=(True, False))
# the scope: a 20.4 mm tube 88 mm long on top of the launcher, with a 29 mm bell 15 mm long at the front (its lens
# a dark disc inside the hood) and 13 mm at the rear — the icon's scope is a quarter of its own length in a bell
SCOPE_Z = TUBE_Z - R - 0.0102
tube([(HY - 0.0600, 0.0102, 0.0102, HX, SCOPE_Z), (HY + 0.0280, 0.0102, 0.0102, HX, SCOPE_Z)], DARK, sides=8)
tube([(HY - 0.0600, 0.0146, 0.0146, HX, SCOPE_Z), (HY - 0.0450, 0.0146, 0.0146, HX, SCOPE_Z)], METAL, sides=8,
     cap=(True, False))
bore(HY - 0.0600, SCOPE_Z, 0.0108, DARK, sides=8, depth=0.0012)
tube([(HY + 0.0150, 0.0146, 0.0146, HX, SCOPE_Z), (HY + 0.0280, 0.0146, 0.0146, HX, SCOPE_Z)], METAL, sides=8)
for y in (HY - 0.0330, HY - 0.0100):
    plain_box(HX - 0.0045, HX + 0.0045, y, y + 0.0090, SCOPE_Z, TUBE_Z - R + 0.0008, BLUED)  # the two mounts
# the housing under the tube, its trigger guard, and the two hands
slab(HX - 0.0052, HX + 0.0052, HY - 0.0763, HY + 0.0055, -0.0104, 0.0078, BLUED, 0.0010)
trigger_guard(BLUED, HY - 0.0411, HY - 0.0180, 0.0078, 0.0128, half_x=0.0024, thick=0.0018)
trigger(METAL, HY - 0.0320, 0.0078, length=0.0042)
# the rear grip: the icon's slanted handle 36 mm down from the housing, the fist round its top
GRIP2 = [(HY - 0.0220, 0.0000), (HY + 0.0060, 0.0000), (HY + 0.0150, 0.0160), (HY + 0.0145, 0.0300),
         (HY + 0.0060, 0.0400), (HY - 0.0050, 0.0372), (HY - 0.0140, 0.0200)]
profile_x(GRIP2, GRIP, half_x=0.0046, panel=DARK)
# the fore grip: the icon's long vertical handle, the left palm on its top (SUPPORT)
plain_box(HX - 0.0050, HX + 0.0050, HY - 0.0679, HY - 0.0481, -0.0080, 0.0600, GRIP)
plain_box(HX - 0.0054, HX + 0.0054, HY - 0.0683, HY - 0.0477, 0.0562, 0.0600, DARK)
finish(bm, ["wpn_tank", "wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponRocket",
       os.path.join(out_dir, "wpn_2.glb"), dim=DIM2)

# ---- wpn_3: shocker (icon 088: a boxy body with a ribbed live emitter narrowing to the front; 1.84 mm/px) ---------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip", "wpn_coil"])
BLUED, METAL, DARK, GRIP, COIL = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"], M["wpn_coil"]
DIM3 = dict(muzzle=HY - 0.0745, width=0.0092, support=None)
# the grip: 24 mm below the body, leaning back to the butt as the icon's does
GRIP3 = [(HY - 0.0210, -0.0054), (HY + 0.0050, -0.0054), (HY + 0.0120, 0.0080), (HY + 0.0120, 0.0190),
         (HY + 0.0050, 0.0258), (HY + 0.0000, 0.0240), (HY - 0.0120, 0.0080)]
weapon_frame(BLUED, METAL, GRIP, -0.0054, 0.0060, HY - 0.0230, HY - 0.0080, HY - 0.0150, trigger_len=0.0060,
             grip_profile=GRIP3, grip_panel=DARK, grip_thick=0.0044)
slab(HX - DIM3["width"] * 0.5, HX + DIM3["width"] * 0.5, HY - 0.0479, HY + 0.0203, -0.0330, -0.0054, BLUED,
     0.0009)                                                                                    # body
# the emitter: the live core and the cage of rings around it (the icon's lit core shows between the ribs). The
# core is a smooth cone 25 mm long; four steel rings stand 1.4 mm proud of it and the shroud at the body's face
# flanges out to the body's own height, so the silhouette from the side is the same as when the whole cone glowed.
EMIT_Z = -0.0155
tube([(HY - 0.0479, 0.0046, 0.0110, HX, EMIT_Z), (HY - 0.0498, 0.0040, 0.0094, HX, EMIT_Z),
      (HY - 0.0512, 0.0032, 0.0072, HX, EMIT_Z)], METAL, sides=8, cap=(False, False))            # the shroud
tube([(HY - 0.0479, 0.0028, 0.0062, HX, EMIT_Z), (HY - 0.0540, 0.0022, 0.0049, HX, EMIT_Z),
      (HY - 0.0610, 0.0016, 0.0034, HX, EMIT_Z), (HY - 0.0670, 0.0010, 0.0020, HX, EMIT_Z),
      (HY - 0.0719, 0.0005, 0.0009, HX, EMIT_Z)], COIL, sides=8)
for y, rx, rz in ((HY - 0.0526, 0.0036, 0.0073), (HY - 0.0572, 0.0030, 0.0061),
                  (HY - 0.0618, 0.0025, 0.0049), (HY - 0.0664, 0.0019, 0.0036)):
    # Capped collars: an open tube around the core was a paper ring with no thickness at either end.
    tube([(y + 0.0013, rx, rz, HX, EMIT_Z), (y - 0.0013, rx, rz, HX, EMIT_Z)], METAL, sides=8, cap=(True, True))
tube([(HY - 0.0719, 0.0008, 0.0022, HX, EMIT_Z), (DIM3["muzzle"], 0.0004, 0.0009, HX, EMIT_Z)], METAL, sides=6)
plain_box(HX - 0.0022, HX + 0.0022, HY - 0.0369, HY - 0.0314, -0.0354, -0.0330, DARK)        # front sight
for y in (HY - 0.0443, HY - 0.0369):  # the live bands the body shows behind the emitter
    plain_box(HX - 0.0056, HX + 0.0056, y, y + 0.0038, -0.0322, -0.0064, COIL)
plain_box(HX - 0.0026, HX + 0.0026, HY + 0.0000, HY + 0.0111, -0.0372, -0.0330, METAL)      # the top knob
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip", "wpn_coil"], "WeaponShocker",
       os.path.join(out_dir, "wpn_3.glb"), dim=DIM3)

# ---- wpn_4: molotov bottle (icon 089: a wide green bottle, a short neck, a leaning flame; 2.26 mm/px) ------------
M = start(["wpn_bottle", "wpn_rag", "wpn_dark", "wpn_flame"])
GLASS, RAG, DARK, FLAME = M["wpn_bottle"], M["wpn_rag"], M["wpn_dark"], M["wpn_flame"]
# The bottle: the body, a four-step shoulder (the icon's glass bending into the neck) and the neck to the lip.
# The body is 19.6 mm across at the old radius and sat on HZ = 0, right through the thumb and the back of the hand;
# its radius is now 0.0092 (13 mm at life size) and its axis stands at z +0.004 so it sits in the palm's grip
# channel (z -0.003..+0.0125 posed).
Z4 = HZ + 0.0040
tube([(HY - 0.0300, 0.0092, 0.0092, HX, Z4), (HY + 0.0176, 0.0092, 0.0092, HX, Z4),
      (HY + 0.0204, 0.0086, 0.0086, HX, Z4), (HY + 0.0232, 0.0066, 0.0066, HX, Z4),
      (HY + 0.0258, 0.0050, 0.0050, HX, Z4), (HY + 0.0286, 0.0046, 0.0046, HX, Z4),
      (HY + 0.0404, 0.0046, 0.0046, HX, Z4), (HY + 0.0420, 0.0058, 0.0058, HX, Z4),
      (HY + 0.0436, 0.0046, 0.0046, HX, Z4)], GLASS, sides=10, cap=(True, True))
# the label: a closed band, 0.6 mm proud of the glass (a capped ring, not a paper tube with both ends open)
tube([(HY - 0.0120, 0.0098, 0.0098, HX, Z4), (HY + 0.0020, 0.0098, 0.0098, HX, Z4)], DARK, sides=10,
     cap=(True, True))
# the rag: knotted round the neck, a swollen bead with a tail
tube([(HY + 0.0416, 0.0050, 0.0050, HX, Z4), (HY + 0.0440, 0.0062, 0.0062, HX, Z4),
      (HY + 0.0468, 0.0058, 0.0058, HX, Z4), (HY + 0.0492, 0.0038, 0.0038, HX, Z4)], RAG, sides=8)
# the flame: two tongues that start at the rag and curve over to one side (the icon's flame leans), built from
# stations whose centres walk sideways as the radius falls, so it is an arc and not a straight cone
tube([(HY + 0.0476, 0.0052, 0.0052, HX, Z4 + 0.0002), (HY + 0.0530, 0.0046, 0.0046, HX + 0.0012, Z4 + 0.0006),
      (HY + 0.0586, 0.0036, 0.0036, HX + 0.0030, Z4 + 0.0010), (HY + 0.0640, 0.0022, 0.0022, HX + 0.0050, Z4 + 0.0012),
      (HY + 0.0686, 0.0008, 0.0008, HX + 0.0068, Z4 + 0.0010)], FLAME, sides=6)
tube([(HY + 0.0476, 0.0036, 0.0036, HX + 0.0006, Z4 - 0.0004), (HY + 0.0520, 0.0030, 0.0030, HX + 0.0016, Z4 - 0.0006),
      (HY + 0.0564, 0.0020, 0.0020, HX + 0.0028, Z4 - 0.0006), (HY + 0.0600, 0.0007, 0.0007, HX + 0.0040, Z4 - 0.0004)],
     FLAME, sides=6)
finish(bm, ["wpn_bottle", "wpn_rag", "wpn_dark", "wpn_flame"], "WeaponMolotov", os.path.join(out_dir, "wpn_4.glb"))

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
      (HY + 0.0010, 0.0070, 0.0070, HX, Z5)], BODY, sides=10, cap=(True, True))
# the cap: a wide flat collar with the fuse stem on it
tube([(HY + 0.0010, 0.0068, 0.0068, HX, Z5), (HY + 0.0022, 0.0074, 0.0074, HX, Z5),
      (HY + 0.0052, 0.0074, 0.0074, HX, Z5), (HY + 0.0060, 0.0042, 0.0042, HX, Z5)], BLUED, sides=10,
     cap=(False, False))
tube([(HY + 0.0034, 0.0034, 0.0034, HX, Z5), (HY + 0.0080, 0.0028, 0.0028, HX, Z5)], METAL, sides=10, cap=(False, True))
flank(0.0030, 0.0020, HY + 0.0058, HY + 0.0084, Z5 - 0.0022, Z5 + 0.0022, METAL)             # the hinge block
# the spoon: the icon's lever is a strap that leaves the hinge, bends over the cap's rim and runs down the flank of
# the pineapple — one outline (in the y/z side view) extruded 5.2 mm across, so it shows from the side instead of
# sinking into the body as the old 1.4 mm plate did
SPOON5 = [(HY + 0.0080, Z5 - 0.0022), (HY + 0.0072, Z5 - 0.0080), (HY - 0.0120, Z5 - 0.0096),
          (HY - 0.0132, Z5 - 0.0076), (HY + 0.0040, Z5 - 0.0064), (HY + 0.0072, Z5 - 0.0014)]
profile_x(SPOON5, METAL, half_x=0.0026, chamfer=0.0005, inset=0.0005)
for z0, z1 in ((Z5 + 0.0010, Z5 + 0.0019), (Z5 - 0.0042, Z5 - 0.0033)):  # the pin ring: a wider loop beside the fuse
    plain_box(HX - 0.0050, HX - 0.0042, HY + 0.0030, HY + 0.0086, z0, z1, DARK)
for y in (HY + 0.0030, HY + 0.0076):
    plain_box(HX - 0.0050, HX - 0.0042, y, y + 0.0010, Z5 - 0.0042, Z5 + 0.0019, DARK)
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
WRIST6 = [(HY - 0.0150, 0.0020), (HY + 0.0280, 0.0020), (HY + 0.0300, 0.0050), (HY + 0.0300, 0.0205),
          (HY + 0.0265, 0.0245), (HY + 0.0060, 0.0245), (HY + 0.0010, 0.0210), (HY - 0.0050, 0.0125)]
weapon_frame(BLUED, METAL, WOOD, 0.0016, 0.0095, HY - 0.0274, HY - 0.0070, HY - 0.0177, trigger_len=0.0062,
             grip_profile=WRIST6, grip_thick=0.0052)
# The receiver and the barrel sit 4 mm higher (-z) so the receiver ends in front of the thumb instead of inside it.
REC6_Z = -0.0040
slab(HX - DIM6["width"] * 0.5, HX + DIM6["width"] * 0.5, HY - 0.0583, HY + 0.0300, -0.0330 + REC6_Z, 0.0016 + REC6_Z,
     BLUED, 0.0010)                                                                             # receiver
BAR6_Z = -0.0186 + REC6_Z
tube([(HY - 0.0250, 0.0072, 0.0072, HX, BAR6_Z), (HY - 0.1324, 0.0072, 0.0072, HX, BAR6_Z)], BLUED, sides=8)
bore(DIM6["muzzle"], BAR6_Z, 0.0040, DARK)
tube([(HY - 0.0250, 0.0065, 0.0065, HX, -0.0049), (HY - 0.1280, 0.0065, 0.0065, HX, -0.0049)], BLUED, sides=8)
for y in (HY - 0.0745, HY - 0.1080):  # the two clamps: a chamfered block spanning barrel and magazine tube
    slab(HX - 0.0060, HX + 0.0060, y, y + 0.0048, -0.0304, 0.0020, BLUED, 0.0010)
tube([(HY - 0.1280, 0.0069, 0.0069, HX, -0.0049), (HY - 0.1300, 0.0069, 0.0069, HX, -0.0049)], BRASS, sides=8)
# the pump fore-end at the support point: three ribs, thickened downward (+z) so the left palm's SUPPORT point lies
# on it instead of 4.3 mm under it
PUMP6_Z = -0.0049
tube([(HY - 0.0274, 0.0088, 0.0096, HX, PUMP6_Z), (HY - 0.0330, 0.0108, 0.0140, HX, PUMP6_Z),
      (HY - 0.0400, 0.0092, 0.0112, HX, PUMP6_Z), (HY - 0.0470, 0.0108, 0.0140, HX, PUMP6_Z),
      (HY - 0.0540, 0.0092, 0.0112, HX, PUMP6_Z), (HY - 0.0610, 0.0108, 0.0140, HX, PUMP6_Z),
      (HY - 0.0679, 0.0088, 0.0096, HX, PUMP6_Z)], WOOD, sides=8, cap=(True, True))
slab(HX - 0.0060, HX + 0.0060, HY + 0.0300, HY + 0.0327, 0.0050, 0.0245, DARK, 0.0008)    # the butt plate
plain_box(HX - 0.0012, HX + 0.0012, HY - 0.1204, HY - 0.1132, -0.0330, -0.0298, BRASS)      # front bead
plain_box(HX - 0.0022, HX + 0.0022, HY - 0.0100, HY + 0.0020, -0.0380, -0.0370, DARK)       # loading port
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_wood", "wpn_brass"], "WeaponShotgun",
       os.path.join(out_dir, "wpn_6.glb"), dim=DIM6)

# ---- wpn_7: electro baton (icon 092: a thick ribbed handle, a collar, the live coil and the tip; 1.63 mm/px) ------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_coil", "wpn_brass"])
BLUED, METAL, DARK, COIL, BRASS = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_coil"], M["wpn_brass"]
# The baton's axis sits at z +0.0055, in the palm's grip channel: on HZ = 0 the 5.3 mm handle hooked the thumb and
# left half a centimetre of air to the closed fingers.
CZ7 = HZ + 0.0055
tube([(HY + 0.0335, 0.0074, 0.0074, HX, CZ7), (HY + 0.0355, 0.0078, 0.0078, HX, CZ7),
      (HY + 0.0372, 0.0070, 0.0070, HX, CZ7)], BRASS, sides=10)                                # the pommel
tube([(HY + 0.0335, 0.0074, 0.0074, HX, CZ7), (HY + 0.0100, 0.0074, 0.0074, HX, CZ7),
      (HY - 0.0200, 0.0072, 0.0072, HX, CZ7), (HY - 0.0335, 0.0068, 0.0068, HX, CZ7)], DARK, sides=10,
     cap=(False, False))                                                                       # the handle
tube([(HY - 0.0335, 0.0090, 0.0090, HX, CZ7), (HY - 0.0360, 0.0088, 0.0088, HX, CZ7),
      (HY - 0.0374, 0.0060, 0.0060, HX, CZ7)], METAL, sides=10, cap=(True, True))              # the collar
tube([(HY - 0.0374, 0.0048, 0.0048, HX, CZ7), (HY - 0.0720, 0.0046, 0.0046, HX, CZ7),
      (HY - 0.0760, 0.0038, 0.0038, HX, CZ7), (HY - 0.0809, 0.0016, 0.0016, HX, CZ7)], BLUED, sides=8)  # shaft/tip
# the discharge zone: three compact turns at the end of the shaft, framed by a steel ring at each end so the
# glowing coil does not run the whole shaft from the collar
coil(HY - 0.0560, HY - 0.0700, 0.0044, 0.0094, COIL, bumps=3, sides=8, cz=CZ7)
for y in (HY - 0.0536, HY - 0.0716):
    tube([(y + 0.0012, 0.0068, 0.0068, HX, CZ7), (y - 0.0012, 0.0068, 0.0068, HX, CZ7)], METAL, sides=8,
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
DIM8 = dict(muzzle=HY - 0.1030, width=0.0172, support=0.058)
# the shroud: the icon's long front tube (rows 4..15), 21 mm tall and 16 mm across in x, its nose bevelled
SHROUD_Z = -0.0316
tube([(HY - 0.1013, 0.0074, 0.0078, HX, SHROUD_Z), (HY - 0.0985, 0.0100, 0.0104, HX, SHROUD_Z),
      (HY - 0.0180, 0.0100, 0.0104, HX, SHROUD_Z)], BLUED, sides=10, cap=(True, True))
# the nozzle: a short tube under the shroud's nose (rows 11..13, col 0), its bore the dark mouth
NOZZLE_Z = -0.0263
tube([(DIM8["muzzle"], 0.0026, 0.0026, HX, NOZZLE_Z), (HY - 0.0990, 0.0028, 0.0028, HX, NOZZLE_Z)], METAL, sides=8,
     cap=(True, False))
bore(DIM8["muzzle"], NOZZLE_Z, 0.0019, DARK)
for k in range(4):   # the vent slots along the shroud's flanks (rows 7..9, cols 4..30)
    y = HY - 0.0880 + k * 0.0080
    flank(0.0102, 0.0092, y, y + 0.0026, -0.0352, -0.0320, DARK)
# the belly tank: rows 16..21 under the shroud (its underside is at row 21, 11 mm below the shroud's), the nose a
# wedge that hugs the shroud's underside forward to col 5 (rows 16..17 at cols 5..10 of the icon)
TANK_Z = -0.0159
RZ8 = 0.0053
tube([(HY - 0.0943, 0.0030, 0.0016, HX, -0.0205), (HY - 0.0891, 0.0052, 0.0030, HX, -0.0198),
      (HY - 0.0838, 0.0066, 0.0044, HX, -0.0180), (HY - 0.0786, 0.0074, RZ8, HX, TANK_Z),
      (HY - 0.0180, 0.0074, RZ8, HX, TANK_Z)], TANK, sides=10, cap=(True, True))
# the fore grip: the dome under the tank (rows 22..25, cols 22..36) narrowing to its neck and the grip the left palm
# closes on — the two top corners sit inside the tank, the butt at z +18.5 mm
FOREGRIP8 = [(HY - 0.0646, -0.0110), (HY - 0.0402, -0.0110), (HY - 0.0430, -0.0020), (HY - 0.0455, 0.0030),
             (HY - 0.0445, 0.0165), (HY - 0.0505, 0.0185), (HY - 0.0585, 0.0165), (HY - 0.0615, 0.0030),
             (HY - 0.0600, -0.0020), (HY - 0.0646, -0.0060)]
profile_x(FOREGRIP8, GRIP, half_x=0.0050, panel=DARK)
# the receiver: the rear block (rows 4..15, cols 45..69) and the lighter band on its flank (rows 7..9, cols 47..64)
slab(HX - DIM8["width"] * 0.5, HX + DIM8["width"] * 0.5, HY - 0.0246, HY + 0.0173, -0.0425, -0.0211, BLUED, 0.0010)
flank(0.0068, 0.0060, HY - 0.0190, HY + 0.0080, -0.0352, -0.0316, TANK)
# the gas pipe on the top rail (rows 1..3, cols 45..65, 3.5 mm thick) and its valve block (row 0, cols 54..61)
PIPE_Z = -0.0438
tube([(HY - 0.0245, 0.0016, 0.0016, HX, PIPE_Z), (HY - 0.0215, 0.0019, 0.0019, HX, PIPE_Z),
      (HY + 0.0070, 0.0019, 0.0019, HX, PIPE_Z), (HY + 0.0103, 0.0016, 0.0016, HX, PIPE_Z)], TANK, sides=8)
plain_box(HX - 0.0018, HX + 0.0018, HY - 0.0089, HY + 0.0033, -0.0475, -0.0445, METAL)
# the hose: the icon's diagonal (col 46, row 5 -> col 31, row 24) from the receiver's nose down across the belly tank
# to the fore grip's neck, on the right flank (x = HX - 7.8 mm: it touches the receiver's flank and sinks into the
# tank's)
HOSE_X = HX - 0.0078
tube([(HY - 0.0230, 0.0016, 0.0016, HOSE_X, -0.0400), (HY - 0.0315, 0.0016, 0.0016, HOSE_X, -0.0270),
      (HY - 0.0400, 0.0016, 0.0016, HOSE_X, -0.0140), (HY - 0.0470, 0.0016, 0.0016, HOSE_X, -0.0040)], HOSE, sides=6,
     cap=(True, True))
# the rear grip: the icon's slanted handle (rows 23..33, cols 55..69) — front strap sloping back, the rear edge
# nearly upright, the butt rounded — carried down to z +22.5 mm (14 mm of it shows under the fist), with the guard
# and the trigger ahead of it
GRIP8 = [(HY - 0.0090 - 0.0060, -0.0260), (HY + 0.0170 - 0.0060, -0.0260), (HY + 0.0175 - 0.0060, -0.0080),
         (HY + 0.0160 - 0.0060, 0.0100), (HY + 0.0125 - 0.0060, 0.0200), (HY + 0.0065 - 0.0060, 0.0225),
         (HY + 0.0015 - 0.0060, 0.0180), (HY - 0.0035 - 0.0060, 0.0020), (HY - 0.0060 - 0.0060, -0.0110),
         (HY - 0.0080 - 0.0060, -0.0170)]
weapon_frame(BLUED, METAL, GRIP, -0.0250, -0.0105, HY - 0.0193, HY - 0.0054, HY - 0.0130, trigger_len=0.0110,
             grip_profile=GRIP8, grip_panel=DARK, grip_thick=0.0048)
# The icon's rows sat the whole model 15 mm too low in z (the grip reached z -0.0187 posed, through the thumb, while
# the fingers closed on air): shift the model +0.021 in the design axis (game +z = Blender -y).
shift8 = to_blender(Vector((0.0, 0.0, 0.021)))
for v in bm.verts:
    v.co += shift8
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_tank", "wpn_hose", "wpn_grip"], "WeaponFlamethrower",
       os.path.join(out_dir, "wpn_8.glb"), dim=DIM8)

# ---- wpn_9: silenced smg (icon 094: the smg's receiver with a fat can on its muzzle; 2.75 mm/px) -----------------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"])
BLUED, METAL, DARK, GRIP = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"]
DIM9 = dict(muzzle=HY - 0.1500, width=0.0140, support=0.058)
# the grip: the smg's long handle behind the magazine (33 mm below the receiver), leaning back
GRIP9 = [(HY - 0.0220, -0.0060), (HY + 0.0080, -0.0060), (HY + 0.0170, 0.0120), (HY + 0.0190, 0.0240),
         (HY + 0.0120, 0.0360), (HY - 0.0010, 0.0392), (HY - 0.0100, 0.0240), (HY - 0.0169, 0.0080)]
weapon_frame(BLUED, METAL, GRIP, -0.0060, 0.0080, HY - 0.0450, HY - 0.0169, HY - 0.0375, trigger_len=0.0065,
             grip_profile=GRIP9, grip_panel=DARK, grip_thick=0.0044)
slab(HX - DIM9["width"] * 0.5, HX + DIM9["width"] * 0.5, HY - 0.0938, HY + 0.0273, -0.0308, -0.0060, BLUED,
     0.0010)                                                                                    # receiver
slab(HX - 0.0060, HX + 0.0060, HY - 0.0745, HY + 0.0273, -0.0418, -0.0308, BLUED, 0.0008)   # the raised rear top
plain_box(HX - 0.0030, HX + 0.0030, HY + 0.0025, HY + 0.0108, -0.0445, -0.0418, DARK)       # rear sight
flank(0.0078, 0.0066, HY - 0.0260, HY - 0.0150, -0.0395, -0.0355, METAL)                    # cocking knob
# the suppressor: 18.4 mm across against the receiver's 24.8 — clearly narrower, so it does not merge with the body
# of the smg — with a bright joint ring where it leaves the receiver, a straight can, a taper and an end ring
tube([(HY - 0.0930, 0.0096, 0.0096, HX, -0.0198), (HY - 0.0942, 0.0106, 0.0106, HX, -0.0198),
      (HY - 0.0976, 0.0106, 0.0106, HX, -0.0198), (HY - 0.0990, 0.0092, 0.0092, HX, -0.0198)], METAL, sides=10)
tube([(HY - 0.0990, 0.0092, 0.0092, HX, -0.0198), (HY - 0.1380, 0.0092, 0.0092, HX, -0.0198),
      (HY - 0.1400, 0.0088, 0.0088, HX, -0.0198), (HY - 0.1440, 0.0082, 0.0082, HX, -0.0198),
      (HY - 0.1480, 0.0076, 0.0076, HX, -0.0198)], BLUED, sides=10)
tube([(HY - 0.1480, 0.0080, 0.0080, HX, -0.0198), (HY - 0.1500, 0.0080, 0.0080, HX, -0.0198)], METAL, sides=10)
bore(DIM9["muzzle"], -0.0198, 0.0046, DARK, sides=10)
magazine_hanging(BLUED, DARK, -0.0060, 0.0620, HY - 0.0690, HY - 0.0470, lean=0.0022, half_x=0.0044, base=0.0032)
slab(HX - 0.0064, HX + 0.0064, HY - 0.0760, HY - 0.0440, -0.0060, 0.0120, BLUED, 0.0008)
flank(0.0074, 0.0068, HY - 0.0350, HY - 0.0180, -0.0292, -0.0252, METAL)                    # ejection port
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
slab(HX - 0.0054, HX + 0.0054, HY - 0.0500, HY + 0.0246, -0.0062, -0.0024, BLUED, 0.0007)   # frame
slab(HX - DIM10["width"] * 0.5, HX + DIM10["width"] * 0.5, HY - 0.0605, HY + 0.0227, -0.0270, -0.0062, BLUED,
     0.0009)                                                                                    # long slide
slab(HX - 0.0048, HX + 0.0048, HY - 0.0300, HY + 0.0220, -0.0310, -0.0270, BLUED, 0.0006)   # top rib
# the compensator: 12 mm ahead of the slide, 1.7 mm proud of it, its nose bevelled and two dark ports on top —
# the mark that tells the paired pistols apart from the service pistol at a glance
COMP10 = [(HY - 0.0605, -0.0304), (HY - 0.0700, -0.0282), (HY - 0.0724, -0.0256), (HY - 0.0724, -0.0108),
          (HY - 0.0700, -0.0094), (HY - 0.0605, -0.0094)]
profile_x(COMP10, DARK, half_x=0.0059, chamfer=0.0007, inset=0.0007)
for k in range(2):
    plain_box(HX - 0.0024, HX + 0.0024, HY - 0.0700 + k * 0.0038, HY - 0.0680 + k * 0.0038, -0.0312, -0.0302, DARK)
bore(DIM10["muzzle"], -0.0172, 0.0026, DARK)
sights(DARK, HY + 0.0120, HY - 0.0560, -0.0310, -0.0270, rear_half=0.0032)
wedge(HY + 0.0227, HY + 0.0280, (HX - 0.0016, HX + 0.0016, -0.0232, -0.0178),
      (HX - 0.0012, HX + 0.0012, -0.0218, -0.0186), BLUED)                                  # the hammer spur
wedge(HY + 0.0200, HY + 0.0300, (HX - 0.0036, HX + 0.0036, -0.0096, -0.0050),
      (HX - 0.0022, HX + 0.0022, -0.0086, -0.0058), BLUED)                                  # the beavertail
plain_box(HX - 0.0034, HX + 0.0034, HY - 0.0330, HY - 0.0240, -0.0272, -0.0264, METAL)      # ejection port
flank(0.0066, 0.0058, HY - 0.0280, HY - 0.0140, -0.0210, -0.0182, METAL)                    # slide stop
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponDualPistol",
       os.path.join(out_dir, "wpn_10.glb"), dim=DIM10)

print("@@SUMMARY@@" + json.dumps({
    "budget": BUDGET, "total_tris": sum(t[1] for t in TOTALS), "max_tris": max(t[1] for t in TOTALS),
    "weapons": [{"file": f, "tris": t, "verts": v, "materials": m, "used": u} for f, t, v, m, u in TOTALS]}))
