"""Generates the pedestrian models: a skinned humanoid per ped file.

The output is installed in addons/models/peds (ped_000/158/316): lofted torso and limbs, a neck, a head with jaw, nose,
ears and a hair cap, hands with a thumb, feet with a toe. 1184 triangles each; the rig, the weights and the glTF
writer are here, so the cars' generator can reuse them.


The rig keeps the bone names and proportions the game and the renderer already use (Root, Pelvis, Torso, Head,
UpperArm/ForeArm/Hand .L/.R, Thigh/Calf/Foot .L/.R), so the walk cycle and the sprite-derived scaling keep working.
What changes is the geometry: separate upper arm, forearm and hand, thigh, calf and foot, a head with a face, a nose,
ears and a hair cap, and enough segments that elbows and knees actually bend somewhere.

    python3 tools/models/peds.py --dump-spec <ped_spec.json>   # the spec the Blender builders read

The ped_000/158/316.glb files are no longer written here: tools/models/blender/build_ped_scan.py builds them from the
scanned character in assets/models/peds/src/human_src.blend, using this file's spec for the rig and the three builds.
`--procedural <folder>` still writes the old procedural body (for comparison / fallback).

Materials carry the six names the renderer maps to the sprite's colours (ped_shirt, ped_pants, ped_skin, ped_hair,
ped_shoes, ped_sleeve), so a body is painted from the very sprite it stands in for.
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import json
import math
import os
import struct
import sys

# Height of the rig in model units (0.422 as the original files, which the renderer divides the sprite height by).
HEIGHT = 0.422

# The six names the renderer maps to the sprite's palette slots, plus the eye white: a name outside those six keeps
# the colour the file gives it, so the whites are white whatever the pedestrian's palette happens to be.
MATERIALS = ["ped_shirt", "ped_pants", "ped_skin", "ped_hair", "ped_shoes", "ped_sleeve", "ped_eye"]
SHIRT, PANTS, SKIN, HAIR, SHOES, SLEEVE, EYE = range(7)
MATERIAL_BASE = {"ped_eye": (0.84, 0.84, 0.80)}

# The fingers: four fingers and a thumb per hand, two bones each (proximal and distal). The hand mesh is modelled
# closed round a weapon's grip (build_ped.py: the grip channel |x| 0.0584..0.0656, y 0.154..0.170, z -0.002..0.014),
# so the rest pose is a grip and the bones sit on that curl: the knuckle at |x| 0.0674, y 0.1574 and the middle joint
# at |x| 0.0578, y 0.1548 for the four fingers (stacked 4.2 mm apart front to back, the index at -z); the thumb
# sits on the palm's own inner face: the Thumb1 joint at (0.0580, 0.1754, -0.0040) (the palm's surface under the
# thenar, |x| 0.0594 there) and Thumb2 at (0.0625, 0.1699, -0.0050), so its distal half presses the grip's front-top
# corner. Turn 784: the thumb used to run from (0.0680, 0.1740, -0.0028) — the outboard face of the palm — to
# (0.0568, 0.1658, -0.0042) across the palm's thickness, which in an open hand read as a peg sticking out of the
# palm's side. `sx` is -1 for the right hand (x negative) and +1 for the left. The renderer opens the fingers by
# rotating the proximal and distal bones about z (the thumb about x) — models3d_draw.cpp JointPose, and the mirror
# in tools/models/pedpose.py.
def _finger_bones(side, sx):
    out = []
    for name, fz in (("Index", -0.0017), ("Middle", 0.0025), ("Ring", 0.0067), ("Little", 0.0109)):
        out.append((name + "1." + side, "Hand." + side, (sx * 0.0054, -0.0225, fz)))
        out.append((name + "2." + side, name + "1." + side, (-sx * 0.0096, -0.0026, 0.0)))
    out.append(("Thumb1." + side, "Hand." + side, (-sx * 0.0040, -0.0045, -0.0040)))
    out.append(("Thumb2." + side, "Thumb1." + side, (sx * 0.0045, -0.0055, -0.0010)))
    return out


# name, parent, translation from the parent (x, y, z), in model units
BONES = [
    ("Root", None, (0.0, 0.0, 0.0)),
    ("Pelvis", "Root", (0.0, 0.1932, 0.0)),
    ("Spine", "Pelvis", (0.0, 0.0200, 0.0)),
    # The back bends through three joints between the waist and the chest: one bone for the whole torso folded it like
    # a plank when the body bent (running, aiming, going down), two bent it once every third of the way. The offsets
    # add up to where the chest used to sit, so the rest pose and every part of the mesh stay where they were.
    ("Spine2", "Spine", (0.0, 0.0078, 0.0)),
    ("Spine3", "Spine2", (0.0, 0.0073, 0.0)),
    ("Chest", "Spine3", (0.0, 0.0073, 0.0)),
    ("Neck", "Chest", (0.0, 0.0950, 0.0)),
    # A second neck joint: the head keeps itself level through two joints instead of one (the walk's bob and the
    # lean of a run both pass through it).
    ("Neck2", "Neck", (0.0, 0.0090, 0.0)),
    ("Head", "Neck2", (0.0, 0.0091, 0.0)),
    ("Shoulder.L", "Chest", (0.0300, 0.0660, 0.0)),
    ("UpperArm.L", "Shoulder.L", (0.0320, 0.0040, 0.0)),
    ("ForeArm.L", "UpperArm.L", (0.0, -0.0707, 0.0)),
    ("Hand.L", "ForeArm.L", (0.0, -0.0550, 0.0)),
    *_finger_bones("L", 1.0),
    ("Shoulder.R", "Chest", (-0.0300, 0.0660, 0.0)),
    ("UpperArm.R", "Shoulder.R", (-0.0320, 0.0040, 0.0)),
    ("ForeArm.R", "UpperArm.R", (0.0, -0.0707, 0.0)),
    ("Hand.R", "ForeArm.R", (0.0, -0.0550, 0.0)),
    *_finger_bones("R", -1.0),
    # A hip joint between the pelvis and the thigh: the leg's swing then bends over two joints (hip and thigh) and
    # the leg can splay outwards when the knee comes up, instead of hinging at one point like a doll's leg.
    ("Hip.L", "Pelvis", (0.0090, -0.0040, 0.0)),
    ("Thigh.L", "Hip.L", (0.0169, -0.0060, 0.0)),
    ("Calf.L", "Thigh.L", (0.0, -0.0895, 0.0)),
    ("Foot.L", "Calf.L", (0.0, -0.0801, 0.0)),
    ("Toe.L", "Foot.L", (0.0, -0.0100, -0.0300)),
    ("Hip.R", "Pelvis", (-0.0090, -0.0040, 0.0)),
    ("Thigh.R", "Hip.R", (-0.0169, -0.0060, 0.0)),
    ("Calf.R", "Thigh.R", (0.0, -0.0895, 0.0)),
    ("Foot.R", "Calf.R", (0.0, -0.0801, 0.0)),
    ("Toe.R", "Foot.R", (0.0, -0.0100, -0.0300)),
]
# 47 bones: 27 for the body and 20 for the fingers (four fingers and a thumb, two bones each, per hand). The shader's
# skinning palette takes 48 (models3d_draw.cpp, uBones[48]).
assert len(BONES) == 47


def bone_index(name):
    for i, bone in enumerate(BONES):
        if bone[0] == name:
            return i
    raise KeyError(name)


def global_rest():
    """Each bone's rest transform in model space: the translations up the chain."""
    out = {}
    for name, parent, (x, y, z) in BONES:
        if parent is None:
            out[name] = (x, y, z)
        else:
            px, py, pz = out[parent]
            out[name] = (px + x, py + y, pz + z)
    return out


class Mesh:
    def __init__(self):
        self.pos = []
        self.nrm = []
        self.uv = []
        self.joints = []
        self.weights = []
        self.idx = []
        self.material = []

    def add(self, verts, normals, uvs, joints, weights, indices, material):
        base = len(self.pos) // 3
        self.pos.extend(verts)
        self.nrm.extend(normals)
        self.uv.extend(uvs)
        self.joints.extend(joints)
        self.weights.extend(weights)
        self.idx.extend([i + base for i in indices])
        self.material.extend([material] * (len(verts) // 3))


def capsule(mesh, a, b, radius, material, bone, rings=4, sides=8, taper=1.0):
    """A tapered tube between two points, capped, weighted to one bone."""
    ax, ay, az = a
    bx, by, bz = b
    dx, dy, dz = bx - ax, by - ay, bz - az
    length = math.sqrt(dx * dx + dy * dy + dz * dz)
    if length < 1e-6:
        return
    # A basis across the segment.
    up = (0.0, 1.0, 0.0) if abs(dy / length) < 0.9 else (1.0, 0.0, 0.0)
    ux = dy * up[2] - dz * up[1]
    uy = dz * up[0] - dx * up[2]
    uz = dx * up[1] - dy * up[0]
    ul = math.sqrt(ux * ux + uy * uy + uz * uz) or 1.0
    ux, uy, uz = ux / ul, uy / ul, uz / ul
    vx = (dy * uz - dz * uy) / length
    vy = (dz * ux - dx * uz) / length
    vz = (dx * uy - dy * ux) / length

    verts, normals, uvs, joints, weights, indices = [], [], [], [], [], []
    joint = float(bone_index(bone))
    for r in range(rings + 1):
        t = r / rings
        cx, cy, cz = ax + dx * t, ay + dy * t, az + dz * t
        rr = radius * (1.0 - (1.0 - taper) * t)
        for s in range(sides + 1):
            ang = 2.0 * math.pi * s / sides
            nx = math.cos(ang) * ux + math.sin(ang) * vx
            ny = math.cos(ang) * uy + math.sin(ang) * vy
            nz = math.cos(ang) * uz + math.sin(ang) * vz
            verts.extend([cx + nx * rr, cy + ny * rr, cz + nz * rr])
            normals.extend([nx, ny, nz])
            uvs.extend([s / sides, t])
            joints.extend([joint, -1.0, -1.0, -1.0])
            weights.extend([1.0, 0.0, 0.0, 0.0])
    for r in range(rings):
        for s in range(sides):
            i0 = r * (sides + 1) + s
            i1 = i0 + sides + 1
            indices.extend([i0, i1, i0 + 1, i0 + 1, i1, i1 + 1])
    mesh.add(verts, normals, uvs, joints, weights, indices, material)


def loft(mesh, profiles, material, bone, sides=12, cap=True):
    """A smooth tube through (point, radius) profiles, with rounded caps: the shape the limbs and the torso need."""
    if len(profiles) < 2:
        return
    verts, normals, uvs, joints, weights, indices = [], [], [], [], [], []
    joint = float(bone_index(bone))
    rings = len(profiles)
    # A frame per ring, carried along the path so the tube does not twist.
    frames = []
    for i, (p, _r) in enumerate(profiles):
        nxt = profiles[min(i + 1, rings - 1)][0]
        prv = profiles[max(i - 1, 0)][0]
        dx, dy, dz = nxt[0] - prv[0], nxt[1] - prv[1], nxt[2] - prv[2]
        length = math.sqrt(dx * dx + dy * dy + dz * dz) or 1.0
        dx, dy, dz = dx / length, dy / length, dz / length
        up = (0.0, 1.0, 0.0) if abs(dy) < 0.9 else (1.0, 0.0, 0.0)
        ux, uy, uz = dy * up[2] - dz * up[1], dz * up[0] - dx * up[2], dx * up[1] - dy * up[0]
        ul = math.sqrt(ux * ux + uy * uy + uz * uz) or 1.0
        ux, uy, uz = ux / ul, uy / ul, uz / ul
        vx = (dy * uz - dz * uy) / 1.0
        vy = (dz * ux - dx * uz) / 1.0
        vz = (dx * uy - dy * ux) / 1.0
        frames.append((ux, uy, uz, vx, vy, vz))
    for i, (p, r) in enumerate(profiles):
        ux, uy, uz, vx, vy, vz = frames[i]
        for s in range(sides + 1):
            ang = 2.0 * math.pi * s / sides
            nx = math.cos(ang) * ux + math.sin(ang) * vx
            ny = math.cos(ang) * uy + math.sin(ang) * vy
            nz = math.cos(ang) * uz + math.sin(ang) * vz
            verts.extend([p[0] + nx * r, p[1] + ny * r, p[2] + nz * r])
            normals.extend([nx, ny, nz])
            uvs.extend([s / sides, i / (rings - 1)])
            joints.extend([joint, -1.0, -1.0, -1.0])
            weights.extend([1.0, 0.0, 0.0, 0.0])
    for i in range(rings - 1):
        for s in range(sides):
            i0 = i * (sides + 1) + s
            i1 = i0 + sides + 1
            indices.extend([i0, i1, i0 + 1, i0 + 1, i1, i1 + 1])
    if cap:
        # A cap is a fan to the ring's centre, so the tube is closed without a second profile.
        for end, flip in ((0, True), (rings - 1, False)):
            p, r = profiles[end]
            centre_index = len(verts) // 3
            verts.extend([p[0], p[1], p[2]])
            nx = 0.0
            ny = -1.0 if flip else 1.0
            normals.extend([nx, ny, 0.0])
            uvs.extend([0.5, 0.5])
            joints.extend([joint, -1.0, -1.0, -1.0])
            weights.extend([1.0, 0.0, 0.0, 0.0])
            base = end * (sides + 1)
            for s in range(sides):
                a, b = base + s, base + s + 1
                indices.extend([centre_index, b, a] if flip else [centre_index, a, b])
    mesh.add(verts, normals, uvs, joints, weights, indices, material)


def box(mesh, centre, size, material, bone):
    cx, cy, cz = centre
    hx, hy, hz = size[0] / 2.0, size[1] / 2.0, size[2] / 2.0
    corners = [
        (cx - hx, cy - hy, cz - hz), (cx + hx, cy - hy, cz - hz),
        (cx + hx, cy + hy, cz - hz), (cx - hx, cy + hy, cz - hz),
        (cx - hx, cy - hy, cz + hz), (cx + hx, cy - hy, cz + hz),
        (cx + hx, cy + hy, cz + hz), (cx - hx, cy + hy, cz + hz),
    ]
    faces = [
        ((0, 1, 2, 3), (0, 0, -1)), ((5, 4, 7, 6), (0, 0, 1)),
        ((4, 0, 3, 7), (-1, 0, 0)), ((1, 5, 6, 2), (1, 0, 0)),
        ((3, 2, 6, 7), (0, 1, 0)), ((4, 5, 1, 0), (0, -1, 0)),
    ]
    verts, normals, uvs, joints, weights, indices = [], [], [], [], [], []
    joint = float(bone_index(bone))
    for quad, normal in faces:
        base = len(verts) // 3
        for k, ci in enumerate(quad):
            verts.extend(corners[ci])
            normals.extend(normal)
            uvs.extend([(0.0, 1.0), (1.0, 1.0), (1.0, 0.0), (0.0, 0.0)][k])
            joints.extend([joint, -1.0, -1.0, -1.0])
            weights.extend([1.0, 0.0, 0.0, 0.0])
        indices.extend([base, base + 1, base + 2, base, base + 2, base + 3])
    mesh.add(verts, normals, uvs, joints, weights, indices, material)


def sphere(mesh, centre, radius, material, bone, rings=6, sides=10, scale=(1.0, 1.0, 1.0)):
    cx, cy, cz = centre
    verts, normals, uvs, joints, weights, indices = [], [], [], [], [], []
    joint = float(bone_index(bone))
    for r in range(rings + 1):
        phi = math.pi * r / rings
        for s in range(sides + 1):
            theta = 2.0 * math.pi * s / sides
            nx = math.sin(phi) * math.cos(theta)
            ny = math.cos(phi)
            nz = math.sin(phi) * math.sin(theta)
            verts.extend([cx + nx * radius * scale[0], cy + ny * radius * scale[1], cz + nz * radius * scale[2]])
            normals.extend([nx, ny, nz])
            uvs.extend([s / sides, r / rings])
            joints.extend([joint, -1.0, -1.0, -1.0])
            weights.extend([1.0, 0.0, 0.0, 0.0])
    for r in range(rings):
        for s in range(sides):
            i0 = r * (sides + 1) + s
            i1 = i0 + sides + 1
            indices.extend([i0, i1, i0 + 1, i0 + 1, i1, i1 + 1])
    mesh.add(verts, normals, uvs, joints, weights, indices, material)


def build_ped(build):
    """build: 0 slim, 1 broad, 2 cop. The proportions change a little, so the three files are not the same body."""
    rest = global_rest()
    mesh = Mesh()
    girth = [0.95, 1.05, 1.00][build]
    height_scale = [1.00, 0.97, 1.03][build]

    def p(name):
        x, y, z = rest[name]
        return (x, y * height_scale, z)

    pelvis = p("Pelvis")
    spine = p("Spine")
    torso = p("Chest")
    neck = p("Neck")
    head = p("Head")

    # Torso: a loft through hips, waist, chest and shoulders, so it reads as a body and not a barrel. It is two
    # pieces on purpose: the waist bends on the Spine bone and the rib cage on the Chest, so a walking body twists at
    # the waist instead of turning as one block. The two rings at the seam are the same radius, so no crack shows.
    waist = spine[1] + 0.020
    loft(mesh, [
        ((0.0, pelvis[1] - 0.005, 0.0), 0.050 * girth),
        ((0.0, pelvis[1] + 0.018, 0.0), 0.048 * girth),
        ((0.0, waist, 0.0), 0.049 * girth),
    ], SHIRT, "Spine", sides=14)
    loft(mesh, [
        ((0.0, waist - 0.008, 0.0), 0.0495 * girth),
        ((0.0, waist + 0.014, 0.0), 0.052 * girth),
        ((0.0, torso[1] + 0.042, 0.0), 0.058 * girth),
        ((0.0, torso[1] + 0.062, 0.0), 0.050 * girth),
        ((0.0, torso[1] + 0.072, 0.0), 0.040 * girth),
    ], SHIRT, "Chest", sides=14)
    # Hips in the trousers, under the shirt: the seam is what the eye reads as a waist.
    loft(mesh, [
        ((0.0, pelvis[1] - 0.045, 0.0), 0.045 * girth),
        ((0.0, pelvis[1] - 0.010, 0.0), 0.052 * girth),
        ((0.0, pelvis[1] + 0.022, 0.0), 0.050 * girth),
    ], PANTS, "Pelvis", sides=14)
    # A collar, so the head does not grow straight out of the chest, and the neck between the two.
    loft(mesh, [
        ((0.0, torso[1] + 0.060, 0.0), 0.026 * girth),
        ((0.0, torso[1] + 0.076, 0.0), 0.023 * girth),
        ((0.0, neck[1] + 0.004, 0.0), 0.021 * girth),
        ((0.0, neck[1] + 0.014, 0.0), 0.020 * girth),
    ], SKIN, "Neck", sides=12)

    # Head. The first version read as a mask: a face plate wider than the skull, with two hair-coloured boxes for
    # eyes and a brow, which is sunglasses. This one is built the way a head is: a vault that is widest at the
    # temples, a jaw that narrows to a chin, a recessed eye socket with a white and a pupil in it, a nose that
    # projects from the face instead of a slab, and a hairline that crosses the forehead.
    skull_r = 0.0325 * (1.0 + 0.03 * build)
    face = -skull_r
    # The cranial vault: seven rings, widest at the temples (just above the eyes) and closing at the crown, so the
    # silhouette is a skull rather than a barrel.
    loft(mesh, [
        ((0.0, head[1] - 0.026, 0.001), skull_r * 0.60),
        ((0.0, head[1] - 0.017, 0.000), skull_r * 0.84),
        ((0.0, head[1] - 0.006, 0.000), skull_r * 0.98),
        ((0.0, head[1] + 0.006, 0.000), skull_r * 1.00),
        ((0.0, head[1] + 0.016, 0.000), skull_r * 0.92),
        ((0.0, head[1] + 0.025, 0.000), skull_r * 0.70),
        ((0.0, head[1] + 0.031, 0.000), skull_r * 0.36),
    ], SKIN, "Head", sides=16)
    # Jaw and chin: a wedge that is narrower than the skull, sitting under the face; the chin juts a little forward
    # because that is what a profile looks like.
    loft(mesh, [
        ((0.0, head[1] - 0.026, face * 0.30), skull_r * 0.42),
        ((0.0, head[1] - 0.019, face * 0.26), skull_r * 0.56),
        ((0.0, head[1] - 0.010, face * 0.18), skull_r * 0.68),
    ], SKIN, "Head", sides=12)
    box(mesh, (0.0, head[1] - 0.024, face * 0.74), (skull_r * 0.46, 0.009, skull_r * 0.30), SKIN, "Head")
    # The face: a shallow plane over the front of the skull, only as wide as the skull itself. It is what the eyes
    # and the nose are set into.
    box(mesh, (0.0, head[1] - 0.002, face * 0.86), (skull_r * 1.10, 0.030, 0.006), SKIN, "Head")
    # Eye sockets: a slightly darker recess (the hair colour is the darkest slot, and at this size a socket reads as
    # shade), then the white, then the pupil, then a lid over the top. The old eyes were one dark box each, which is
    # what made every pedestrian look like it was wearing sunglasses.
    for sx in (1.0, -1.0):
        eye_x = sx * skull_r * 0.44
        box(mesh, (eye_x, head[1] + 0.001, face * 0.90), (skull_r * 0.36, 0.010, 0.004), HAIR, "Head")
        box(mesh, (eye_x, head[1] + 0.001, face * 0.93), (skull_r * 0.28, 0.007, 0.004), EYE, "Head")
        box(mesh, (eye_x - sx * skull_r * 0.04, head[1] + 0.001, face * 0.96), (skull_r * 0.14, 0.007, 0.004),
            HAIR, "Head")
        # The upper lid and the brow above it: skin, with the eyebrow over it in hair colour.
        box(mesh, (eye_x, head[1] + 0.006, face * 0.95), (skull_r * 0.32, 0.004, 0.005), SKIN, "Head")
        box(mesh, (eye_x + sx * skull_r * 0.06, head[1] + 0.012, face * 0.92), (skull_r * 0.26, 0.003, 0.004),
            HAIR, "Head")
    # The nose: a small tapered tube standing proud of the face, from the bridge down to the tip, with nostrils read
    # as a darker line under it.
    loft(mesh, [
        ((0.0, head[1] + 0.006, face * 0.90), skull_r * 0.08),
        ((0.0, head[1] + 0.000, face * 1.00), skull_r * 0.11),
        ((0.0, head[1] - 0.006, face * 1.07), skull_r * 0.13),
        ((0.0, head[1] - 0.009, face * 1.00), skull_r * 0.09),
    ], SKIN, "Head", sides=8)
    # The mouth: a line, and a lower lip under it in skin so it is a mouth and not a black bar.
    box(mesh, (0.0, head[1] - 0.017, face * 0.88), (skull_r * 0.40, 0.0035, 0.004), HAIR, "Head")
    box(mesh, (0.0, head[1] - 0.021, face * 0.87), (skull_r * 0.34, 0.005, 0.005), SKIN, "Head")
    # Ears: thin slabs at the sides, set back a little and low, with a darker fold inside.
    for sx in (1.0, -1.0):
        box(mesh, (sx * skull_r * 0.94, head[1] - 0.004, 0.004), (0.005, 0.015, 0.010), SKIN, "Head")
        box(mesh, (sx * skull_r * 0.98, head[1] - 0.003, 0.006), (0.002, 0.008, 0.005), SKIN, "Head")
    # Hair: the crown and the back only, so the face stays clear. The hairline comes down over the forehead as a
    # separate band, and a sideburn sits in front of each ear — those two are what say which way the head faces when
    # the camera is behind it.
    # The cap starts below the crown and is a clear step outside the skull, so the scalp above the hairline is hair
    # rather than a thin rim of it: with the radii only 4 % apart the top of the head still read as bald.
    loft(mesh, [
        ((0.0, head[1] + 0.009, 0.001), skull_r * 1.06),
        ((0.0, head[1] + 0.014, 0.001), skull_r * 1.05),
        ((0.0, head[1] + 0.025, 0.001), skull_r * 0.93),
        ((0.0, head[1] + 0.034, 0.001), skull_r * 0.68),
        ((0.0, head[1] + 0.040, 0.001), skull_r * 0.34),
    ], HAIR, "Head", sides=16)
    for sx in (1.0, -1.0):
        box(mesh, (sx * skull_r * 0.90, head[1] + 0.004, face * 0.42), (0.006, 0.014, skull_r * 0.44), HAIR, "Head")
    # The back of the head: a panel in hair colour, without which the crown floats above a bare skull.
    box(mesh, (0.0, head[1] - 0.006, skull_r * 0.60), (skull_r * 1.86, 0.044, skull_r * 1.00), HAIR, "Head")

    # A belt: a dark band at the waist, which is what separates the shirt from the trousers at a distance, and a
    # plain hem below the shirt so the two colours meet on a line instead of a gradient.
    loft(mesh, [
        ((0.0, pelvis[1] + 0.012, 0.0), 0.0535 * girth),
        ((0.0, pelvis[1] + 0.022, 0.0), 0.0525 * girth),
    ], HAIR, "Pelvis", sides=14, cap=False)

    # Arms: shoulder, upper arm, elbow, forearm, wrist and a hand with a thumb. The first version had a 0.030-radius
    # ball sitting at x 0.070 on a torso of 0.064 — it stuck out past the rib cage and read as a pauldron. Now the
    # shoulder is part of the chest itself (the Shoulder bone carries it), the arm is thinner through the whole
    # length, and the upper arm hangs at x 0.064 instead of 0.075.
    for side, sign in ((".L", 1.0), (".R", -1.0)):
        sh = p("UpperArm" + side)
        shb = p("Shoulder" + side)
        el = p("ForeArm" + side)
        wr = p("Hand" + side)
        # The deltoid: a small cap on the Shoulder bone. Centred inside the chest's own radius (x 0.052 against the
        # torso's 0.052) and at the top of the rib cage, so the silhouette is a shoulder and not a slab; the old one
        # was a 0.030 ball at x 0.070 and the arm's first version started its tube at head height.
        sphere(mesh, (shb[0] - sign * 0.002, shb[1] - 0.010, 0.0), 0.019 * girth, SHIRT, "Shoulder" + side,
               rings=5, sides=10, scale=(1.00, 0.88, 0.98))
        loft(mesh, [
            ((sh[0] - sign * 0.004, sh[1] - 0.007, 0.0), 0.0145 * girth),
            ((sh[0], sh[1] - 0.018, 0.0), 0.0180 * girth),
            ((el[0], el[1] + 0.014, 0.0), 0.0170 * girth),
            ((el[0], el[1], 0.0), 0.0155 * girth),
        ], SHIRT, "UpperArm" + side, sides=10)
        loft(mesh, [
            ((el[0], el[1], 0.0), 0.0155 * girth),
            ((el[0] + (wr[0] - el[0]) * 0.5, el[1] + (wr[1] - el[1]) * 0.5, 0.0), 0.0145 * girth),
            ((wr[0], wr[1], 0.0), 0.012 * girth),
        ], SKIN, "ForeArm" + side, sides=10)
        # The hand: a palm and a thumb, enough to stop looking like a stump.
        loft(mesh, [
            ((wr[0], wr[1] - 0.002, 0.0), 0.013 * girth),
            ((wr[0], wr[1] - 0.020, 0.0), 0.012 * girth),
            ((wr[0], wr[1] - 0.032, 0.0), 0.008 * girth),
        ], SKIN, "Hand" + side, sides=10)
        box(mesh, (wr[0] - sign * 0.011, wr[1] - 0.018, -0.002), (0.008, 0.018, 0.010), SKIN, "Hand" + side)

    # Legs: thigh, knee, calf, ankle and a foot with a toe box.
    for side, sign in ((".L", 1.0), (".R", -1.0)):
        hip = p("Thigh" + side)
        knee = p("Calf" + side)
        ankle = p("Foot" + side)
        loft(mesh, [
            ((hip[0], hip[1] + 0.012, 0.0), 0.034 * girth),
            ((hip[0], hip[1] - 0.020, 0.0), 0.031 * girth),
            ((knee[0], knee[1] + 0.020, 0.0), 0.026 * girth),
            ((knee[0], knee[1], 0.0), 0.024 * girth),
        ], PANTS, "Thigh" + side, sides=10)
        loft(mesh, [
            ((knee[0], knee[1], 0.0), 0.024 * girth),
            ((ankle[0], ankle[1] + 0.030, 0.0), 0.021 * girth),
            ((ankle[0], ankle[1], 0.0), 0.017 * girth),
        ], PANTS, "Calf" + side, sides=10)
        box(mesh, (ankle[0], ankle[1] - 0.008, -0.014), (0.028, 0.026, 0.044), SHOES, "Foot" + side)
        box(mesh, (ankle[0], ankle[1] - 0.014, -0.042), (0.026, 0.016, 0.022), SHOES, "Toe" + side)
    return mesh


def write_glb(path, mesh):
    rest = global_rest()

    # Accessors
    bin_parts = []
    views = []
    accessors = []

    def add_view(data, target=None):
        offset = sum(len(p) for p in bin_parts)
        bin_parts.append(data)
        pad = (4 - len(data) % 4) % 4
        if pad:
            bin_parts.append(b"\0" * pad)
        view = {"buffer": 0, "byteOffset": offset, "byteLength": len(data)}
        if target:
            view["target"] = target
        views.append(view)
        return len(views) - 1

    def add_accessor(view, comp_type, count, type_name, minmax=None):
        acc = {"bufferView": view, "componentType": comp_type, "count": count, "type": type_name}
        if minmax:
            acc["min"], acc["max"] = minmax
        accessors.append(acc)
        return len(accessors) - 1

    pos = mesh.pos
    nrm = mesh.nrm
    uv = mesh.uv
    # glTF wants the joints as unsigned bytes and the weights as floats.
    joints = [max(0, int(v)) for v in mesh.joints]
    weights = mesh.weights
    idx = mesh.idx

    pos_min = [min(pos[i::3]) for i in range(3)]
    pos_max = [max(pos[i::3]) for i in range(3)]
    a_pos = add_accessor(add_view(struct.pack("<%df" % len(pos), *pos), 34962), 5126, len(pos) // 3, "VEC3",
                         (pos_min, pos_max))
    a_nrm = add_accessor(add_view(struct.pack("<%df" % len(nrm), *nrm), 34962), 5126, len(nrm) // 3, "VEC3")
    a_uv = add_accessor(add_view(struct.pack("<%df" % len(uv), *uv), 34962), 5126, len(uv) // 2, "VEC2")
    a_joints = add_accessor(add_view(struct.pack("<%dB" % len(joints), *joints), 34962), 5121, len(joints) // 4,
                            "VEC4")
    a_weights = add_accessor(add_view(struct.pack("<%df" % len(weights), *weights), 34962), 5126, len(weights) // 4,
                             "VEC4")
    a_idx = add_accessor(add_view(struct.pack("<%dI" % len(idx), *idx), 34963), 5125, len(idx), "SCALAR")

    # One primitive per material, so the six colours can be swapped per body.
    primitives = []
    by_material = {}
    for tri in range(len(idx) // 3):
        material = mesh.material[idx[tri * 3]]
        by_material.setdefault(material, []).extend(idx[tri * 3: tri * 3 + 3])
    for material, indices in sorted(by_material.items()):
        a_part = add_accessor(add_view(struct.pack("<%dI" % len(indices), *indices), 34963), 5125, len(indices),
                              "SCALAR")
        primitives.append({
            "attributes": {"POSITION": a_pos, "NORMAL": a_nrm, "TEXCOORD_0": a_uv, "JOINTS_0": a_joints,
                           "WEIGHTS_0": a_weights},
            "indices": a_part, "material": material, "mode": 4,
        })

    # Inverse bind matrices: inverse of the bone's rest transform (a translation only rig, so the inverse is the
    # negated translation).
    ibm = []
    for name, parent, trans in BONES:
        x, y, z = rest[name]
        ibm.extend([1.0, 0.0, 0.0, 0.0,
                    0.0, 1.0, 0.0, 0.0,
                    0.0, 0.0, 1.0, 0.0,
                    -x, -y, -z, 1.0])
    a_ibm = add_accessor(add_view(struct.pack("<%df" % len(ibm), *ibm)), 5126, len(ibm) // 16, "MAT4")

    nodes = []
    for name, parent, trans in BONES:
        node = {"name": name, "translation": [trans[0], trans[1], trans[2]]}
        children = [i for i, (n, p, t) in enumerate(BONES) if p == name]
        if children:
            node["children"] = children
        nodes.append(node)
    # The mesh rides on the root, as the original files have it.
    nodes[0].setdefault("children", []).append(len(nodes))
    nodes.append({"name": "PedMesh", "mesh": 0, "skin": 0})

    materials = [{"name": name,
                  "pbrMetallicRoughness": {
                      "baseColorFactor": list(MATERIAL_BASE.get(name, (0.8, 0.8, 0.8))) + [1.0],
                      "metallicFactor": 0.0, "roughnessFactor": 0.75}}
                 for name in MATERIALS]

    gltf = {
        "asset": {"version": "2.0", "generator": "reG2-3D peds"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": nodes,
        "meshes": [{"name": "Ped", "primitives": primitives}],
        "materials": materials,
        "skins": [{"joints": list(range(len(BONES))), "inverseBindMatrices": a_ibm, "skeleton": 0}],
        "accessors": accessors,
        "bufferViews": views,
        "buffers": [{"byteLength": sum(len(p) for p in bin_parts)}],
    }

    binary = b"".join(bin_parts)
    while len(binary) % 4:
        binary += b"\0"
    text = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(text) % 4:
        text += b" "
    glb = b"glTF" + struct.pack("<II", 2, 12 + 8 + len(text) + 8 + len(binary))
    glb += struct.pack("<II", len(text), 0x4E4F534A) + text
    glb += struct.pack("<II", len(binary), 0x004E4942) + binary
    with open(path, "wb") as handle:
        handle.write(glb)


def dump_spec(path):
    """The ped's numbers, for the Blender builder (tools/models/blender/build_ped.py): the rest pose and what the three
    builds change about it. No geometry — the builder makes the body from these."""
    rest = global_rest()
    spec = {
        "rest_pose": {name: [float(v) for v in xyz] for name, xyz in sorted(rest.items())},
        "bones": sorted(rest.keys()),
        "parents": {name: parent for name, parent, _trans in BONES},
        "builds": [
            {"number": 0, "build": 0, "girth": 0.95, "height_scale": 1.00},
            {"number": 158, "build": 1, "girth": 1.05, "height_scale": 0.97},
            {"number": 316, "build": 2, "girth": 1.00, "height_scale": 1.03},
        ],
        # The lift the Blender builder adds to the mesh and the rig, so the boot soles stand on y = 0 (turn 762;
        # build_ped.py and build_weapon.py PED_LIFT read the same number).
        "ground_lift": 0.0196,
    }
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(spec, handle, indent=1)
    print("%s: %d bones" % (path, len(spec["bones"])))


def main():
    if len(sys.argv) > 2 and sys.argv[1] == "--dump-spec":
        dump_spec(sys.argv[2])
        return
    # The ped models are built from the scanned character by tools/models/blender/build_ped_scan.py (the spec above
    # is what it reads).  This file's procedural body is kept but must not overwrite those glbs, so writing them
    # now needs an explicit --procedural.
    if len(sys.argv) > 1 and sys.argv[1] == "--procedural":
        folder = sys.argv[2] if len(sys.argv) > 2 else "."
        for number, build in ((0, 0), (158, 1), (316, 2)):
            mesh = build_ped(build)
            path = os.path.join(folder, "ped_%03d.glb" % number)
            write_glb(path, mesh)
            print("%s: %d vertices, %d triangles" % (path, len(mesh.pos) // 3, len(mesh.idx) // 3))
        return
    print("peds.py: ped_000/158/316.glb are built by tools/models/blender/build_ped_scan.py from "
          "assets/models/peds/src/human_src.blend; nothing written."
          " Use --dump-spec <json> for the spec, or --procedural <folder> for the old procedural body.")


if __name__ == "__main__":
    main()
