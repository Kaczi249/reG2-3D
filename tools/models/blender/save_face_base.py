"""Writes face_base.npz, the head every pedestrian's face is shaped from (facemesh.py).

    blender -b --factory-startup --python tools/models/blender/save_face_base.py -- <human_base_meshes_bundle.blend>

The source is Blender Studio's Human Base Meshes 1.4.1 (CC0, https://www.blender.org/download/demo-files/): the heads of
"Body Male - Realistic" and "Body Female - Realistic" at the first multires level. The two share one topology, so a face can
lie anywhere between them. Kept: the skin from the forehead to the top of the neck, without what nobody sees (the inside
of the mouth, the sockets, the nose behind the nostrils) and without the ears, which build_ped.py makes itself.

Arrays, metres, x to the side, y to the back, z up, the origin where the body has it: `male`, `female` (n, 3), `faces` (m, 4),
`lip` (m) 1 on the red of the lips, `neck` (n) 0 on the head .. 1 on the neck, `crease` (n) 1 in the line between
the lips, `lash` the vertices along the edge of the
left upper lid from the inner corner to the outer.
"""
import os
import sys
from collections import defaultdict

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
EYE = np.array([0.0329, -0.1218, 1.5737])       # the male's eyeball
EYE_R = 0.0120
EAR = (-0.034, 1.553, 0.028, 0.038)             # y, z and the half axes of what is cut out for the ear
# Where the jaw and the nape end and the neck begins: (y, z)
JAWLINE = np.array([(-0.20, 1.452), (-0.090, 1.452), (-0.075, 1.470), (-0.058, 1.492), (-0.040, 1.515), (-0.020, 1.522), (0.020, 1.522), (0.10, 1.522)])
TOP = 1.640


def body(name):
    source = bpy.data.objects[name]
    ob = source.copy()
    ob.location = (0.0, 0.0, 0.0)
    scene.collection.objects.link(ob)
    ob.modifiers[0].levels = ob.modifiers[0].render_levels = 1
    bpy.context.view_layer.update()
    mesh = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).data
    return np.array([v.co for v in mesh.vertices]), np.array([tuple(q.vertices) for q in mesh.polygons])


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


bpy.ops.wm.open_mainfile(filepath=os.path.abspath(sys.argv[sys.argv.index("--") + 1]), use_scripts=False)
scene = bpy.data.scenes.new("base")
bpy.context.window.scene = scene
male, faces = body("GEO-body_male_realistic")
female, _ = body("GEO-body_female_realistic")
female = female + np.array([0.0, -0.0002, EYE[2] - 1.5344])
assert len(male) == len(female)
for v in (male, female):
    v[np.abs(v[:, 0]) < 4e-4, 0] = 0.0

around = defaultdict(set)
of_edge = defaultdict(list)
for k, f in enumerate(faces):
    for a, b in zip(f, np.roll(f, -1)):
        around[a].add(b)
        around[b].add(a)
        of_edge[frozenset((a, b))].append(k)


def loop(a, b):
    """The edge loop that runs through a and b."""
    out = [a, b]
    while len(out) < 400:
        a, b = out[-2:]
        if len(around[b]) != 4:
            return out
        near = set(of_edge[frozenset((a, b))])
        c = next((c for c in around[b] if c != a and not near & set(of_edge[frozenset((b, c))])), None)
        if c is None or c == out[0]:
            return out
        out.append(c)
    return out


def flood(start, walls):
    walls = {frozenset(e) for e in walls}
    seen, todo = set(start), list(start)
    while todo:
        f = faces[todo.pop()]
        for a, b in zip(f, np.roll(f, -1)):
            if frozenset((a, b)) not in walls:
                for k in of_edge[frozenset((a, b))]:
                    if k not in seen:
                        seen.add(k)
                        todo.append(k)
    return seen


def nearest(point, y_max=-0.10):
    d = np.linalg.norm(male - np.asarray(point), axis=1) + 10.0 * (male[:, 1] > y_max)
    return int(d.argmin())


def ring(point):
    v = nearest(point)
    w = max(around[v], key=lambda j: male[j, 0])
    return loop(v, w)


# the red of the lips: inside the loop on the crest of the upper lip; the lower lip goes one loop further down
centre = male[faces].mean(1)
upper, lower = ring((0.0, -0.1551, 1.5088)), ring((0.0, -0.1533, 1.4950))
seam = nearest((0.0, -0.1488, 1.5026))
start = [k for k in range(len(faces)) if seam in faces[k]]
inner = flood(start, zip(upper, upper[1:] + upper[:1]))
outer = flood(start, zip(lower, lower[1:] + lower[:1]))
assert len(inner) < len(outer) < 5000, (len(inner), len(outer))
lips = inner | {k for k in outer if centre[k, 2] < 1.5005 and abs(centre[k, 0]) < 0.0255}

# the crease between the lips: 1 inside the innermost loop, fading over the two loops outside it
crease = np.zeros(len(male))
for point, value in (((0.0, -0.1531, 1.5041), 0.30), ((0.0, -0.1512, 1.5028), 0.75)):
    crease[ring(point)] = value
    if value > 0.5:
        ends = ring(point)
        for k in flood(start, zip(ends, ends[1:] + ends[:1])):
            for i in faces[k]:
                crease[i] = max(crease[i], 1.0 if i not in ends else value)

# what the light reaches: rays from the middle of every face, past the eyeballs
z_ok = (centre[:, 2] > 1.40) & (centre[:, 2] < 1.70) & (np.abs(centre[:, 0]) < 0.11)
near = np.where(z_ok)[0]
tree = BVHTree.FromPolygons([Vector(v) for v in male], [tuple(int(i) for i in faces[k]) for k in near])
normal = np.cross(male[faces[:, 2]] - male[faces[:, 0]], male[faces[:, 3]] - male[faces[:, 1]])
normal /= np.linalg.norm(normal, axis=1)[:, None] + 1e-12
rng = np.random.default_rng(1)
rays = rng.normal(size=(160, 3))
rays /= np.linalg.norm(rays, axis=1)[:, None]
lit = set()
for k in near:
    n, at = normal[k], centre[k] + normal[k] * 2e-5
    count = 0
    for d in rays:
        if d @ n <= 0.05 or tree.ray_cast(Vector(at), Vector(d), 0.4)[0] is not None:
            continue
        blocked = False
        for side in (1.0, -1.0):
            o = at - EYE * (side, 1.0, 1.0)
            b = o @ d
            q = b * b - (o @ o - EYE_R ** 2)
            blocked = blocked or (q > 0.0 and -b + q ** 0.5 > 0.0)
        count += not blocked
        if count > 1:
            break
    if count > 1:
        lit.add(int(k))
points = {int(i) for k in lit for i in faces[k]}      # and one face more all round
lit |= {int(k) for k in near if any(int(i) in points for i in faces[k])}

dark, seen = set(int(k) for k in near) - lit, set()    # a small patch the rays missed is a gap in the skin, not a cavity
for first in dark:
    if first not in seen:
        patch, todo = {first}, [first]
        while todo:
            f = faces[todo.pop()]
            for a, b in zip(f, np.roll(f, -1)):
                for k in of_edge[frozenset((a, b))]:
                    if k in dark and k not in patch:
                        patch.add(k)
                        todo.append(k)
        seen |= patch
        if len(patch) < 40:
            lit |= patch

below = np.interp(male[:, 1], JAWLINE[:, 0], JAWLINE[:, 1]) - male[:, 2]
deep = 0.020 + 0.014 * smooth(-0.045, 0.0, male[:, 1])      # the nape runs into the neck more slowly than the jaw
neck = smooth(0.0, 1.0, below / deep)
ear = ((centre[:, 1] - EAR[0]) / EAR[2]) ** 2 + ((centre[:, 2] - EAR[1]) / EAR[3]) ** 2 < 1.0
keep = [k for k in sorted(lit) if (below / deep)[faces[k]].min() < 1.15 and male[faces[k], 2].min() < TOP
        and not (ear[k] and abs(centre[k, 0]) > 0.045)]
# the largest piece only
kept = set(keep)
start = nearest((0.0, -0.1420, 1.6040))
part = {k for k in keep if start in faces[k]}
todo = list(part)
while todo:
    f = faces[todo.pop()]
    for a, b in zip(f, np.roll(f, -1)):
        for k in of_edge[frozenset((a, b))]:
            if k in kept and k not in part:
                part.add(k)
                todo.append(k)
keep = sorted(part)

# the ears' holes: closed with rings that draw in to the middle; the ear of build_ped.py stands over it
quads = [list(faces[k]) for k in keep]
red = [k in lips for k in keep]
heads = [list(male), list(female)]
neck, crease = list(neck), list(crease)
edges = defaultdict(int)
for f in quads:
    for a, b in zip(f, f[1:] + f[:1]):
        edges[(a, b)] += 1
free = {a: b for (a, b) in edges if (b, a) not in edges}
seen = set()
for first in list(free):
    if first in seen:
        continue
    hole = [first]
    while free[hole[-1]] != first:
        hole.append(free[hole[-1]])
        if len(hole) > 2000:
            raise SystemExit("an open border that does not close")
    seen |= set(hole)
    mid = male[hole].mean(0)
    if abs(mid[0]) < 0.045 or abs(mid[2] - EAR[1]) > 0.02:
        print("border of %d points about %s" % (len(hole), mid.round(3)))
        continue
    print("ear closed: %d points" % len(hole))
    rows = [hole]
    for share in (0.72, 0.42, 0.15):
        row = []
        for i in hole:
            row.append(len(neck))
            for h in heads:
                m = np.mean([h[j] for j in hole], axis=0)
                h.append(m + (h[i] - m) * share)
            neck.append(0.0)
            crease.append(0.0)
        rows.append(row)
    n = len(hole)
    for a, b in zip(rows, rows[1:]):
        for i in range(n):
            quads.append([a[(i + 1) % n], a[i], b[i], b[(i + 1) % n]])
            red.append(False)
    tip = len(neck)
    for h in heads:
        h.append(np.mean([h[j] for j in hole], axis=0))
    neck.append(0.0)
    crease.append(0.0)
    for i in range(n):
        quads.append([rows[-1][(i + 1) % n], rows[-1][i], tip, tip])
        red.append(False)

# the edge of the upper lid: the loop nearest to the ball's front edge above the pupil
column = [i for i in {i for f in quads for i in f if i < len(male)}
          if abs(male[i, 0] - EYE[0]) < 0.0012 and 1.574 < male[i, 2] < 1.584 and male[i, 1] < -0.128]
edge = min(column, key=lambda i: male[i, 2] + 0.6 * male[i, 1])
# the skin round the ears' holes was drawn out into them: it is let go flat
links = defaultdict(set)
for f in quads:
    for a, b in zip(f, f[1:] + f[:1]):
        if a != b:
            links[a].add(b)
            links[b].add(a)
m = np.array(heads[0])
soft = [i for i in links if abs(m[i, 0]) > 0.045 and ((m[i, 1] - EAR[0]) / EAR[2]) ** 2 + ((m[i, 2] - EAR[1]) / EAR[3]) ** 2 < 1.45 ** 2]
for h in heads:
    for _ in range(150):
        moved = [np.mean([h[j] for j in links[i]], axis=0) for i in soft]
        for i, q in zip(soft, moved):
            h[i] = q

used = sorted({i for f in quads for i in f})
index = {i: k for k, i in enumerate(used)}
halves = []
for pick in (min, max):                              # towards the nose, then towards the temple, as far as it stays an edge
    half = loop(edge, pick(around[edge], key=lambda j: male[j, 0]))
    end = pick(range(len(half)), key=lambda k: male[half[k], 0] if half[k] in index and k < 25 else male[edge, 0])
    halves.append(half[:end + 1])
lash = halves[0][:0:-1] + halves[1]
print("lash", (male[lash] * 1000).round(1).tolist())
np.savez_compressed(os.path.join(HERE, "face_base.npz"),
                    male=np.array(heads[0])[used].astype(np.float32), female=np.array(heads[1])[used].astype(np.float32),
                    faces=np.array([[index[i] for i in f] for f in quads], np.int32), lip=np.array(red, np.uint8),
                    neck=np.array(neck)[used].astype(np.float32), crease=np.array(crease)[used].astype(np.float32), lash=np.array([index[i] for i in lash], np.int32))
print("face_base.npz: %d points, %d faces, %d on the lips, %d along the lash" % (len(used), len(quads), sum(red), len(lash)))
