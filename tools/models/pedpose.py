"""Poses a pedestrian model with the renderer's own walk and jump cycles, outside the game.

`tools/models/modelsheet.py` draws a .glb in its rest pose: enough for a car, not for a body whose whole point is the
animation. This poses the skinned ped through the same joint maths `port/renderer/models3d_draw.cpp` runs
(JointAnim/JumpAnim + BuildBones) and rasterizes the result with modelsheet's renderer, so a cycle can be judged in a
strip of frames without building the game or opening a window.

    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/walk.png walk
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/jump.png jump
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/vault.png vault
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/gun2.png gun2
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/punch.png punch
    python3 tools/models/pedpose.py assets/models/ped_000.glb /tmp/throw.png throw

The model is filtered the way the renderer draws it (models3d_draw.cpp): one hair style, one beard, one face shape and
the garment layers the outfit names. The defaults are the plain body a look without an outfit gets (hair 0, beard 0,
face 0, long sleeves, low shoes, no vest/gloves/duty belt/cargo pockets); pass --hair/--beard/--face/--outfit to pick
another look or --all to draw every variant at once.
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)

import argparse
import math
import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import modelsheet as ms

# The look's garment bits (Source/3D/models3d_draw.hpp, PedOutfitBits): the model carries every layer from
# build_ped.py and the renderer draws the ones the outfit names.
SHORT_SLEEVES = 1 << 0
BARE_ARMS = 1 << 1
VEST = 1 << 2
GLOVES = 1 << 3
DUTY_BELT = 1 << 4
BOOTS = 1 << 5
CARGO_PANTS = 1 << 6


def ped_visible(name, hair=0, beard=0, face=0, outfit=0):
    """PedWears / the variant filter in models3d_draw.cpp: whether this material is drawn for the instance."""
    if name.startswith("ped_hair_"):
        return int(name[9]) == hair if len(name) > 9 and name[9].isdigit() else True
    if name.startswith("ped_beard_"):
        return int(name[10]) == beard if len(name) > 10 and name[10].isdigit() else True
    if len(name) >= 3 and name[-3] == "_" and name[-2] == "f" and name[-1] in "012":
        if int(name[-1]) != face:
            return False
    if "ped_sleeve_long" in name:
        return (outfit & (SHORT_SLEEVES | BARE_ARMS)) == 0
    if "ped_sleeve_short" in name:
        return (outfit & SHORT_SLEEVES) != 0
    if "ped_vest" in name:
        return (outfit & VEST) != 0
    if "ped_gloves" in name:
        return (outfit & GLOVES) != 0
    if "ped_pouch" in name or "ped_holster" in name:
        return (outfit & DUTY_BELT) != 0
    if "ped_pants_pocket" in name:
        return (outfit & CARGO_PANTS) != 0
    if "ped_shoes_boot" in name:
        return (outfit & BOOTS) != 0
    if "ped_shoes_low" in name:
        return (outfit & BOOTS) == 0
    return True


def read_ped(path, hair=0, beard=0, face=0, outfit=0, draw_all=False):
    gltf, binary = ms.read_glb(path)
    nodes = gltf["nodes"]
    joints = list(gltf["skins"][0]["joints"])
    names = {i: nodes[i].get("name", "?") for i in joints}
    skin = gltf["skins"][0]
    ibm = ms.read_accessor(gltf, binary, skin["inverseBindMatrices"]).reshape(-1, 4, 4)
    prims = []
    for mesh in gltf["meshes"]:
        for prim in mesh["primitives"]:
            material = gltf["materials"][prim["material"]]
            mat = material.get("name", "?")
            if not draw_all and not ped_visible(mat, hair, beard, face, outfit):
                continue
            attrs = prim["attributes"]
            pos = ms.read_accessor(gltf, binary, attrs["POSITION"])
            nrm = ms.read_accessor(gltf, binary, attrs["NORMAL"])
            jt = ms.read_accessor(gltf, binary, attrs["JOINTS_0"]).astype(int)
            wt = ms.read_accessor(gltf, binary, attrs["WEIGHTS_0"])
            idx = ms.read_accessor(gltf, binary, prim["indices"]).astype(np.int64).ravel()
            colour = ms.material_colour(mat)
            if colour is None:
                factor = material.get("pbrMetallicRoughness", {}).get("baseColorFactor", [0.75, 0.75, 0.75, 1.0])
                colour = tuple(factor[:3])
            prims.append((pos, nrm, jt, wt, idx, mat, colour))
    parents = {}
    for i, n in enumerate(nodes):
        for c in n.get("children", []):
            parents[c] = i
    transl = {i: np.array(nodes[i].get("translation", [0, 0, 0]), dtype=np.float64) for i in range(len(nodes))}
    return {"gltf": gltf, "joints": joints, "names": names, "ibm": ibm, "prims": prims, "parents": parents,
            "transl": transl, "skinjoints": skin["joints"]}


def rot_x(a):
    c, s = math.cos(a), math.sin(a)
    m = np.eye(4)
    m[1, 1], m[1, 2], m[2, 1], m[2, 2] = c, -s, s, c
    return m


def rot_y(a):
    c, s = math.cos(a), math.sin(a)
    m = np.eye(4)
    m[0, 0], m[0, 2], m[2, 0], m[2, 2] = c, s, -s, c
    return m


def rot_z(a):
    c, s = math.cos(a), math.sin(a)
    m = np.eye(4)
    m[0, 0], m[0, 1], m[1, 0], m[1, 1] = c, -s, s, c
    return m


def twist_roll_lean(yaw, roll, lean):
    return rot_y(yaw) @ rot_z(roll) @ rot_x(lean)


def smoothstep01(e0, e1, v):
    t = 0.0 if v < e0 else (1.0 if v > e1 else (v - e0) / (e1 - e0))
    return t * t * (3.0 - 2.0 * t)


def joint_anim(name, phase, amp=1.0, weapon=0.0, attack=0.0, punch=-1.0, recoil=0.0):
    """models3d_draw.cpp JointAnim(). Phase 0 is the leg passing under the body going forward, pi/2 the heel strike,
    3*pi/2 the toe-off; the other leg is half a cycle behind. Weapon classes mirror the renderer: 1 one-handed gun,
    2 two-handed long gun, 3 thrown weapon; `punch` is the game's Punching_4 progress 0..1 (-1 when not punching),
    `recoil` the shot's kick 0..1 and `attack` the game's aim/fire flag."""
    left = ".L" in name
    leg = phase if left else phase + math.pi
    stride = math.sin(leg)
    run = 1.0 if amp > 0.95 else ((amp - 0.45) / 0.5 if amp > 0.45 else 0.0)
    run = max(0.0, min(1.0, run))
    swing = (0.56 + 0.16 * run) * amp * stride
    # The knee only ever folds backwards (negative about X in this rig, the leg hangs along -Y), most of all just
    # after the foot leaves the ground and a little again when the weight lands on it.
    knee = 0.07 + (0.92 + 0.30 * run) * amp * max(0.0, math.sin(leg + 1.42)) + \
        0.17 * amp * max(0.0, math.sin(leg + 0.62))
    arm_stride = -stride
    armed = 1.0 if weapon > 0.0 else 0.0
    arm_swing = 0.40 * amp * arm_stride * (1.0 - 0.80 * armed)
    elbow = 0.42 * amp * (0.30 + 0.70 * max(0.0, math.sin(leg + math.pi + 1.15)))
    two_handed = 1.0 if 1.5 < weapon < 2.5 else 0.0
    throwable = 1.0 if weapon > 2.5 else 0.0
    rc = max(0.0, min(1.0, recoil))
    p_ext = p_wind = 0.0
    if punch >= 0.0:
        t = min(1.0, punch)
        s = math.sin(math.pi * t)
        p_ext = s * s
        p_wind = 1.0 - smoothstep01(0.22, 0.55, t)
    if "Thigh" in name:
        return twist_roll_lean(0.0, -0.035 * amp if left else 0.035 * amp, swing)
    if "Calf" in name:
        return rot_x(-knee)
    if "Foot" in name:
        heel = 0.20 * amp * max(0.0, math.sin(leg - 0.35))
        return rot_x(-(swing - knee) * 0.85 + heel)
    if "Toe" in name:
        return rot_x(0.34 * amp * max(0.0, math.sin(leg - 2.95)))
    if "UpperArm" in name:
        away = 0.085 * (0.55 + 0.45 * amp) + 0.07 * run
        bob = 0.05 * amp * math.sin(leg + math.pi)
        if weapon > 0.0 and throwable < 0.5:
            if left:
                if two_handed > 0.5:
                    return twist_roll_lean(0.0, -0.42, 0.52 + 0.42 * attack + bob)
                return twist_roll_lean(0.0, away * (1.0 - 0.6 * attack),
                                       arm_swing * (1.0 - 0.7 * attack) +
                                       (0.18 + 0.28 * attack) * (0.5 + 0.5 * attack))
            if two_handed > 0.5:
                return twist_roll_lean(0.0, 0.16, 0.38 + 0.72 * attack + bob + 0.10 * rc)
            return twist_roll_lean(0.0, 0.10 + 0.04 * attack, 0.30 + 0.90 * attack + bob + 0.14 * rc)
        if throwable > 0.5:
            if left:
                if punch >= 0.0:
                    return twist_roll_lean(0.0, -0.20, 0.40 + 0.55 * p_ext)
                return twist_roll_lean(0.0, away, arm_swing)
            bob = 0.04 * amp * math.sin(leg + math.pi)
            if punch >= 0.0:
                return twist_roll_lean(0.0, 0.18, 0.25 + 1.20 * p_ext + 0.45 * p_wind)
            return twist_roll_lean(0.0, 0.08, 0.22 + 0.10 * attack + bob)
        if punch >= 0.0:
            if left:
                return twist_roll_lean(0.0, -0.28 - 0.10 * p_ext, 0.50 + 0.15 * p_ext)
            return twist_roll_lean(0.0, 0.10 + 0.12 * p_ext, 0.20 + 1.15 * p_ext)
        return twist_roll_lean(0.0, away if left else -away, arm_swing)
    if "Shoulder" in name:
        if punch >= 0.0 and not left:
            return twist_roll_lean(0.0, 0.0, 0.05 + 0.28 * p_ext)
        roll = arm_swing * 0.15
        return twist_roll_lean(0.0, roll if left else -roll, 0.06 * amp * max(0.0, arm_stride))
    if "ForeArm" in name:
        if weapon > 0.0 and throwable < 0.5:
            if left:
                if two_handed > 0.5:
                    return rot_x(0.85 + 0.25 * attack - 0.10 * rc)
                return rot_x(0.16 + 0.20 * amp + elbow + 0.55 * run + 0.20 * attack)
            if two_handed > 0.5:
                return rot_x(0.80 + 0.10 * attack + 0.16 * rc)
            return rot_x(0.55 + 0.35 * attack + 0.22 * rc)
        if throwable > 0.5:
            if left:
                if punch >= 0.0:
                    return rot_x(0.70 + 0.15 * p_ext)
                return rot_x(0.16 + 0.20 * amp + elbow + 0.55 * run)
            if punch >= 0.0:
                return rot_x(0.15 + 1.45 * p_wind)
            return rot_x(0.95 + 0.15 * attack)
        if punch >= 0.0:
            if left:
                return rot_x(1.40 - 0.15 * p_ext)
            return rot_x(0.15 + 1.15 * (1.0 - p_ext))
        return rot_x(0.16 + 0.20 * amp + elbow + 0.55 * run)
    if "Hand" in name:
        if punch >= 0.0:
            if left:
                return rot_x(0.10 - 0.10 * p_ext)
            if throwable > 0.5:
                return rot_x(0.25 - 0.35 * p_ext + 0.35 * p_wind)
            return rot_x(0.10 + 0.20 * p_ext)
        return rot_x(0.10 * amp * max(0.0, math.sin(leg + math.pi + 0.2)))
    if "Pelvis" in name:
        yaw = 0.10 * amp * stride
        if punch >= 0.0 and throwable < 0.5:
            yaw -= 0.10 * p_ext
        m = twist_roll_lean(yaw, 0.055 * amp * math.sin(phase), -0.05 * run + 0.015 * rc)
        m[1, 3] -= 0.0075 * amp * (1.0 - math.cos(2.0 * phase))
        return m
    if "Spine" in name:
        yaw = -0.05 * amp * stride
        if punch >= 0.0:
            yaw += 0.12 * p_wind - 0.10 * (1.0 - p_wind) if throwable > 0.5 else -0.10 * p_ext
        return twist_roll_lean(yaw, -0.09 * amp * math.sin(phase), -0.09 * run + 0.03 * rc)
    if "Chest" in name:
        yaw = -0.13 * amp * stride * (1.0 - 0.6 * armed)
        lean = -(0.05 * amp + 0.22 * run + 0.05 * attack)
        if weapon > 0.0 and throwable < 0.5:
            lean -= 0.06 * attack
            yaw += 0.06 * two_handed * attack
            lean += 0.05 * rc
        if punch >= 0.0:
            if throwable > 0.5:
                yaw += 0.32 * p_wind - 0.34 * p_ext
            else:
                yaw -= 0.34 * p_ext
            lean -= 0.12 * p_ext
        return twist_roll_lean(yaw, 0.14 * amp * math.sin(phase), lean)
    if "Neck" in name:
        yaw = 0.06 * amp * stride
        if punch >= 0.0:
            yaw += (-0.12 * p_wind + 0.12 * p_ext) if throwable > 0.5 else 0.12 * p_ext
        return twist_roll_lean(yaw, -0.03 * amp * math.sin(phase), 0.03 * amp)
    if "Head" in name:
        yaw = 0.05 * amp * stride
        if punch >= 0.0:
            yaw += (-0.10 * p_wind + 0.10 * p_ext) if throwable > 0.5 else 0.10 * p_ext
        return twist_roll_lean(yaw, -0.05 * amp * math.sin(phase), 0.02 * amp * (1.0 - math.cos(2.0 * phase)))
    return np.eye(4)


def joint_anim_jump(name, t, vault):
    """models3d_draw.cpp JumpAnim(): t 0..1 through the game's jump frames (0 the feet leave the road, 1 they land).
    A plain jump folds both legs under the body; a vault over a vehicle sweeps them to one side and plants the
    leading arm on the bonnet."""
    left = ".L" in name
    rise = math.sin(math.pi * max(0.0, min(1.0, t)))
    if "Thigh" in name:
        lead = 1.0 if (left == vault) else (0.55 if vault else 0.72)
        forward = 0.95 * rise * lead
        if vault:
            roll = (-0.30 if left else -0.12) * rise
        else:
            roll = (-0.06 if left else 0.06) * rise
        return twist_roll_lean(0.0, roll, forward)
    if "Calf" in name:
        return rot_x(-(0.20 + (0.95 if (left == vault) else 0.70) * rise) * (0.35 + 0.65 * rise))
    if "Foot" in name:
        return rot_x(-0.30 * rise)
    if "Toe" in name:
        return rot_x(0.10 * rise)
    if "UpperArm" in name:
        if vault:
            pitch = (1.15 if left else 0.30) * rise
            roll = (-0.30 if left else -0.60) * rise
        else:
            pitch = 0.60 * rise
            roll = (0.40 if left else -0.40) * rise
        return twist_roll_lean(0.0, roll, pitch)
    if "Shoulder" in name:
        return twist_roll_lean(0.0, 0.0, 0.10 * rise)
    if "ForeArm" in name:
        if vault and left:
            bend = 0.20 * rise
        else:
            bend = (0.35 + 0.60 * rise) * rise
        return rot_x(bend)
    if "Hand" in name:
        return rot_x(0.12 * rise)
    if "Pelvis" in name:
        m = twist_roll_lean(0.0, 0.0, (0.20 if vault else 0.10) * rise)
        m[1, 3] -= 0.012 * rise
        return m
    if "Spine" in name:
        return twist_roll_lean(0.0, 0.0, 0.10 * rise)
    if "Chest" in name:
        return twist_roll_lean(0.0, 0.0, (0.18 if vault else 0.08) * rise)
    if "Neck" in name:
        return twist_roll_lean(0.0, 0.0, -0.10 * rise)
    if "Head" in name:
        return twist_roll_lean(0.0, 0.0, -0.12 * rise)
    return np.eye(4)


def build_bones(ped, anim_of):
    """pose(joint) * inverse bind, in the model's own order."""
    skins = ped["skinjoints"]
    names = ped["names"]
    order = sorted(range(len(skins)), key=lambda j: depth(ped, skins[j]))
    glob = {}
    for j in order:
        node = skins[j]
        local = np.eye(4)
        local[:3, 3] = ped["transl"][node]
        anim = anim_of(names[node])
        local = local @ anim
        p = ped["parents"].get(node)
        # the parent chain may contain non-joint nodes (the root): walk up to the nearest posed joint
        while p is not None and p not in skins:
            p = ped["parents"].get(p)
        if p is None:
            glob[node] = local
        else:
            glob[node] = glob[p] @ local
    return [glob[skins[j]] @ ped["ibm"][j].T for j in range(len(skins))]


def depth(ped, node):
    d = 0
    p = ped["parents"].get(node)
    while p is not None:
        d += 1
        p = ped["parents"].get(p)
    return d


def pose_triangles(ped, anim_of):
    """Skinned triangles and their posed vertex normals: the renderer's linear blend skinning, vectorised by joint
    (positions and normals are blended by the same weights, so the shading follows the bend)."""
    mats = build_bones(ped, anim_of)
    tris, normals, colours = [], [], []
    for pos, nrm, jt, wt, index, mat, colour in ped["prims"]:
        v = np.concatenate([pos, np.ones((len(pos), 1))], axis=1)
        w = wt / np.maximum(wt.sum(axis=1, keepdims=True), 1e-12)
        out = np.zeros((len(pos), 3))
        nout = np.zeros((len(pos), 3))
        for k in range(4):
            active = w[:, k] > 0.0
            if not active.any():
                continue
            for jj in np.unique(jt[active, k]):
                sel = active & (jt[:, k] == jj)
                m = mats[jj]
                out[sel] += (v[sel] @ m.T)[:, :3] * w[sel, k, None]
                nout[sel] += (nrm[sel] @ m[:3, :3].T) * w[sel, k, None]
        lengths = np.linalg.norm(nout, axis=1)
        nout = np.divide(nout, lengths[:, None], out=np.zeros_like(nout), where=lengths[:, None] > 1e-9)
        faces = index[:(len(index) // 3) * 3].reshape(-1, 3)
        if len(faces) == 0:
            continue
        tris.append(out[faces])
        normals.append(nout[faces])
        colours.extend([colour] * len(faces))
    return np.concatenate(tris), colours, np.concatenate(normals)


def strip(path, out, poses, yaw=62.0, hair=0, beard=0, face=0, outfit=0, draw_all=False, size=220):
    ped = read_ped(path, hair=hair, beard=beard, face=face, outfit=outfit, draw_all=draw_all)
    images = []
    for label, anim in poses:
        tris, colours, normals = pose_triangles(ped, anim)
        img, _s, _e = ms.render_view(tris, colours, yaw, -14.0, size, vertex_normals=normals)
        images.append((label, Image.fromarray(np.clip(img * 255, 0, 255).astype(np.uint8))))
    sheet = Image.new("RGB", (size * len(images), size))
    for i, (label, im) in enumerate(images):
        sheet.paste(im, (i * size, 0))
    sheet.save(out)
    print(out)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("model")
    parser.add_argument("out")
    parser.add_argument("what", nargs="?", default="walk")
    parser.add_argument("--hair", type=int, default=0)
    parser.add_argument("--beard", type=int, default=0)
    parser.add_argument("--face", type=int, default=0)
    parser.add_argument("--outfit", type=lambda v: int(v, 0), default=0)
    parser.add_argument("--size", type=int, default=220, help="pixels per frame")
    parser.add_argument("--all", action="store_true", help="draw every variant and garment layer")
    args = parser.parse_args()
    model, out, what = args.model, args.out, args.what
    phases = [i / 8.0 for i in range(8)]
    strike = [i / 7.0 for i in range(8)]
    if what == "walk":
        poses = [("phase %.2f" % p, lambda n, p=p: joint_anim(n, p * 2.0 * math.pi, 1.0)) for p in phases]
    elif what == "run":
        poses = [("phase %.2f" % p, lambda n, p=p: joint_anim(n, p * 2.0 * math.pi, 1.0)) for p in phases]
    elif what == "gun1":
        poses = [("p %.2f" % p, lambda n, p=p: joint_anim(n, p * 2.0 * math.pi, 1.0, 1.0, 1.0)) for p in phases]
    elif what == "gun2":
        poses = [("p %.2f" % p, lambda n, p=p: joint_anim(n, p * 2.0 * math.pi, 1.0, 2.0, 1.0)) for p in phases]
    elif what == "punch":
        poses = [("t %.2f" % t, lambda n, t=t: joint_anim(n, 0.0, 0.0, 0.0, 0.0, t)) for t in strike]
    elif what == "throw":
        poses = [("t %.2f" % t, lambda n, t=t: joint_anim(n, 0.0, 0.0, 3.0, 0.0, t)) for t in strike]
    elif what == "throwwalk":
        poses = [("p %.2f" % p, lambda n, p=p: joint_anim(n, p * 2.0 * math.pi, 1.0, 3.0, 0.0, -1.0)) for p in phases]
    elif what == "recoil":
        poses = [("r %.2f" % r, lambda n, r=r: joint_anim(n, 0.0, 0.0, 2.0, 1.0, -1.0, r)) for r in strike]
    else:
        vault = what == "vault"
        poses = [("t %.1f" % (i / 5.0), lambda n, i=i, v=vault: joint_anim_jump(n, i / 5.0, v)) for i in range(6)]
    strip(model, out, poses, hair=args.hair, beard=args.beard, face=args.face, outfit=args.outfit,
          draw_all=args.all, size=args.size)
