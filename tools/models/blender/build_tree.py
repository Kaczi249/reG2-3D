# Builds the vegetation models — a broadleaf, a conifer, a palm and two shrubs — in Blender.
#
#   blender -b --factory-startup --python tools/blender/build_tree.py -- <tree_0|tree_1|tree_2|bush_0|bush_1> <out.glb>
#
# The shapes and colours follow the game's own tree sprites (`REG2_3D_TILESHOT`, the `bil` style): tile 219 is the
# broadleaf crown — a radial fan of visible branches drawn as four rotated quadrants on a 2x2 block — and tile 220 the
# conifer, drooping boughs in a stepped triangle. Both are dark olive, so the palette is sampled from them
# (leaf ~(64, 77, 38), shadow ~(38, 48, 23), bark ~(79, 64, 48)) and the crowns are built the way the sprites draw
# them: a trunk with limbs (a radial scaffold for the broadleaf, whorls of drooping boughs for the conifer), leaf
# cards cut out of the vegetation atlas (tools/atlas/veg_atlas.py, painted in the sprites' palette — tiles 0/1
# broadleaf clusters, 2 conifer spray, 3 palm frond) and only a few small dark clumps inside for mass. The palm's
# fronds are V-folded ribbons mapped across the palm-frond tile so the alpha test cuts the leaflet edges.
#
# Materials keep the names the renderer knows (`veg_bark`, `veg_leaf`, `veg_leaf_dark`) and their sRGB colours.
#
# Axes: built in model space (x, z horizontal, y up — the space the glTF file is in) and converted on the way in:
# Blender is up +Z and the exporter turns +Z back into +Y and Blender +Y into glTF -Z.
import math
import random
import sys

import bmesh
import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
if len(args) < 2:
    raise SystemExit("usage: build_tree.py -- <tree_N|bush_N> <out.glb>")
which, glb_out = args[0], args[1]

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'

MATERIALS = ["veg_bark", "veg_leaf", "veg_leaf_dark"]
BARK, LEAF, LEAF_DARK = range(3)
VEG_BASE = {
    "veg_bark": (0.26, 0.21, 0.15),
    "veg_leaf": (0.25, 0.30, 0.15),
    "veg_leaf_dark": (0.15, 0.19, 0.09),
}
for name in MATERIALS:
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        r, g, b = VEG_BASE[name]
        bsdf.inputs["Base Color"].default_value = (r, g, b, 1.0)
        bsdf.inputs["Metallic"].default_value = 0.0
        bsdf.inputs["Roughness"].default_value = 0.92
    mat.diffuse_color = VEG_BASE[name] + (1.0,)

bm = bmesh.new()
uv_layer = bm.loops.layers.uv.new("UVMap")


def to_blender(p):
    return Vector((p[0], -p[2], p[1]))


def V(p):
    return bm.verts.new(to_blender(p))


def add_face(verts, material, outward, smooth=True):
    f = bm.faces.new(verts)
    f.material_index = material
    f.smooth = smooth
    f.normal_update()
    if f.normal.dot(to_blender(outward)) < 0.0:
        f.normal_flip()
    # A negative u says "not part of the leaf atlas": the renderer keeps the material's colour and does not cut the
    # face away. Leaf cards overwrite this with their tile's own uv.
    for loop in f.loops:
        loop[uv_layer].uv = (-1.0, -1.0)
    return f


def tile_uv(tile, margin=0.008):
    """The atlas rectangle of a 2x2 tile as (u0, u1, v_top, v_bottom) in Blender's uv space: the glTF exporter flips
    v (Blender's origin is bottom-left, glTF's and the game's sheet are top-left), so the tile's image top is the
    larger Blender v and lands back on the image top row in the game."""
    tx, ty = tile % 2, tile // 2
    u0, u1 = tx / 2.0 + margin, (tx + 1) / 2.0 - margin
    v_top = 1.0 - (ty / 2.0 + margin)
    v_bottom = 1.0 - ((ty + 1) / 2.0 - margin)
    return u0, u1, v_top, v_bottom


def quad(verts, uvs, material, outward, smooth=True):
    f = add_face(verts, material, outward, smooth=smooth)
    for loop, uv in zip(f.loops, uvs):
        loop[uv_layer].uv = uv
    return f


CARD_EPS = 0.0015


def double_card(corners, uvs, material, normal):
    """Both sides of a card: the renderer's model pass is two-sided but the shadow passes and the winding checks in
    tools/models/modelsheet.py expect a closed card. The back face sits CARD_EPS behind the front so the two do not
    z-fight in the depth buffer."""
    n = Vector(normal)
    n = n / n.length if n.length > 1e-6 else Vector((0.0, 1.0, 0.0))
    quad([V(p) for p in corners], uvs, material, n)
    quad([V(Vector(p) - n * CARD_EPS) for p in reversed(corners)], list(reversed(uvs)), material, -n)


def leaf_card(centre, normal, size, tile, material, roll=0.0):
    """One quad of leaves out of `veg.rgba`: a card standing on the crown, facing `normal`."""
    n = Vector(normal)
    n = n / n.length if n.length > 1e-6 else Vector((0.0, 1.0, 0.0))
    up = Vector((0.0, 1.0, 0.0)) if abs(n.y) < 0.9 else Vector((1.0, 0.0, 0.0))
    u = n.cross(up)
    u = u / u.length if u.length > 1e-6 else Vector((1.0, 0.0, 0.0))
    v = n.cross(u)
    if roll:
        cr, sr = math.cos(roll), math.sin(roll)
        u, v = u * cr + v * sr, v * cr - u * sr
    c = Vector(centre)
    h = size * 0.5
    corners = [c - u * h - v * h, c + u * h - v * h, c + u * h + v * h, c - u * h + v * h]
    u0, u1, v0, v1 = tile_uv(tile)
    uvs = [(u0, v1), (u1, v1), (u1, v0), (u0, v0)]
    double_card(corners, uvs, material, n)


def oriented_card(centre, along, normal_hint, width, height, tile, material, roll=0.0):
    """A card whose v axis runs along `along`, base at the start and tip at the end (the atlas top is the tip):
    a conifer spray laid along its bough. `roll` turns the card about that axis so a whorl's sprays fan out."""
    v = Vector(along)
    v = v / v.length if v.length > 1e-6 else Vector((0.0, 1.0, 0.0))
    hint = Vector(normal_hint)
    n = hint - v * hint.dot(v)
    if n.length < 1e-6:
        hint = Vector((1.0, 0.0, 0.0)) if abs(v.x) < 0.9 else Vector((0.0, 0.0, 1.0))
        n = hint - v * hint.dot(v)
    n = n / n.length
    u = v.cross(n)
    u = u / u.length
    if roll:
        cr, sr = math.cos(roll), math.sin(roll)
        u, n = u * cr + n * sr, n * cr - u * sr
    c = Vector(centre)
    hw, hh = width * 0.5, height * 0.5
    corners = [c - u * hw - v * hh, c + u * hw - v * hh, c + u * hw + v * hh, c - u * hw + v * hh]
    u0, u1, v0, v1 = tile_uv(tile)
    uvs = [(u0, v1), (u1, v1), (u1, v0), (u0, v0)]
    double_card(corners, uvs, material, n)


def foliage(centre, radius, count, material, seed=0, size=0.24, tiles=(0, 1)):
    """Leaf cards scattered over a crown clump: the lumpy blob underneath gives the volume, these give the leaves —
    their alpha-cut silhouette is what stops the crown reading as one smooth ball."""
    rnd = random.Random(seed)
    cx, cy, cz = centre
    for k in range(count):
        # golden-angle placement around the clump, each card turned to face outwards and rolled a little
        ang = k * 2.39996 + seed * 0.37
        tilt = math.acos(1.0 - 2.0 * (k + 0.5) / count)
        dx = math.sin(tilt) * math.cos(ang)
        dy = math.cos(tilt)
        dz = math.sin(tilt) * math.sin(ang)
        dist = radius * (0.92 + 0.16 * rnd.random())
        c = (cx + dx * dist, cy + dy * dist, cz + dz * dist)
        n = (dx + rnd.uniform(-0.35, 0.35), dy + rnd.uniform(-0.2, 0.35), dz + rnd.uniform(-0.35, 0.35))
        leaf_card(c, n, size * (0.8 + 0.5 * rnd.random()), tiles[rnd.randrange(len(tiles))], material,
                  roll=rnd.uniform(-0.9, 0.9))


def tube(path, material, sides=10, cap_bottom=True, cap_top=True):
    """A tapered tube through (centre, radius) rings along the path's own frame."""
    rings = len(path)
    frames = []
    for i, (p, _r) in enumerate(path):
        nxt = path[min(i + 1, rings - 1)][0]
        prv = path[max(i - 1, 0)][0]
        d = Vector(nxt) - Vector(prv)
        d = d / d.length if d.length else Vector((0.0, 1.0, 0.0))
        up = Vector((0.0, 0.0, 1.0)) if abs(d.z) < 0.9 else Vector((1.0, 0.0, 0.0))
        u = d.cross(up)
        u = u / u.length if u.length else Vector((1.0, 0.0, 0.0))
        frames.append((u, d.cross(u), d))
    ring_vs, ring_pts = [], []
    for i, (p, r) in enumerate(path):
        u, v, _d = frames[i]
        pts, vs = [], []
        for s in range(sides):
            ang = 2.0 * math.pi * s / sides
            offset = (u * math.cos(ang) + v * math.sin(ang)) * r
            pts.append(Vector(p) + offset)
            vs.append(V(Vector(p) + offset))
        ring_pts.append(pts)
        ring_vs.append(vs)
    for i in range(rings - 1):
        mid = (Vector(path[i][0]) + Vector(path[i + 1][0])) * 0.5
        for s in range(sides):
            j = (s + 1) % sides
            pts = [ring_pts[i][s], ring_pts[i][j], ring_pts[i + 1][j], ring_pts[i + 1][s]]
            centre = (pts[0] + pts[1] + pts[2] + pts[3]) * 0.25
            add_face([ring_vs[i][s], ring_vs[i][j], ring_vs[i + 1][j], ring_vs[i + 1][s]], material, centre - mid)
    if cap_bottom:
        centre = V(Vector(path[0][0]))
        outward = frames[0][2] * -1.0
        for s in range(sides):
            add_face([centre, ring_vs[0][s], ring_vs[0][(s + 1) % sides]], material, outward, smooth=False)
    if cap_top:
        centre = V(Vector(path[-1][0]))
        outward = frames[-1][2]
        for s in range(sides):
            add_face([centre, ring_vs[-1][s], ring_vs[-1][(s + 1) % sides]], material, outward, smooth=False)


def blob(centre, radius, material, scale=(1.0, 1.0, 1.0), rings=6, sides=10, jitter=0.0, seed=0):
    """A lumpy sphere: foliage is not a ball, and a little per-vertex wobble is what makes it read as leaves."""
    centre = Vector(centre)

    def point(phi, theta, w):
        nx = math.sin(phi) * math.cos(theta)
        ny = math.cos(phi)
        nz = math.sin(phi) * math.sin(theta)
        return (centre.x + nx * radius * scale[0] * w, centre.y + ny * radius * scale[1] * w,
                centre.z + nz * radius * scale[2] * w)

    top = V(point(0.0, 0.0, 1.0))
    bottom = V(point(math.pi, 0.0, 1.0))
    ring_pts, ring_vs = [], []
    for r in range(1, rings):
        phi = math.pi * r / rings
        pts, vs = [], []
        for s in range(sides):
            theta = 2.0 * math.pi * s / sides
            w = 1.0
            if jitter > 0.0:
                k = (r * 7 + s * 13 + seed * 31) % 11
                w = 1.0 + (k / 10.0 - 0.5) * jitter
            p = point(phi, theta, w)
            pts.append(Vector(p))
            vs.append(V(p))
        ring_pts.append(pts)
        ring_vs.append(vs)
    for s in range(sides):
        j = (s + 1) % sides
        add_face([top, ring_vs[0][s], ring_vs[0][j]], material, (ring_pts[0][s] + ring_pts[0][j]) * 0.5 - centre)
        add_face([bottom, ring_vs[-1][j], ring_vs[-1][s]], material,
                 (ring_pts[-1][s] + ring_pts[-1][j]) * 0.5 - centre)
    for r in range(len(ring_vs) - 1):
        for s in range(sides):
            j = (s + 1) % sides
            pts = [ring_pts[r][s], ring_pts[r][j], ring_pts[r + 1][j], ring_pts[r + 1][s]]
            centre_q = (pts[0] + pts[1] + pts[2] + pts[3]) * 0.25
            add_face([ring_vs[r][s], ring_vs[r][j], ring_vs[r + 1][j], ring_vs[r + 1][s]], material,
                     centre_q - centre)


def palm_frond(base, angle, length, width, rise, droop, material, tile=3, segments=5):
    """A palm frond as a V-folded ribbon mapped across the atlas' frond tile (tile 3): the rachis image runs base
    (tile bottom) to tip (tile top) and the alpha test cuts the leaflets out of it, so the edges are serrated
    instead of a solid blade. `width` is the half width; the leaflets fold down from the rachis."""
    dx, dz = math.cos(angle), math.sin(angle)
    px, pz = -dz, dx
    u0, u1, v0, v1 = tile_uv(tile)
    um = (u0 + u1) * 0.5
    rows = []
    for i in range(segments + 1):
        t = i / segments
        out = length * (0.96 * t * (1.0 - 0.06 * t))
        y = base[1] + length * (rise * t - droop * t * t)
        w = width * math.sin(math.pi * (0.08 + 0.84 * t))
        cx, cz = base[0] + dx * out, base[2] + dz * out
        fold = w * 0.28
        left = Vector((cx - px * w, y - fold, cz - pz * w))
        spine = Vector((cx, y + 0.004, cz))
        right = Vector((cx + px * w, y - fold, cz + pz * w))
        rows.append(([left, spine, right], v1 + (v0 - v1) * t))
    up = Vector((0.0, 1.0, 0.0))
    # The front sheet's vertices are shared between neighbouring segments (the old per-quad V() calls left every
    # segment unwelded, so smooth shading broke at each fold); the back sheet is a separate copy CARD_EPS below.
    front = [[V(p) for p in pts] for pts, _v in rows]
    back = [[V(p - up * CARD_EPS) for p in pts] for pts, _v in rows]
    for i in range(segments):
        a_v = rows[i][1]
        b_v = rows[i + 1][1]
        left_uv = [(u0, a_v), (u0, b_v), (um, b_v), (um, a_v)]
        right_uv = [(um, a_v), (um, b_v), (u1, b_v), (u1, a_v)]
        quad([front[i][0], front[i + 1][0], front[i + 1][1], front[i][1]], left_uv, material, up)
        quad([front[i][1], front[i + 1][1], front[i + 1][2], front[i][2]], right_uv, material, up)
        quad([back[i][1], back[i + 1][1], back[i + 1][0], back[i][0]], list(reversed(left_uv)), material, -up)
        quad([back[i][2], back[i + 1][2], back[i + 1][1], back[i][1]], list(reversed(right_uv)), material, -up)


def build_broadleaf():
    # Tile 219's crown is a radial fan of branches: a flared trunk, seven limbs rising out of it with a pair of
    # twigs each, and a leaf clump on every tip. No solid ball inside — only leaf cards, dense in the core and on
    # the limb tips, so the limbs show through the crown the way the sprite draws them.
    tube([((0.0, 0.0, 0.0), 0.090), ((0.006, 0.16, 0.0), 0.072), ((0.014, 0.45, 0.006), 0.058),
          ((0.024, 0.78, 0.014), 0.047), ((0.030, 1.04, 0.020), 0.038)], BARK, sides=10)
    rnd = random.Random(219)
    clumps = []
    limb_count = 7
    for k in range(limb_count):
        ang = 2.0 * math.pi * k / limb_count + 0.35 + rnd.uniform(-0.10, 0.10)
        y0 = 0.78 + 0.05 * (k % 3)
        dx, dz = math.cos(ang), math.sin(ang)
        reach = 0.62 + rnd.uniform(-0.05, 0.09)
        rise = 0.72 + rnd.uniform(-0.06, 0.10)
        p0 = Vector((0.028, y0, 0.016))
        p1 = p0 + Vector((dx * reach * 0.34, rise * 0.36, dz * reach * 0.34))
        p2 = p0 + Vector((dx * reach * 0.68, rise * 0.70, dz * reach * 0.68))
        p3 = p0 + Vector((dx * reach, rise, dz * reach))
        tube([(tuple(p0), 0.026), (tuple(p1), 0.019), (tuple(p2), 0.013), (tuple(p3), 0.007)],
             BARK, sides=5, cap_bottom=False)
        clumps.append((tuple(p3), LEAF if k % 2 else LEAF_DARK, 6))
        clumps.append((tuple(p0.lerp(p3, 0.74) + Vector((0.0, 0.03, 0.0))), LEAF if k % 2 else LEAF_DARK, 3))
        for side in (-1.0, 1.0):
            t = 0.50 + rnd.uniform(-0.06, 0.12)
            base = p0.lerp(p3, t)
            twang = ang + side * (0.72 + rnd.uniform(-0.14, 0.14))
            treach = 0.30 + rnd.uniform(-0.03, 0.05)
            tip = base + Vector((math.cos(twang) * treach, 0.16 + rnd.uniform(-0.04, 0.06),
                                 math.sin(twang) * treach))
            mid = base.lerp(tip, 0.55) + Vector((0.0, 0.035, 0.0))
            tube([(tuple(base), 0.009), (tuple(mid), 0.006), (tuple(tip), 0.003)], BARK, sides=4,
                 cap_bottom=False, cap_top=False)
            clumps.append((tuple(tip), LEAF_DARK if side < 0 else LEAF, 4))
    # Card-only core and the five top clumps: the crown's height, with the sky still showing through the leaves.
    foliage((0.03, 1.56, 0.02), 0.27, 14, LEAF_DARK, seed=1, size=0.30, tiles=(0, 1))
    for k in range(5):
        ang = 2.0 * math.pi * (k + 0.4) / 5.0
        c = (0.03 + math.cos(ang) * 0.33, 1.90 + rnd.uniform(-0.06, 0.10), 0.02 + math.sin(ang) * 0.33)
        clumps.append((c, LEAF if k % 2 else LEAF_DARK, 4))
    for i, (centre, mat, count) in enumerate(clumps):
        foliage(centre, 0.17 if count >= 6 else 0.14, count, mat, seed=10 + i, size=0.31, tiles=(0, 1))


def build_conifer():
    # Tile 220's conifer: one straight trunk and thirteen whorls of drooping boughs, each a thin branch carrying
    # conifer sprays (atlas tile 2) laid along it and rolled about its axis. The stepped, ragged triangle comes
    # from the bough lengths falling with height, not from stacked cones.
    tube([((0.0, 0.0, 0.0), 0.062), ((0.004, 0.45, 0.0), 0.050), ((0.008, 0.95, 0.004), 0.038),
          ((0.012, 1.50, 0.008), 0.026), ((0.015, 2.02, 0.010), 0.015), ((0.016, 2.18, 0.010), 0.008)],
         BARK, sides=8)
    rnd = random.Random(220)
    whorls = [
        (0.38, 0.78), (0.54, 0.73), (0.70, 0.68), (0.85, 0.62), (1.00, 0.56), (1.14, 0.50), (1.28, 0.44),
        (1.42, 0.38), (1.55, 0.32), (1.68, 0.26), (1.81, 0.20), (1.94, 0.14), (2.06, 0.08),
    ]
    for li, (y, reach) in enumerate(whorls):
        count = 6 if li < 4 else (5 if li < 9 else (4 if li < 12 else 3))
        for k in range(count):
            ang = 2.0 * math.pi * (k + 0.5 * (li & 1)) / count + rnd.uniform(-0.12, 0.12)
            dx, dz = math.cos(ang), math.sin(ang)
            r_len = reach * rnd.uniform(0.90, 1.08)
            droop = r_len * (0.44 + 0.06 * li / 12.0)
            p0 = Vector((0.0, y, 0.0))
            p1 = Vector((dx * r_len * 0.50, y - droop * 0.28, dz * r_len * 0.50))
            p2 = Vector((dx * r_len, y - droop, dz * r_len))
            tube([(tuple(p0), 0.013), (tuple(p1), 0.008), (tuple(p2), 0.003)], BARK, sides=4,
                 cap_bottom=False, cap_top=False)
            along = (p2 - p0).normalized()
            if r_len < 0.24:
                sprays = ((0.56, 0.78, 0.0), (0.84, 0.50, 0.55 if k % 2 else -0.55))
            else:
                sprays = ((0.52, 0.82, 0.0), (0.80, 0.52, 0.62), (0.80, 0.52, -0.62))
            for s, (t, height_k, roll) in enumerate(sprays):
                centre = p0.lerp(p2, t)
                height = r_len * height_k
                mat = LEAF_DARK if (k + li + s) % 2 else LEAF
                oriented_card(centre, along, (0.0, 1.0, 0.0), height * 0.92, height, 2, mat, roll=roll)
    # Two crossed sprays on the leader: the pointed, needle-covered tip.
    oriented_card((0.016, 2.06, 0.010), (0.0, 1.0, 0.0), (1.0, 0.0, 0.0), 0.16, 0.36, 2, LEAF)
    oriented_card((0.016, 2.06, 0.010), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), 0.16, 0.36, 2, LEAF_DARK)


def build_palm():
    # Ringed, slightly leaning trunk and arching fronds cut from the palm-frond tile (atlas 3). Two rings: long
    # outer fronds that arch out and droop, and shorter, more upright inner fronds filling the crown.
    trunk = []
    rings = 11
    for i in range(rings):
        t = i / (rings - 1.0)
        scar = 0.0045 if (i % 2 == 1 and 0 < i < rings - 1) else 0.0
        trunk.append(((0.11 * t * t, 2.08 * t, 0.05 * t * t), 0.072 - 0.028 * t + scar))
    tube(trunk, BARK, sides=9)
    crown = Vector(trunk[-1][0])
    blob(tuple(crown + Vector((0.0, -0.02, 0.0))), 0.085, BARK, scale=(1.0, 0.85, 1.0), rings=4, sides=8)
    rnd = random.Random(7)
    rings_spec = [
        (9, 0.90, 1.05, 0.200, 0.46, 0.62, 0.0),   # outer: count, len0, len1, half width, rise, droop, phase
        (7, 0.62, 0.78, 0.175, 0.82, 0.50, 0.5),   # inner: shorter, more upright
    ]
    for ri, (count, l0, l1, half_w, rise, droop, phase) in enumerate(rings_spec):
        for k in range(count):
            ang = 2.0 * math.pi * (k + phase) / count + rnd.uniform(-0.08, 0.08)
            base = (crown.x + math.cos(ang) * 0.018, crown.y + 0.01 * ri, crown.z + math.sin(ang) * 0.018)
            palm_frond(base, ang, rnd.uniform(l0, l1), half_w * rnd.uniform(0.92, 1.08),
                       rise + rnd.uniform(-0.04, 0.04), droop + rnd.uniform(-0.05, 0.05),
                       LEAF if (k + ri) % 2 else LEAF_DARK, tile=3, segments=5)


def build_bush(variant):
    """A ground-anchored shrub: woody stems from the soil, then low overlapping clumps of leaves.

    The old bushes were two or three big blobs hovering around the middle of the cell (no base and 0.7 cells wide —
    three times the object's own 0.25-cell sprite), which read as a floating green cloud. The new ones are built to
    the game's own shrub size: a low dense mound with visible stems at the base and the leaves touching the ground.
    Variant 0 is the low bush the player pushes through (`bush_11`); variant 1 is the taller moving bush
    (`moving_bush_123`) with a clear stem and a crown above it."""
    if variant == 0:
        # Low mound: a short centre stem and two low branches, then clumps whose lowest vertices sit on the ground.
        tube([((0.0, 0.0, 0.0), 0.018), ((0.01, 0.09, 0.0), 0.013), ((0.015, 0.16, 0.005), 0.008)], BARK, sides=5,
             cap_top=False)
        tube([((0.0, 0.01, 0.0), 0.014), ((0.07, 0.08, 0.04), 0.010), ((0.14, 0.14, 0.07), 0.006)], BARK, sides=5,
             cap_bottom=False, cap_top=False)
        tube([((0.0, 0.01, 0.0), 0.014), ((-0.06, 0.07, -0.03), 0.010), ((-0.12, 0.13, -0.06), 0.006)], BARK,
             sides=5, cap_bottom=False, cap_top=False)
        clumps = [
            (0.00, 0.17, 0.00, 0.125, LEAF, (1.05, 0.82, 1.00), 11),
            (0.085, 0.115, 0.045, 0.085, LEAF_DARK, (1.00, 0.86, 1.00), 12),
            (-0.085, 0.115, -0.04, 0.085, LEAF, (1.00, 0.86, 1.00), 13),
            (0.035, 0.095, -0.075, 0.075, LEAF_DARK, (1.05, 0.90, 1.00), 14),
            (-0.04, 0.095, 0.075, 0.075, LEAF, (1.05, 0.90, 1.00), 15),
            (0.00, 0.235, 0.00, 0.075, LEAF_DARK, (1.00, 0.80, 1.00), 16),
        ]
        for x, y, z, r, mat, sc, seed in clumps:
            # Leaf cards only: six solid blobs inside a 0.25-cell shrub read as smooth green stones.
            foliage((x, y, z), r * sc[0] * 0.95, 9, mat, seed=seed, size=0.15)
    else:
        # Taller: a real stem from the ground, two branches and a crown that still reaches down to the base.
        tube([((0.0, 0.0, 0.0), 0.022), ((0.01, 0.12, 0.0), 0.016), ((0.02, 0.23, 0.01), 0.011),
              ((0.02, 0.31, 0.01), 0.008)], BARK, sides=6, cap_top=False)
        tube([((0.015, 0.18, 0.0), 0.011), ((0.09, 0.25, 0.05), 0.008), ((0.15, 0.31, 0.09), 0.005)], BARK, sides=5,
             cap_bottom=False, cap_top=False)
        tube([((0.015, 0.16, 0.0), 0.011), ((-0.07, 0.23, -0.04), 0.008), ((-0.12, 0.30, -0.07), 0.005)], BARK,
             sides=5, cap_bottom=False, cap_top=False)
        clumps = [
            (0.00, 0.31, 0.00, 0.120, LEAF, (1.05, 0.88, 1.00), 21),
            (0.10, 0.255, 0.055, 0.090, LEAF_DARK, (1.00, 0.85, 1.00), 22),
            (-0.095, 0.265, -0.05, 0.090, LEAF, (1.00, 0.85, 1.00), 23),
            (0.04, 0.205, -0.065, 0.075, LEAF, (1.00, 0.90, 1.00), 24),
            (-0.04, 0.20, 0.065, 0.075, LEAF_DARK, (1.00, 0.90, 1.00), 25),
            (0.00, 0.385, 0.00, 0.070, LEAF_DARK, (1.00, 0.82, 1.00), 26),
        ]
        for x, y, z, r, mat, sc, seed in clumps:
            foliage((x, y, z), r * sc[0] * 0.95, 9, mat, seed=seed, size=0.155)


BUILDERS = {
    "tree_0": build_broadleaf,
    "tree_1": build_conifer,
    "tree_2": build_palm,
    "bush_0": lambda: build_bush(0),
    "bush_1": lambda: build_bush(1),
}
if which not in BUILDERS:
    raise SystemExit("unknown model %r (expected one of %s)" % (which, ", ".join(sorted(BUILDERS))))
BUILDERS[which]()

me = bpy.data.meshes.new(which)
bm.to_mesh(me)
bm.free()
for name in MATERIALS:
    me.materials.append(bpy.data.materials[name])
ob = bpy.data.objects.new(which, me)
scene.collection.objects.link(ob)

bpy.ops.object.select_all(action='SELECT')
bpy.ops.export_scene.gltf(filepath=glb_out, export_format='GLB', use_selection=True,
                          export_yup=True, export_apply=True, export_animations=False)
print("built %s -> %s (%d faces)" % (which, glb_out, len(me.polygons)))
