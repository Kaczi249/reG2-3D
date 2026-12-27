#!/usr/bin/env python3
"""build_ped_scan.py - the pedestrians from the scanned character (tools/models/blender/save_ped_src.py).

    blender -b --factory-startup --python tools/models/blender/build_ped_scan.py -- <ped_spec.json> <out.glb> [build 0|1|2]

Same CLI, spec, rig, materials and export call as tools/models/blender/build_ped.py, so the game cannot tell the two
apart: the 47-bone armature from the spec's rest pose (all bones pointing up, roll 0, ground_lift added exactly as
build_ped.py does), the build's girth / height_scale, the ped_* material names the renderer reads
(port/3D/models3d_draw.cpp: PedSlot / PedPartOf / PedWears) and this file's export call.

The mesh is the scan in tools/models/blender/src/human_src.blend: Human.Body, Human.Eyes, the default outfit
(Clothes.TShirt.A, Clothes.Pants.Jeans, Clothes.Sneaker.A) and Hair.03.  It is warped so the scan's own joints
land on the rig's joints, skinned to the same chains build_ped.py uses (torso by height, arms along
Shoulder/UpperArm/ForeArm/Hand, legs along Hip/Thigh/Calf/Foot/Toe, neck and head by height; the hand carries its
fingers - no finger bone weights), decimated to the game budget and given the ped_* materials.
"""
import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
SRC_BLEND = os.path.join(REPO, "tools", "models", "blender", "src", "human_src.blend")
MODEL_HEIGHT = 0.422                 # tools/models/peds.py HEIGHT (model units)
SCAN_HEIGHT = 1.796                  # the scan's stature, metres: soles on z = 0, top of the head
SCALE = MODEL_HEIGHT / SCAN_HEIGHT

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
if len(argv) < 2:
    raise SystemExit("usage: build_ped_scan.py -- <ped_spec.json> <out.glb> [build 0|1|2]")
spec_path, glb_out = argv[0], argv[1]
build = int(argv[2]) if len(argv) > 2 else 0

spec = json.load(open(spec_path))
rest = spec["rest_pose"]
parents = spec.get("parents", {})
bones = spec["bones"]
ground_lift = spec.get("ground_lift", 0.0)
info = next((b for b in spec["builds"] if b["build"] == build), None)
if info is None:
    raise SystemExit("no build %d in %s (expected one of %s)"
                     % (build, spec_path, ", ".join(str(b["build"]) for b in spec["builds"])))
girth = info["girth"]
height_scale = info["height_scale"]


# ------------------------------------------------------------------------------------------------
# The rig in the scan's own frame.  build_ped.py builds the character facing +Y in Blender (the glTF exporter's
# export_yup turns that into the game's -Z front); the scan faces -Y, so the model is turned 180 degrees about Z
# and a rig joint (game x, y up, z front-negative) lands at scan (-x, z, y * height_scale + ground_lift) / SCALE,
# with the mesh's soles on z = 0 (the ground_lift is the rig's offset above the mesh, as in build_ped.py).  The
# rig's .L bones therefore sit on the scan's -X side, as build_ped.py's .L sit on the character's right.
# ------------------------------------------------------------------------------------------------
def rig_point(name):
    x, y, z = rest[name]
    return Vector((-x / SCALE, z / SCALE, (y + ground_lift) / SCALE))


def to_blender(gx, gy, gz):
    return Vector((gx, -gz, gy))


def rig_head(name):
    x, y, z = rest[name]
    return to_blender(x, y * height_scale, z) + Vector((0.0, 0.0, ground_lift))


# ------------------------------------------------------------------------------------------------
# The scan's own joint positions, metres: soles on z = 0, front = -Y, +X = the character's left
# (+X side shown; the other side is mirrored).  Measured on Human.Body: the arm axis from the shoulder joint
# (0.175, 1.420) through the elbow and the wrist to the finger tips, the leg axis from the hip joint through the
# knee to the ankle and the ball of the foot.
# ------------------------------------------------------------------------------------------------
SCAN_ARM = [Vector((0.035, 0.005, 1.435)),    # clavicle root  <- the rig's Shoulder
            Vector((0.175, 0.005, 1.420)),    # shoulder joint <- UpperArm
            Vector((0.2195, -0.018, 1.120)),  # elbow          <- ForeArm
            Vector((0.2277, -0.046, 0.890)),  # wrist          <- Hand
            Vector((0.2260, -0.090, 0.711))]  # finger tips
SCAN_LEG = [Vector((0.095, 0.000, 0.885)),    # hip joint  <- Thigh
            Vector((0.097, -0.008, 0.500)),   # knee       <- Calf
            Vector((0.0996, 0.010, 0.085)),   # ankle      <- Foot (the rig's Foot joint sits higher, see below)
            Vector((0.100, -0.120, 0.022))]   # ball       <- Toe
HAND_LENGTH = 0.1213                          # the rig's hand mesh length (the old ped: 0.0285 units below the wrist)


def mirror(p):
    return Vector((-p.x, p.y, p.z))


def seg_transform(a, b, a2, b2):
    """Maps the segment a->b onto a2->b2: rotate and stretch along the bone's axis, keep the thickness."""
    u = b - a
    L = u.length
    u = u / L
    u2 = b2 - a2
    L2 = u2.length
    u2 = u2 / L2
    R = u.rotation_difference(u2).to_matrix()
    s = L2 / L

    def f(v):
        d = v - a
        axial = u * d.dot(u)
        return a2 + R @ (d - axial + axial * s)
    return f


def make_fit():
    """One deformation per limb bone that carries the scan's joint to the rig's joint.  The torso, neck and head
    stay put: the rig's spine joints are within ~4 cm of the scan's own (Pelvis 0.906 vs 0.89, Chest 1.086 vs
    1.10, Neck 1.490 vs 1.44, Head 1.567), so the trunk needs no warp and the head keeps the model's height.
    The scan is symmetric, so the transforms are built once in the +X frame (the rig's .R side, which sits on the
    scan's +X) and both sides use them on |x|."""
    fit = {}
    side = ".R"
    B0, B1 = rig_point("Shoulder" + side), rig_point("UpperArm" + side)
    B2, B3 = rig_point("ForeArm" + side), rig_point("Hand" + side)
    B4 = Vector((B3.x, B3.y, B3.z - HAND_LENGTH))
    arm = {"Shoulder": seg_transform(SCAN_ARM[0], SCAN_ARM[1], B0, B1),
           "UpperArm": seg_transform(SCAN_ARM[1], SCAN_ARM[2], B1, B2),
           "ForeArm": seg_transform(SCAN_ARM[2], SCAN_ARM[3], B2, B3),
           "Hand": seg_transform(SCAN_ARM[3], SCAN_ARM[4], B3, B4)}
    # the leg keeps the scan's lateral position here (the small spread out to the rig's Thigh x is added
    # separately, faded into the crotch so the midline stays put); z and y follow the rig's joints.
    M1, M2, M3 = rig_point("Thigh" + side), rig_point("Calf" + side), rig_point("Foot" + side)
    M1x = Vector((SCAN_LEG[0].x, M1.y, M1.z))
    M2x = Vector((SCAN_LEG[1].x, M2.y, M2.z))
    M3x = Vector((SCAN_LEG[2].x, M3.y, M3.z))
    thigh = seg_transform(SCAN_LEG[0], SCAN_LEG[1], M1x, M2x)
    # the shin is squeezed: the rig's knee and ankle are 1.7 cm and 5.6 cm higher than the scan's
    calf = seg_transform(SCAN_LEG[1], SCAN_LEG[2], M2x, M3x)
    # the shoe keeps its height and stays on the floor (the rig's Foot joint is 5.6 cm above the scan's ankle;
    # the shoe and the lower calf weight to the Foot bone, so it follows the rig's ankle)
    d = Vector((M3x.x - SCAN_LEG[2].x, M3.y - SCAN_LEG[2].y, 0.0))
    foot = (lambda v, d=d: v + d)
    for suffix in (".R", ".L"):
        fit["Shoulder" + suffix] = arm["Shoulder"]
        fit["UpperArm" + suffix] = arm["UpperArm"]
        fit["ForeArm" + suffix] = arm["ForeArm"]
        fit["Hand" + suffix] = arm["Hand"]
        fit["Thigh" + suffix] = thigh
        fit["Hip" + suffix] = thigh
        fit["Calf" + suffix] = calf
        fit["Foot" + suffix] = foot
        fit["Toe" + suffix] = foot
    return fit


FIT = make_fit()
RIG_THIGH_X = rig_point("Thigh.R").x


# ------------------------------------------------------------------------------------------------
# The skin weights: height along the trunk and the neck, arc length along the arms' polyline, height along the
# legs, with the same chain-blend shape as build_ped.py's chain_weights (each joint mixes the two bones over a
# band) and up to four influences a vertex.
# ------------------------------------------------------------------------------------------------
def smoothstep(v, lo, hi):
    if hi <= lo:
        return 0.0 if v < lo else 1.0
    t = (v - lo) / (hi - lo)
    t = 0.0 if t < 0.0 else (1.0 if t > 1.0 else t)
    return t * t * (3.0 - 2.0 * t)


def chain_weights(names, joints, bands, value):
    sign = 1.0 if joints[-1] > joints[0] else -1.0
    steps = []
    for i in range(1, len(joints)):
        t = ((value - joints[i]) * sign + bands[i - 1]) / (2.0 * bands[i - 1])
        t = 0.0 if t < 0.0 else (1.0 if t > 1.0 else t)
        steps.append(t * t * (3.0 - 2.0 * t))
    out = {}
    for i, name in enumerate(names):
        lower = steps[i - 1] if i > 0 else 1.0
        upper = 1.0 - steps[i] if i < len(steps) else 1.0
        w = lower * upper
        if w > 1e-4:
            out[name] = w
    return out


def interp(table, v):
    if v <= table[0][0]:
        return table[0][1]
    for i in range(1, len(table)):
        if v <= table[i][0]:
            v0, w0 = table[i - 1]
            v1, w1 = table[i]
            return w0 + (w1 - w0) * (v - v0) / (v1 - v0)
    return table[-1][1]


# The trunk: the rig's own spine joints are the bends the mesh has to follow (metres in the scan's frame).
TORSO_NAMES = ["Pelvis", "Spine", "Spine2", "Spine3", "Chest", "Neck", "Neck2", "Head"]
TORSO_JOINTS = [0.906, 0.985, 1.020, 1.055, 1.090, 1.445, 1.480, 1.520]
TORSO_BANDS = [0.025, 0.022, 0.022, 0.025, 0.055, 0.020, 0.020]

# The legs: hip joint, knee, then the rig's ankle height (the shoe stays with the Foot bone).
LEG_NAMES = ["Hip", "Thigh", "Calf", "Foot"]
LEG_JOINTS = [0.930, 0.885, 0.500, 0.141]
LEG_BANDS = [0.028, 0.050, 0.045]
LEG_AXIS = [(0.085, 0.0996), (0.500, 0.0970), (0.885, 0.0950), (1.100, 0.0950)]

# The arms: arc length along SCAN_ARM.
_arm_cum = [0.0]
for _i in range(1, len(SCAN_ARM)):
    _arm_cum.append(_arm_cum[-1] + (SCAN_ARM[_i] - SCAN_ARM[_i - 1]).length)
ARM_NAMES = ["Shoulder", "UpperArm", "ForeArm", "Hand"]
ARM_JOINTS = [_arm_cum[0], _arm_cum[1], _arm_cum[2], _arm_cum[3]]
ARM_BANDS = [0.045, 0.035, 0.030]

# The torso/arm boundary in the plane of |x| and height: the scan's flank (the arm starts at the armpit, and
# merges into the torso above it), metres.
ARM_BOUNDARY = [(0.20, 0.170), (1.10, 0.170), (1.18, 0.163), (1.26, 0.168), (1.34, 0.175), (1.42, 0.180),
                (1.48, 0.176), (1.50, 0.300), (2.00, 0.300)]


def arm_mask(ax, z):
    b = interp(ARM_BOUNDARY, z)
    w = 0.019 if z < 1.22 else 0.030
    return smoothstep(ax, b - w, b + w)


def leg_mask(ax, z):
    lo = 0.80 + 0.6 * max(0.0, min(0.10, ax - 0.02))
    return 1.0 - smoothstep(z, lo, lo + 0.16)


def arm_t(q):
    best = None
    for i in range(len(SCAN_ARM) - 1):
        a = SCAN_ARM[i]
        ab = SCAN_ARM[i + 1] - a
        s = (q - a).dot(ab) / ab.length_squared
        s = 0.0 if s < 0.0 else (1.0 if s > 1.0 else s)
        d = (q - (a + ab * s)).length_squared
        if best is None or d < best[0]:
            best = (d, _arm_cum[i] + (_arm_cum[i + 1] - _arm_cum[i]) * s)
    return best[1]


def solve(p):
    """Weights and the fitted position of one scan vertex (scan metres, signed x)."""
    side = ".L" if p.x < 0.0 else ".R"
    q = Vector((abs(p.x), p.y, p.z))
    am = arm_mask(q.x, q.z)
    lm = leg_mask(q.x, q.z) * (1.0 - am)
    tm = max(0.0, 1.0 - am - lm)
    out = {}
    if am > 1e-4:
        for b, wt in chain_weights(ARM_NAMES, ARM_JOINTS, ARM_BANDS, arm_t(q)).items():
            out[b + side] = out.get(b + side, 0.0) + wt * am
    if lm > 1e-4:
        for b, wt in chain_weights(LEG_NAMES, LEG_JOINTS, LEG_BANDS, q.z).items():
            if b == "Foot":
                toe = 1.0 - smoothstep(q.y, -0.155, -0.080)
                out["Foot" + side] = out.get("Foot" + side, 0.0) + wt * lm * (1.0 - toe)
                if toe > 1e-4:
                    out["Toe" + side] = out.get("Toe" + side, 0.0) + wt * lm * toe
            else:
                out[b + side] = out.get(b + side, 0.0) + wt * lm
    if tm > 1e-4:
        for b, wt in chain_weights(TORSO_NAMES, TORSO_JOINTS, TORSO_BANDS, q.z).items():
            out[b] = out.get(b, 0.0) + wt * tm
    items = sorted(out.items(), key=lambda kv: -kv[1])[:4]
    s = sum(v for _k, v in items)
    items = [(k, v / s) for k, v in items if v / s > 1e-4]
    s = sum(v for _k, v in items)
    w = {k: v / s for k, v in items}

    # the fit: the weighted mix of the bones' transforms (bones without one hold still)
    ox = oy = oz = 0.0
    moved = 0.0
    for name, wt in w.items():
        f = FIT.get(name)
        if f is None:
            continue
        r = f(q)
        ox += r.x * wt
        oy += r.y * wt
        oz += r.z * wt
        moved += wt
    k = 1.0 - moved
    qx, qy, qz = ox + q.x * k, oy + q.y * k, oz + q.z * k
    # the leg spread out to the rig's Thigh x, faded into the crotch
    if lm > 1e-4:
        qx += (RIG_THIGH_X - interp(LEG_AXIS, q.z)) * lm * smoothstep(q.x, 0.012, 0.085)
    return w, Vector((qx if p.x >= 0.0 else -qx, qy, qz))


# ------------------------------------------------------------------------------------------------
# The ped_* materials the renderer reads (port/3D/models3d_draw.cpp: PedSlot, PedPartOf, PedWears).
# ------------------------------------------------------------------------------------------------
MAT_MAP = {"Human.Skin": "ped_skin", "Human.EyeWhite": "ped_eye", "Human.Iris": "ped_iris",
           "Human.Pupil": "ped_pupil", "Clothes.TShirt.A": "ped_shirt", "Clothes.Pants.Jeans": "ped_pants",
           "Clothes.Sneaker.A": "ped_shoes", "Clothes.Sneaker.A.Sole": "ped_sole", "Hair.03": "ped_hair"}
MAT_SPEC = {"ped_skin": ((0.720, 0.520, 0.420), 0.55),
            "ped_shirt": ((0.800, 0.800, 0.800), 0.80),
            "ped_pants": ((0.800, 0.800, 0.800), 0.80),
            "ped_hair": ((0.160, 0.110, 0.080), 0.62),
            "ped_shoes": ((0.800, 0.800, 0.800), 0.80),
            "ped_sole": ((0.100, 0.100, 0.110), 0.80),
            "ped_eye": ((0.840, 0.840, 0.800), 0.10),
            "ped_iris": ((0.220, 0.150, 0.100), 0.10),
            "ped_pupil": ((0.015, 0.015, 0.020), 0.08)}


def ped_material(name):
    col, rough = MAT_SPEC[name]
    m = bpy.data.materials.get(name)
    if m is None:
        m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = m.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (col[0], col[1], col[2], 1.0)
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = 0.0
    m.diffuse_color = (col[0], col[1], col[2], 1.0)
    return m


def ped_name(src):
    if src in MAT_MAP:
        return MAT_MAP[src]
    if src.endswith(".Sole"):
        return "ped_sole"
    raise SystemExit("build_ped_scan: no ped_* material for %r" % src)


# ------------------------------------------------------------------------------------------------
# Build
# ------------------------------------------------------------------------------------------------
PARTS = ["Human.Body", "Human.Eyes", "Clothes.TShirt.A", "Clothes.Pants.Jeans", "Clothes.Sneaker.A", "Hair.03"]
# Decimation ratios (collapse): the scan's 172 k triangles down to the old ped's budget (~61 k).
DECIMATE = {"Human.Body": 0.24, "Human.Eyes": 1.0, "Clothes.TShirt.A": 0.60, "Clothes.Pants.Jeans": 0.60,
            "Clothes.Sneaker.A": 0.65, "Hair.03": 0.70}

bpy.ops.wm.open_mainfile(filepath=SRC_BLEND)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
for o in list(bpy.data.objects):
    if o.name not in scene.collection.objects:
        scene.collection.objects.link(o)
missing = [n for n in PARTS if n not in bpy.data.objects]
if missing:
    raise SystemExit("build_ped_scan: %s has no %s" % (SRC_BLEND, ", ".join(missing)))
parts = [bpy.data.objects[n] for n in PARTS]

for o in parts:
    me = o.data
    if me.users > 1:
        o.data = me = me.copy()
    for i, m in enumerate(me.materials):
        if m is not None:
            me.materials[i] = ped_material(ped_name(m.name))

# ---------------- decimate to the game budget ----------------
bpy.ops.object.select_all(action='DESELECT')
for o in parts:
    ratio = DECIMATE[o.name]
    if ratio < 0.999:
        mod = o.modifiers.new("Decimate", 'DECIMATE')
        mod.decimate_type = 'COLLAPSE'
        mod.ratio = ratio
        bpy.context.view_layer.objects.active = o
        o.select_set(True)
        bpy.ops.object.modifier_apply(modifier=mod.name)
        o.select_set(False)

# ---------------- skin weights and the rig fit ----------------
for o in parts:
    me = o.data
    n = len(me.vertices)
    co = np.empty(n * 3, dtype=np.float32)
    me.vertices.foreach_get("co", co)
    co = co.reshape(n, 3).astype(np.float64)
    groups = {name: o.vertex_groups.new(name=name) for name in bones}
    out = np.empty_like(co)
    for i in range(n):
        w, q = solve(Vector(co[i]))
        out[i] = (q.x, q.y, q.z)
        for name, val in w.items():
            groups[name].add([i], val, 'REPLACE')
    me.vertices.foreach_set("co", out.astype(np.float32).ravel())
    me.update()
    print("  %-22s %6d verts" % (o.name, n))

# ---------------- one mesh: the body stays the active object ----------------
bpy.ops.object.select_all(action='DESELECT')
body = bpy.data.objects["Human.Body"]
for o in parts:
    o.select_set(True)
bpy.context.view_layer.objects.active = body
bpy.ops.object.join()
body.name = "Ped"
body.data.name = "Ped"
me = body.data

# ---------------- model units, soles on z = 0, 180 degrees about Z so the character faces +Y ----------------
n = len(me.vertices)
co = np.empty(n * 3, dtype=np.float32)
me.vertices.foreach_get("co", co)
co = co.reshape(n, 3).astype(np.float64)
co[:, 2] -= co[:, 2].min()
co[:, 0] *= -SCALE * girth
co[:, 1] *= -SCALE * girth
co[:, 2] *= SCALE * height_scale
me.vertices.foreach_set("co", co.astype(np.float32).ravel())
me.update()
top = float(co[:, 2].max())

# ---------------- shading ----------------
me.polygons.foreach_set("use_smooth", np.ones(len(me.polygons), dtype=np.int32))
try:
    me.set_sharp_from_angle(angle=math.radians(38.0))
except Exception as exc:  # older Blender
    print("  (no set_sharp_from_angle: %s)" % exc)
me.update()

# the source materials are gone; drop whatever is left unused
for m in list(bpy.data.materials):
    if m.users == 0:
        bpy.data.materials.remove(m)

# ---------------- the rig: one bone per joint, all pointing up, parented as the spec says (build_ped.py) ----------------
arm_data = bpy.data.armatures.new("PedRig")
arm = bpy.data.objects.new("PedRig", arm_data)
scene.collection.objects.link(arm)
bpy.context.view_layer.objects.active = arm
bpy.ops.object.mode_set(mode='EDIT')
for name in bones:
    eb = arm_data.edit_bones.new(name)
    eb.head = rig_head(name)
    eb.tail = eb.head + Vector((0.0, 0.0, 0.05))
    eb.roll = 0.0
for name in bones:
    parent = parents.get(name)
    if parent:
        arm_data.edit_bones[name].parent = arm_data.edit_bones[parent]
        arm_data.edit_bones[name].use_connect = False
bpy.ops.object.mode_set(mode='OBJECT')

body.parent = arm
modifier = body.modifiers.new("Armature", 'ARMATURE')
modifier.object = arm

# ---------------- export, the call build_ped.py makes ----------------
bpy.ops.object.select_all(action='SELECT')
bpy.ops.export_scene.gltf(filepath=glb_out, export_format='GLB', use_selection=True, export_yup=True,
                          export_apply=True, export_animations=False)

tris = sum(len(p.vertices) - 2 for p in me.polygons)
print("built %s -> %s (build %d, girth %.2f, height_scale %.2f: %d verts, %d tris, %.3f units tall, mats %s)"
      % (spec_path, glb_out, build, girth, height_scale, len(me.vertices), tris, top,
         ", ".join(m.name for m in me.materials)))
