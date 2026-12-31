"""Writes body_base.npz, the undressed body of the pedestrians (bodymesh.py), standing the way their rig stands.

    blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/save_body_base.py -- <human_base_meshes_bundle.blend>

The source is Blender Studio's Human Base Meshes 1.4.1 (CC0, https://www.blender.org/download/demo-files/): "Body Male -
Realistic" and "Body Female - Realistic" at the first multires level, the same bodies the faces (save_face_base.py) and the hands are from. It stands with its
arms and legs spread; here the arms are let down and the legs put side by side, and what the turns pinch at the armpits and
the groin is given its own relief back (a "delta mush"). The head and the hands are cut away.

The two are one mesh in two shapes: point i of the one is point i of the other. So the blends and the cuts are the man's for
both, and a garment made on the man can be carried over to the woman (bodymesh.Carry).

Arrays, metres, x to the side, y to the back, z up, the soles on z = 0: `points` and `points_f` (n, 3; the man and the woman), `faces` (m, 4), `arm` and `leg` (n)
how far a point belongs to a limb, 0..1, `neck` (n) 1 along the jaw and the hairline, where the ped's own neck takes over, `shade` and `shade_f`
(n) how much of the sky a point sees with the limbs held out. Left and right are each other's mirror. The joints are in bodymesh.py.
"""
import os
import sys

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bodymesh  # noqa: E402

# The joints of the source on the left side.
SOURCE = {"shoulder": (0.190, 0.012, 1.345), "elbow": (0.290, 0.008, 1.080), "wrist": (0.374, -0.062, 0.880),
          "hip": (0.096, -0.012, 0.862), "knee": (0.133, 0.010, 0.478), "ankle": (0.172, 0.055, 0.105), "toe": (0.222, -0.075, 0.020)}
SOURCE_F = {"shoulder": (0.1635, 0.0172, 1.3088), "elbow": (0.232, 0.0279, 1.0488), "wrist": (0.3415, -0.0249, 0.8556),
            "hip": (0.0956, -0.0063, 0.853), "knee": (0.1063, 0.0027, 0.4755), "ankle": (0.122, 0.038, 0.1078), "toe": (0.1474, -0.0897, 0.0169)}
HAND_CUT = 0.030                       # how far past the wrist the arm goes on
# Where the jaw and the nape end and the neck begins: (y, z), as in save_face_base.py
JAWLINE = np.array([(-0.20, 1.458), (-0.090, 1.458), (-0.075, 1.476), (-0.058, 1.498), (-0.040, 1.521), (-0.020, 1.528), (0.10, 1.528)])
SHADE_REACH, SHADE_RAYS = 0.110, 160   # metres


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


bpy.ops.wm.open_mainfile(filepath=os.path.abspath(sys.argv[sys.argv.index("--") + 1]), use_scripts=False)
scene = bpy.data.scenes.new("base")
bpy.context.window.scene = scene


def body(name):
    ob = bpy.data.objects[name].copy()
    ob.location = (0.0, 0.0, 0.0)
    scene.collection.objects.link(ob)
    ob.modifiers[0].levels = ob.modifiers[0].render_levels = 1
    bpy.context.view_layer.update()
    mesh = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).data
    v = np.array([q.co for q in mesh.vertices])
    v[:, 2] -= v[:, 2].min()
    return v, np.array([tuple(q.vertices) for q in mesh.polygons])


v, f = body("GEO-body_male_realistic")
woman, f_ = body("GEO-body_female_realistic")
if {frozenset(q) for q in f.tolist()} != {frozenset(q) for q in f_.tolist()}:     # (the order of the faces is not the same)
    raise SystemExit("the two bodies are no longer one mesh")


def open_sky(v, f):
    """How much of the half-space over every point is open, no further than SHADE_REACH."""
    n = np.zeros_like(v)
    for k in range(4):
        a, b, c = v[f[:, k - 1]], v[f[:, k]], v[f[:, (k + 1) % 4]]
        np.add.at(n, f[:, k], np.cross(c - b, a - b))
    tree = BVHTree.FromPolygons([Vector(q) for q in v], [tuple(int(i) for i in q) for q in f])
    rays = []
    for i in range(SHADE_RAYS):
        h = np.sqrt((i + 0.5) / SHADE_RAYS)
        rays.append((np.sqrt(1.0 - h * h) * np.cos(i * 2.399963), np.sqrt(1.0 - h * h) * np.sin(i * 2.399963), h))
    out = np.ones(len(v))
    for i in np.where((v[:, 0] > -0.002) & (v[:, 2] < 1.56))[0]:
        m = Vector(n[i]).normalized()
        t1 = m.orthogonal().normalized()
        t2 = m.cross(t1)
        at, dark = Vector(v[i]) + m * 0.0015, 0.0
        for a, b, h in rays:
            hit = tree.ray_cast(at, t1 * a + t2 * b + m * h, SHADE_REACH)
            if hit[0] is not None:
                dark += 1.0 - hit[3] / SHADE_REACH
        out[i] = 1.0 - dark / SHADE_RAYS
    return out


sky, sky_f = open_sky(v, f), open_sky(woman, f)

# the left half, closed again as a mirror: the two sides of the source differ by a fraction of a millimetre
centre = v[f].mean(1)
half = f[centre[:, 0] > 0.0]
used = np.unique(half)
index = -np.ones(len(v), int)
index[used] = np.arange(len(used))
v, woman, f, sky, sky_f = v[used], woman[used], index[half], sky[used], sky_f[used]
edges = np.sort(np.concatenate([f[:, [0, 1]], f[:, [1, 2]], f[:, [2, 3]], f[:, [3, 0]]]), axis=1)
uniq, count = np.unique(edges, axis=0, return_counts=True)
rim = np.unique(uniq[count == 1])
middle = np.zeros(len(v), bool)
middle[rim] = np.abs(v[rim, 0]) < 0.004
v[middle, 0] = woman[middle, 0] = 0.0
a_, b_ = uniq[:, 0], uniq[:, 1]
degree = np.bincount(np.concatenate([a_, b_]), minlength=len(v)).astype(float)


def spread(q):
    """The mean of every point's neighbours; the mirror gives the middle line its other half."""
    out = np.zeros_like(q)
    np.add.at(out, a_, q[b_])
    np.add.at(out, b_, q[a_])
    return out / (degree[:, None] if q.ndim == 2 else degree)


J = {k: np.array(q) for k, q in SOURCE.items()}
x, y, z = v.T
# the arm: beyond a plane that runs from the armpit to the top of the shoulder
way = J["elbow"] - J["shoulder"]
way = way / np.linalg.norm(way)
cut = np.array([0.905, 0.0, -0.425])                    # its normal: half way between the two directions of the arm
out = (v - (0.188, 0.0, 1.290)) @ cut
arm = smooth(-0.045, 0.045, out) * ((z > 1.12) | (x > 0.205 + np.maximum(0.0, 1.08 - z) * 0.32))
fore = smooth(-0.055, 0.055, (v - J["elbow"]) @ ((J["wrist"] - J["shoulder"]) / np.linalg.norm(J["wrist"] - J["shoulder"]))) * (arm > 0.99)
free = (arm <= 0.0) & (z < 1.0)
leg = smooth(0.905, 0.745, z - 0.30 * np.maximum(x - 0.08, 0.0)) * free
shin = smooth(0.545, 0.415, z) * free
foot = smooth(0.135, 0.065, z) * free
for _ in range(12):                                     # the bounds of the blends run smoothly over the mesh
    arm, leg = 0.5 * arm + 0.5 * spread(arm), 0.5 * leg + 0.5 * spread(leg)


def rotation(a, b):
    """The shortest turn that takes the direction a to b."""
    a, b = a / np.linalg.norm(a), b / np.linalg.norm(b)
    c = np.cross(a, b)
    k = np.array([[0, -c[2], c[1]], [c[2], 0, -c[0]], [-c[1], c[0], 0]])
    return np.eye(3) + k + k @ k / (1.0 + a @ b)




def bone(J, T, a, b):
    """A segment laid on its place: turned, and drawn along its own axis to the new length."""
    d, e = J[b] - J[a], T[b] - T[a]
    along = d / np.linalg.norm(d)
    k = np.linalg.norm(e) / np.linalg.norm(d)
    r = rotation(d, e) @ (np.eye(3) + (k - 1.0) * np.outer(along, along))
    return lambda q: T[a] + (q - J[a]) @ r.T


def the_foot(J, T, q):
    d = J["toe"] - J["ankle"]
    e = T["toe"] - T["ankle"]
    turn = np.arctan2(e[0], -e[1]) - np.arctan2(d[0], -d[1])
    c, s = np.cos(turn), np.sin(turn)
    r = np.array([[c, -s, 0.0], [s, c, 0.0], [0.0, 0.0, 1.0]])
    return T["ankle"] + (q - J["ankle"]) @ r.T


def pose(J, T, q):
    trunk = q
    upper, lower = bone(J, T, "shoulder", "elbow")(q), bone(J, T, "elbow", "wrist")(q)
    thigh, calf, sole = bone(J, T, "hip", "knee")(q), bone(J, T, "knee", "ankle")(q), the_foot(J, T, q)
    a = upper + (lower - upper) * fore[:, None]
    g = thigh + (calf - thigh) * shin[:, None]
    g = g + (sole - g) * foot[:, None]
    p = trunk + (a - trunk) * arm[:, None]
    return p + (g - p) * leg[:, None]


def frames(q):
    n = np.zeros_like(q)
    for k in range(4):
        a, b, c = q[f[:, k - 1]], q[f[:, k]], q[f[:, (k + 1) % 4]]
        np.add.at(n, f[:, k], np.cross(c - b, a - b))
    n[middle, 0] = 0.0
    n /= np.linalg.norm(n, axis=1)[:, None] + 1e-15
    t = q[first] - q
    t -= n * (t * n).sum(1)[:, None]
    t /= np.linalg.norm(t, axis=1)[:, None] + 1e-15
    return np.stack([t, np.cross(n, t), n], 2)


first = np.zeros(len(v), int)
first[a_] = b_
first[b_] = a_
fixed = np.zeros(len(v), bool)
fixed[rim] = True


def relaxed(q, rounds=40):
    q = q.copy()
    for _ in range(rounds):
        m = spread(q)
        m[middle, 0] = 0.0
        m[fixed & ~middle] = q[fixed & ~middle]
        q += 0.6 * (m - q)
    return q


bent = np.maximum.reduce([4.0 * w * (1.0 - w) for w in (arm, leg, fore, shin * 0.6, foot)])
for _ in range(6):
    bent = np.maximum(bent, 0.92 * spread(bent))


def stood(v, source, target):
    """The body with its arms down and its legs together: where the skin bends, the smoothed body carries the relief of the
    unbent one."""
    relief = np.einsum("nji,nj->ni", frames(relaxed(v)), v - relaxed(v))
    posed = pose({k: np.array(q) for k, q in source.items()}, {k: np.array(q) for k, q in target.items()}, v)
    soft = relaxed(posed)
    mushed = soft + np.einsum("nij,nj->ni", frames(soft), relief)
    posed += (mushed - posed) * smooth(0.0, 0.35, bent)[:, None]
    # the two thighs do not reach into each other
    posed[:, 0] = np.where(middle, 0.0, np.maximum(posed[:, 0], 0.0012 * (leg > 0.02) + 0.0004))
    return posed


posed = stood(v, SOURCE, bodymesh.JOINTS)
woman = stood(woman, SOURCE_F, bodymesh.JOINTS_F)

below = np.interp(v[:, 1], JAWLINE[:, 0], JAWLINE[:, 1]) - v[:, 2]
neck = smooth(0.050, 0.004, below) * (arm <= 0.0)
keep = (below[f].min(1) > 0.0) & ~((arm[f].min(1) > 0.5) & (posed[f][:, :, 2].max(1) < bodymesh.JOINTS["wrist"][2] - HAND_CUT))
f = f[keep]
used = np.unique(f)
index = -np.ones(len(v), int)
index[used] = np.arange(len(used))
v, woman, f, middle = posed[used], woman[used], index[f], middle[used]
share = [q[used] for q in (arm, leg, neck, sky, sky_f)]
# the other half
twin = np.arange(len(v))
twin[~middle] = len(v) + np.arange((~middle).sum())
points, points_f = (np.concatenate([q, q[~middle] * (-1.0, 1.0, 1.0)]).astype(np.float32) for q in (v, woman))
faces = np.concatenate([f, twin[f][:, ::-1]])
arm, leg, neck, sky, sky_f = (np.concatenate([q, q[~middle]]).astype(np.float32) for q in share)
np.savez_compressed(os.path.join(HERE, "body_base.npz"), points=points, points_f=points_f, faces=faces.astype(np.int32),
                    arm=arm, leg=leg, neck=neck, shade=sky, shade_f=sky_f)
print("body_base.npz: %d points, %d faces" % (len(points), len(faces)))
