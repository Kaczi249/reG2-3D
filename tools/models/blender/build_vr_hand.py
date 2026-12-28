"""The hands of the VR version: tools/models/vr/hand_right.glb and hand_left.glb (they move to assets/ when the game loads them).

    blender -b --factory-startup --python tools/models/blender/build_vr_hand.py -- tools/models/vr

The mesh of the pedestrians' hands (handmesh.py, hand_base.npz, CC0) at its real size, one subdivision finer, on the 26
joints of XR_EXT_hand_tracking: palm, wrist, the thumb's four and five for every finger, named after XrHandJointEXT. The
units are metres and every joint has OpenXR's own axes in the bind pose — -Z along the bone to the fingertip, +Y out of
the back of the hand, +X to the right — so a joint's pose from the runtime, put in as it is, is the joint's matrix:

    skin matrix = joint pose (XrHandJointLocationEXT) * inverse bind matrix of the file

The nodes also make a tree (wrist -> metacarpal -> proximal -> ...) for poses made without a tracker. In the bind pose the
wrist is the origin, the fingers point down -Z and the palm faces down. The left hand is the right one mirrored.
"""
import json
import os
import struct
import sys

import bpy
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import handmesh as hm

OUT = sys.argv[sys.argv.index("--") + 1]
PARTS = {"Thumb": ("METACARPAL", "PROXIMAL", "DISTAL", "TIP"),
         "Index": ("METACARPAL", "PROXIMAL", "INTERMEDIATE", "DISTAL", "TIP")}
FINGERS = ("Thumb",) + hm.FINGERS


def to_xr(p):
    """The mesh's frame (fingers -z, palm +y, thumb +x) -> the hand's OpenXR frame (fingers -z, palm -y)."""
    return np.asarray(p, float) * (-1.0, -1.0, 1.0)


def axes(forward, up=(0.0, 1.0, 0.0)):
    z = -np.asarray(forward, float) / np.linalg.norm(forward)
    x = np.cross(up, z)
    x /= np.linalg.norm(x)
    return np.stack([x, np.cross(z, x), z], 1)


def joints():
    """[(name, parent, 4x4 bind matrix)] of the right hand in the order of XrHandJointEXT."""
    out = [("PALM", "WRIST", (0.0, 0.0005, -0.0560), (0.0, 0.0, -1.0), (0, 1, 0)),
           ("WRIST", None, (0.0, 0.0, 0.0), (0.0, 0.0, -1.0), (0, 1, 0))]
    for name in FINGERS:
        pts = [to_xr(p) for p in hm.JOINTS_M[name]]
        parts = PARTS.get(name, PARTS["Index"])
        if name != "Thumb":
            pts.insert(0, pts[0] * (0.42, 0.55, 0.0) + (0.0, 0.0, -0.022))     # the hand's own bone starts at the wrist
        # the thumb's nail looks sideways: its back is turned away from the palm
        up = (-0.62, 0.78, 0.0) if name == "Thumb" else (0.0, 1.0, 0.0)
        parent = "WRIST"
        for k, part in enumerate(parts):
            d = pts[k + 1] - pts[k] if k + 1 < len(pts) else pts[k] - pts[k - 1]
            out.append(("%s_%s" % (name.upper(), part), parent, pts[k], d, up))
            parent = out[-1][0]
    made = []
    for name, parent, at, d, up in out:
        m = np.eye(4)
        m[:3, :3] = axes(d, up)
        m[:3, 3] = at
        made.append((name, parent, m))
    return made


def fine_mesh():
    """One subdivision of the hand: positions, triangles, uv, nail share and the weights over the joints, per corner vertex."""
    v, f, uv, nail, w = hm.load(1)
    names = [j[0] for j in JOINTS]
    full = np.zeros((len(v), len(names)))
    for i, bone in enumerate(hm.BONES[1:], 1):
        finger, k = bone[:-1], int(bone[-1])
        part = PARTS["Thumb"][k - 1] if finger == "Thumb" else PARTS["Index"][k]
        full[:, names.index("%s_%s" % (finger.upper(), part))] += w[:, i]
    # the palm follows the bones inside it, the wrist's end the wrist
    p = to_xr(v)
    near = np.zeros((len(v), 4))
    for i, finger in enumerate(hm.FINGERS):
        a = JOINTS[names.index(finger.upper() + "_METACARPAL")][2][:3, 3]
        b = JOINTS[names.index(finger.upper() + "_PROXIMAL")][2][:3, 3]
        t = np.clip(((p - a) @ (b - a)) / np.dot(b - a, b - a), 0.0, 1.0)
        near[:, i] = np.exp(-(np.linalg.norm((p - a - t[:, None] * (b - a)) * (1.0, 0.4, 1.0), axis=1) / 0.009) ** 2) + 1e-9
    near /= near.sum(1, keepdims=True)
    palm = np.clip((-0.018 - p[:, 2]) / 0.030, 0.0, 1.0)[:, None]
    for i, finger in enumerate(hm.FINGERS):
        full[:, names.index(finger.upper() + "_METACARPAL")] += w[:, 0] * (near[:, i] * palm[:, 0])
    full[:, names.index("WRIST")] += w[:, 0] * (1.0 - palm[:, 0])

    bpy.ops.wm.read_factory_settings(use_empty=True)
    me = bpy.data.meshes.new("hand")
    me.from_pydata(p.tolist(), [], [list(map(int, q)) for q in f])
    lay = me.uv_layers.new(name="uv")
    lay.data.foreach_set("uv", uv.astype(float).ravel())
    share = me.attributes.new("nail", "FLOAT", "FACE")
    share.data.foreach_set("value", nail.astype(float))
    ob = bpy.data.objects.new("hand", me)
    bpy.context.scene.collection.objects.link(ob)
    for i, name in enumerate(names):
        g = ob.vertex_groups.new(name=name)
        for k in np.nonzero(full[:, i] > 1e-4)[0]:
            g.add([int(k)], float(full[k, i]), "REPLACE")
    mod = ob.modifiers.new("s", "SUBSURF")
    mod.levels = mod.render_levels = 1
    dg = bpy.context.evaluated_depsgraph_get()
    fine = ob.evaluated_get(dg).to_mesh()
    fine.calc_loop_triangles()
    n = len(fine.vertices)
    pos = np.empty(n * 3)
    fine.vertices.foreach_get("co", pos)
    nrm = np.empty(n * 3)
    fine.vertices.foreach_get("normal", nrm)
    weights = np.zeros((n, len(names)))
    for vert in fine.vertices:
        for g in vert.groups:
            weights[vert.index, g.group] = g.weight
    loops = np.empty(len(fine.loops), int)
    fine.loops.foreach_get("vertex_index", loops)
    luv = np.empty(len(fine.loops) * 2)
    fine.uv_layers[0].data.foreach_get("uv", luv)
    tris = np.empty(len(fine.loop_triangles) * 3, int)
    fine.loop_triangles.foreach_get("loops", tris)
    face = np.empty(len(fine.loop_triangles), int)
    fine.loop_triangles.foreach_get("polygon_index", face)
    nails = np.empty(len(fine.polygons))
    fine.attributes["nail"].data.foreach_get("value", nails)
    # one vertex to a (point, uv) pair
    key = np.concatenate([loops[:, None], np.round(luv.reshape(-1, 2) * 65535).astype(int)], 1)
    _u, first, back = np.unique(key, axis=0, return_index=True, return_inverse=True)
    back = back.ravel()
    at = loops[first]
    return (pos.reshape(-1, 3)[at], nrm.reshape(-1, 3)[at], luv.reshape(-1, 2)[first], weights[at],
            back[tris].reshape(-1, 3), nails[face] > 0.5)


JOINTS = joints()


def write(path, left):
    mirror = np.array([-1.0, 1.0, 1.0]) if left else np.ones(3)
    flip = np.diag([-1.0, 1.0, 1.0, 1.0]) if left else np.eye(4)
    names = [j[0] for j in JOINTS]
    bind = {name: flip @ m @ flip for name, _parent, m in JOINTS}
    pos, nrm, uv, w, tris, nail = MESH
    pos, nrm = pos * mirror, nrm * mirror
    tris = tris[:, ::-1] if left else tris
    top = np.argsort(-w, 1)[:, :4]
    ww = np.take_along_axis(w, top, 1)
    top = np.where(ww > 1e-4, top, 0)
    ww = np.where(ww > 1e-4, ww, 0.0)
    ww /= ww.sum(1, keepdims=True)

    blob, views, access = bytearray(), [], []

    def add(data, kind, comp, target=None, bounds=False):
        while len(blob) % 4:
            blob.append(0)
        view = {"buffer": 0, "byteOffset": len(blob), "byteLength": data.nbytes}
        if target:
            view["target"] = target
        views.append(view)
        blob.extend(data.tobytes())
        acc = {"bufferView": len(views) - 1, "componentType": comp, "type": kind,
               "count": data.size if kind == "SCALAR" else len(data)}
        if bounds:
            acc["min"], acc["max"] = data.min(0).tolist(), data.max(0).tolist()
        access.append(acc)
        return len(access) - 1

    attr = {"POSITION": add(pos.astype("<f4"), "VEC3", 5126, 34962, True), "NORMAL": add(nrm.astype("<f4"), "VEC3", 5126, 34962),
            "TEXCOORD_0": add(np.stack([uv[:, 0], 1.0 - uv[:, 1]], 1).astype("<f4"), "VEC2", 5126, 34962),
            "JOINTS_0": add(top.astype("<u1"), "VEC4", 5121, 34962), "WEIGHTS_0": add(ww.astype("<f4"), "VEC4", 5126, 34962)}
    prims = [{"attributes": attr, "material": k, "indices": add(tris[nail == bool(k)].astype("<u4").ravel(), "SCALAR", 5125, 34963)}
             for k in (0, 1)]
    inverse = np.stack([np.linalg.inv(bind[n]).T for n in names]).astype("<f4").reshape(-1, 16)
    ibm = add(inverse, "MAT4", 5126)
    nodes = []
    for name, parent, _m in JOINTS:
        local = bind[name] if parent is None else np.linalg.inv(bind[parent]) @ bind[name]
        r = local[:3, :3]
        q = np.array([r[2, 1] - r[1, 2], r[0, 2] - r[2, 0], r[1, 0] - r[0, 1], 1.0 + np.trace(r)])
        q /= np.linalg.norm(q)
        node = {"name": name, "translation": local[:3, 3].tolist(), "rotation": q.tolist()}
        kids = [i for i, j in enumerate(JOINTS) if j[1] == name]
        if kids:
            node["children"] = kids
        nodes.append(node)
    side = "left" if left else "right"
    nodes.append({"name": "hand_" + side, "mesh": 0, "skin": 0})
    doc = {"asset": {"version": "2.0", "generator": "reG2-3D build_vr_hand.py",
                     "copyright": "hand mesh: Blender Studio Human Base Meshes, CC0"},
           "scene": 0, "scenes": [{"nodes": [names.index("WRIST"), len(nodes) - 1]}], "nodes": nodes,
           "meshes": [{"name": "hand_" + side, "primitives": prims}],
           "skins": [{"name": "XrHandJointEXT", "joints": list(range(26)), "skeleton": names.index("WRIST"),
                      "inverseBindMatrices": ibm}],
           "materials": [{"name": "vr_skin", "pbrMetallicRoughness": {"baseColorFactor": [0.62, 0.40, 0.29, 1.0],
                                                                       "metallicFactor": 0.0, "roughnessFactor": 0.55}},
                         {"name": "vr_nail", "pbrMetallicRoughness": {"baseColorFactor": [0.74, 0.50, 0.41, 1.0],
                                                                       "metallicFactor": 0.0, "roughnessFactor": 0.32}}],
           "accessors": access, "bufferViews": views, "buffers": [{"byteLength": len(blob)}]}
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    while len(blob) % 4:
        blob.append(0)
    with open(path, "wb") as handle:
        handle.write(struct.pack("<III", 0x46546C67, 2, 28 + len(text) + len(blob)))
        handle.write(struct.pack("<II", len(text), 0x4E4F534A) + text)
        handle.write(struct.pack("<II", len(blob), 0x004E4942) + bytes(blob))
    print("%s: %d vertices, %d triangles, %d joints" % (path, len(pos), len(tris), len(names)))


assert len(JOINTS) == 26
MESH = fine_mesh()
os.makedirs(OUT, exist_ok=True)
write(os.path.join(OUT, "hand_right.glb"), False)
write(os.path.join(OUT, "hand_left.glb"), True)
