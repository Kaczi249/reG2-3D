# Builds the vegetation models — a broadleaf, a conifer, a palm and two shrubs — in Blender.
#
#   blender -b --factory-startup --python tools/blender/build_tree.py -- <tree_0|tree_1|tree_2|bush_0|bush_1> <out.glb>
#
# The shapes are the ones the old `trees.py` drew (a tapering tube for the trunk, a jittered blob for a leaf mass, a
# cone for the conifer tiers, a folded frond for the palm), assembled here in bmesh as one welded mesh per model.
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
    "veg_bark": (0.40, 0.29, 0.20),
    "veg_leaf": (0.21, 0.37, 0.17),
    "veg_leaf_dark": (0.14, 0.27, 0.13),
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


def leaf_card(centre, normal, size, tile, material, roll=0.0):
    """One quad of leaves out of `veg.rgba`: a card standing on the crown, facing `normal`, both sides drawn (a
    leaf cluster is seen from below as often as from above and the renderer culls by winding)."""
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
    tx, ty = tile % 2, tile // 2
    u0, u1 = tx / 2.0 + 0.006, (tx + 1) / 2.0 - 0.006
    v0, v1 = ty / 2.0 + 0.006, (ty + 1) / 2.0 - 0.006
    uvs = [(u0, v1), (u1, v1), (u1, v0), (u0, v0)]
    front = add_face([V(p) for p in corners], material, n)
    for loop, uv in zip(front.loops, uvs):
        loop[uv_layer].uv = uv
    back = add_face([V(p) for p in reversed(corners)], material, -n)
    for loop, uv in zip(back.loops, reversed(uvs)):
        loop[uv_layer].uv = uv


def foliage(centre, radius, count, material, seed=0, size=0.24):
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
        leaf_card(c, n, size * (0.8 + 0.5 * rnd.random()), rnd.randrange(4), material,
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


def cone(apex, base_centre, radius, material, sides=12):
    """A closed cone: the conifer's tiers."""
    apex = Vector(apex)
    base = Vector(base_centre)
    ring = [V((base.x + math.cos(2.0 * math.pi * s / sides) * radius, base.y,
               base.z + math.sin(2.0 * math.pi * s / sides) * radius)) for s in range(sides)]
    tip = V(apex)
    centre = V(base)
    axis = (base - apex).normalized() if (base - apex).length else Vector((0.0, -1.0, 0.0))
    for s in range(sides):
        j = (s + 1) % sides
        mid = Vector((math.cos(2.0 * math.pi * (s + 0.5) / sides) * radius, base.y,
                      math.sin(2.0 * math.pi * (s + 0.5) / sides) * radius))
        outward = (mid - base).normalized() * 0.7 + Vector((0.0, 0.7, 0.0))
        add_face([ring[s], ring[j], tip], material, outward)
        add_face([centre, ring[j], ring[s]], material, axis, smooth=False)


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


def frond(base, direction, length, width, droop, material, segments=4):
    """A palm frond: a flat leaf that arcs out and down from the crown, with a spine ridge so it is not a card."""
    dx, dz = direction
    dl = math.hypot(dx, dz) or 1.0
    dx, dz = dx / dl, dz / dl
    px, pz = -dz, dx
    rows = []
    for i in range(segments + 1):
        t = i / segments
        out = length * t
        y = base[1] + math.sin(t * math.pi * 0.85) * length * 0.30 - droop * t * t * length
        w = width * (0.35 + 0.65 * math.sin(max(0.08, t) * math.pi))
        cx, cy, cz = base[0] + dx * out, y, base[2] + dz * out
        ridge = w * 0.30
        left = Vector((cx - px * w, cy - ridge, cz - pz * w))
        spine = Vector((cx, cy, cz))
        right = Vector((cx + px * w, cy - ridge, cz + pz * w))
        rows.append(([left, spine, right], [V(left), V(spine), V(right)]))
    up = Vector((0.0, 1.0, 0.0))
    for i in range(segments):
        a_pts, a = rows[i]
        b_pts, b = rows[i + 1]
        add_face([a[0], b[0], b[1], a[1]], material, up)
        add_face([a[1], b[1], b[2], a[2]], material, up)


def build_broadleaf():
    # A trunk that forks into more limbs, and a crown built from many clumps of different sizes rather than five
    # big balls: the silhouette is broken by small tufts at the edge, which is what reads as foliage up close.
    tube([((0.0, 0.0, 0.0), 0.062), ((0.01, 0.35, 0.0), 0.050), ((0.02, 0.75, 0.01), 0.040),
          ((0.02, 1.05, 0.01), 0.032)], BARK, sides=12)
    limbs = [
        (((0.02, 0.95, 0.01), 0.028), ((0.22, 1.25, 0.06), 0.019), ((0.34, 1.44, 0.10), 0.013)),
        (((0.02, 1.00, 0.01), 0.026), ((-0.20, 1.30, -0.10), 0.018), ((-0.30, 1.50, -0.16), 0.012)),
        (((0.02, 1.05, 0.01), 0.024), ((0.02, 1.38, 0.16), 0.016), ((0.03, 1.56, 0.24), 0.011)),
        (((0.02, 0.92, 0.01), 0.022), ((0.16, 1.18, -0.16), 0.014), ((0.26, 1.36, -0.26), 0.009)),
        (((0.02, 0.88, 0.01), 0.020), ((-0.14, 1.16, 0.14), 0.013), ((-0.22, 1.34, 0.24), 0.008)),
    ]
    for limb in limbs:
        tube(list(limb), BARK, sides=7, cap_bottom=False)
    # The main crown, then the clumps around it; sizes fall off towards the rim and the seeds keep the lumps apart.
    blob((0.02, 1.72, 0.02), 0.40, LEAF, scale=(1.05, 0.86, 1.0), jitter=0.18, seed=1, rings=7, sides=12)
    clumps = [
        (0.36, 1.52, 0.12, 0.26, LEAF, 2), (-0.32, 1.58, -0.16, 0.27, LEAF_DARK, 3),
        (0.06, 1.50, 0.30, 0.22, LEAF_DARK, 4), (0.26, 1.36, -0.26, 0.20, LEAF, 6),
        (-0.22, 1.34, 0.24, 0.20, LEAF_DARK, 7), (0.00, 2.02, -0.04, 0.24, LEAF, 5),
        (0.30, 1.72, -0.10, 0.18, LEAF_DARK, 8), (-0.26, 1.76, 0.12, 0.18, LEAF, 9),
        (0.14, 1.90, 0.20, 0.16, LEAF_DARK, 10), (-0.12, 1.88, -0.22, 0.16, LEAF, 11),
    ]
    foliage((0.02, 1.72, 0.02), 0.45, 16, LEAF, seed=1, size=0.32)
    for x, y, z, r, mat, seed in clumps:
        blob((x, y, z), r, mat, scale=(1.0, 0.88, 1.0), jitter=0.20, seed=seed, rings=5, sides=10)
        foliage((x, y, z), r * 1.05, 7, mat, seed=seed, size=0.27)
    # Small tufts at the rim: the edge of the crown stops being a smooth sphere.
    tufts = [
        (0.50, 1.44, 0.02, 0.10, LEAF), (-0.46, 1.46, -0.06, 0.10, LEAF_DARK),
        (0.10, 1.42, 0.44, 0.11, LEAF_DARK), (-0.04, 1.46, -0.40, 0.10, LEAF),
        (0.22, 2.10, 0.10, 0.11, LEAF), (-0.16, 2.06, -0.10, 0.10, LEAF_DARK),
        (0.42, 1.24, -0.18, 0.09, LEAF), (-0.38, 1.20, 0.14, 0.09, LEAF_DARK),
    ]
    for i, (x, y, z, r, mat) in enumerate(tufts):
        blob((x, y, z), r, mat, scale=(1.0, 0.85, 1.0), jitter=0.24, seed=40 + i, rings=4, sides=8)
        foliage((x, y, z), r * 1.15, 4, mat, seed=40 + i, size=0.22)


def build_conifer():
    tube([((0.0, 0.0, 0.0), 0.055), ((0.0, 0.55, 0.0), 0.042), ((0.0, 1.10, 0.0), 0.032)], BARK, sides=10)
    # Six tiers with a ring of drooping branch tufts under each: the cones alone read as a party hat, the tufts
    # give the stepped, ragged outline a conifer has.
    tiers = [(0.46, 0.46, 0.50), (0.80, 0.39, 0.48), (1.14, 0.32, 0.46), (1.46, 0.25, 0.44),
             (1.76, 0.18, 0.42), (2.00, 0.11, 0.38)]
    for i, (y, r, h) in enumerate(tiers):
        mat = LEAF if i % 2 else LEAF_DARK
        cone((0.0, y + h, 0.0), (0.0, y, 0.0), r, mat, sides=14)
        foliage((0.0, y + h * 0.35, 0.0), r * 0.90, 9, mat, seed=70 + i, size=0.22)
        count = max(5, int(round(r * 26)))
        for k in range(count):
            ang = 2.0 * math.pi * k / count + 0.3 * i
            rr = r * 0.92
            blob((math.cos(ang) * rr, y + 0.05, math.sin(ang) * rr), max(0.045, r * 0.24),
                 LEAF_DARK if i % 2 else LEAF, scale=(1.1, 0.62, 1.1), jitter=0.22, seed=60 + i * 7 + k,
                 rings=4, sides=7)


def build_palm():
    trunk = []
    for i in range(6):
        t = i / 5.0
        trunk.append(((0.10 * t * t, 2.05 * t, 0.04 * t * t), 0.058 - 0.024 * t))
    tube(trunk, BARK, sides=9)
    crown = trunk[-1][0]
    for k in range(9):
        ang = 2.0 * math.pi * k / 9.0 + 0.2
        frond(crown, (math.cos(ang), math.sin(ang)), 0.85 + 0.12 * (k % 2), 0.15, 0.55,
              LEAF if k % 2 else LEAF_DARK, segments=6)
    # A second, shorter ring in the gaps of the first: the crown reads as a full head of fronds.
    for k in range(9):
        ang = 2.0 * math.pi * (k + 0.5) / 9.0 + 0.2
        frond(crown, (math.cos(ang), math.sin(ang)), 0.52 + 0.08 * (k % 2), 0.12, 0.34,
              LEAF_DARK if k % 2 else LEAF, segments=4)
    blob((crown[0], crown[1] - 0.02, crown[2]), 0.10, BARK, scale=(1.0, 0.8, 1.0), rings=4, sides=8)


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
            blob((x, y, z), r, mat, scale=sc, rings=4, sides=8, jitter=0.22, seed=seed)
            foliage((x, y, z), r * 1.15, 4, mat, seed=seed, size=0.13)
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
            blob((x, y, z), r, mat, scale=sc, rings=4, sides=8, jitter=0.22, seed=seed)
            foliage((x, y, z), r * 1.15, 4, mat, seed=seed, size=0.14)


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
