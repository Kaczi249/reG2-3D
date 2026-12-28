"""The hands: a realistic hand mesh, its joints, its skin weights and its poses.

The mesh is `hand_base.npz` — the realistic hand of Blender Studio's Human Base Meshes 1.4.1 (CC0, see tools/models/vr/CREDITS.txt), a
right hand, open, in metres: the wrist at the origin, the fingers down -z, the palm towards +y, the thumb towards +x.
Both users read it from here: build_ped.py puts it on the pedestrians, build_vr_hand.py makes the hands of the VR
version, so the two always agree on where a knuckle is.

Hand frame of a pedestrian (`fit`): (out, up, back) from the wrist — away from the thigh, up the arm, to the rear. For the
left hand that is (x, y, z) of the model; the right hand is its mirror. Nothing here needs Blender: numpy only, and
tools/models/peds.py takes the bones' places from JOINTS below.
"""
import math
import os

import numpy as np

SCALE = 0.225              # metres of the mesh -> units of the pedestrian (0.42 tall)
FINGERS = ("Index", "Middle", "Ring", "Little")
THUMB = "Thumb"

# The joints in the mesh's own metres: the knuckle, the two finger joints and the finger's end. The finger joints are the
# middles of the rings where the mesh parts its phalanges; the knuckles sit inside the palm, 2 cm above the webs.
JOINTS_M = {
    "Index": ((0.0315, -0.0065, -0.0925), (0.0450, -0.0008, -0.1416), (0.0511, 0.0071, -0.1671), (0.0545, 0.0115, -0.1893)),
    "Middle": ((0.0095, -0.0085, -0.0940), (0.0141, -0.0015, -0.1492), (0.0173, 0.0078, -0.1800), (0.0186, 0.0130, -0.2047)),
    "Ring": ((-0.0110, -0.0060, -0.0900), (-0.0136, 0.0024, -0.1463), (-0.0129, 0.0132, -0.1701), (-0.0123, 0.0190, -0.1938)),
    "Little": ((-0.0290, -0.0005, -0.0830), (-0.0438, 0.0109, -0.1287), (-0.0484, 0.0159, -0.1458), (-0.0526, 0.0195, -0.1657)),
    "Thumb": ((0.0230, 0.0080, -0.0220), (0.0629, 0.0187, -0.0683), (0.0754, 0.0234, -0.0909), (0.0900, 0.0240, -0.1120)),
}
# How the palm sits on the arm of a pedestrian: bent back at the wrist and turned towards the little finger, as a hand is
# that holds a pistol level with the forearm. The grips of the weapons are made for a palm in this place.
WRIST = (0.0010, 0.0045, 0.0)      # the middle of the wrist in the mesh
WRIST_BACK, WRIST_TURN = math.radians(15.0), math.radians(9.0)
WRIST_OUT, WRIST_REAR = 0.0008, 0.0008
SPLAY = 0.15                       # how much of the mesh's spread of the fingers stays in the rest pose


def _bend(p):
    """Mesh metres -> hand frame, the wrist bent smoothly over 3 cm so that the forearm's end stays upright."""
    p = np.atleast_2d(np.asarray(p, float))
    o = -(p[:, 1] - WRIST[1]) * SCALE
    u = p[:, 2] * SCALE
    f = -(p[:, 0] - WRIST[0]) * SCALE
    t = np.clip((0.010 - p[:, 2]) / 0.040, 0.0, 1.0)
    t = t * t * (3.0 - 2.0 * t)
    a, b = WRIST_BACK * t, WRIST_TURN * t
    o, u = o * np.cos(a) - u * np.sin(a), o * np.sin(a) + u * np.cos(a)
    f, u = f * np.cos(b) - u * np.sin(b), f * np.sin(b) + u * np.cos(b)
    return np.stack([o + WRIST_OUT * t, u, f + WRIST_REAR * t], 1)


def rotation(v):
    """The matrix of a rotation vector."""
    v = np.asarray(v, float)
    a = float(np.linalg.norm(v))
    if a < 1e-9:
        return np.eye(3)
    x, y, z = v / a
    k = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]])
    return np.eye(3) + math.sin(a) * k + (1.0 - math.cos(a)) * (k @ k)


def _straighten(finger, joints):
    """The turn about the knuckle that takes the finger's spread out of the rest pose."""
    d = joints[2] - joints[0]
    spread = math.atan2(d[2], -d[1])
    mean = -0.02
    return rotation(((spread - mean) * (1.0 - SPLAY), 0.0, 0.0))


def _joints():
    out = {}
    for name, pts in JOINTS_M.items():
        j = _bend(pts)
        if name != THUMB:
            r = _straighten(name, j)
            j = j[0] + (j - j[0]) @ r.T
        out[name] = j
    return out


JOINTS = _joints()


def bones(side, sx):
    """The bones of one hand for tools/models/peds.py: (name, parent, offset from the parent)."""
    out = []
    for name in FINGERS + (THUMB,):
        last, parent = np.zeros(3), "Hand." + side
        for k in range(3):
            d = JOINTS[name][k] - last
            bone = "%s%d.%s" % (name, k + 1, side)
            out.append((bone, parent, (round(float(sx * d[0]), 5), round(float(d[1]), 5), round(float(d[2]), 5))))
            last, parent = JOINTS[name][k], bone
    return out


# ---- the poses -------------------------------------------------------------------------------------------------------
# Rotation vectors of the left hand's joints (the right hand mirrors: y and z change sign). models3d_draw.cpp kFingerPose
# and pedpose.py read the same three poses: a fist, a hand round a weapon's grip, an open hand; `open` runs from -1 to 1.
CURL_FIST = ((1.32, 1.62, 0.92), (1.36, 1.66, 0.95), (1.38, 1.66, 0.95), (1.40, 1.70, 1.00))
CURL_GRIP = ((0.72, 1.32, 0.62), (0.80, 1.38, 0.66), (0.86, 1.36, 0.66), (0.92, 1.26, 0.62))
CURL_OPEN = ((-0.10, 0.02, 0.0), (-0.08, 0.02, 0.0), (-0.08, 0.04, 0.0), (-0.06, 0.06, 0.0))
SPREAD_OPEN = (0.13, 0.03, -0.07, -0.17)
THUMB_FIST = ((0.22, 1.51, 0.17), (0.03, 0.17, -0.97), (-0.44, 0.13, -0.89))
THUMB_GRIP = ((0.39, 1.46, 0.21), (-0.61, 0.11, -0.99), (-0.05, 0.01, -0.0))
THUMB_OPEN = ((0.04, 0.14, -0.3), (-0.11, -0.01, 0.04), (-0.16, -0.0, -0.04))


def pose(open_k):
    """{bone without its side: rotation vector} of the left hand, -1 a fist, 0 round a grip, 1 open."""
    out = {}

    def mix(fist, grip, wide):
        fist, grip, wide = np.array(fist, float), np.array(grip, float), np.array(wide, float)
        return grip + (fist - grip) * -open_k if open_k < 0.0 else grip + (wide - grip) * open_k

    for i, name in enumerate(FINGERS):
        for k in range(3):
            out["%s%d" % (name, k + 1)] = mix((0, 0, -CURL_FIST[i][k]), (0, 0, -CURL_GRIP[i][k]),
                                              (SPREAD_OPEN[i] if k == 0 else 0.0, 0, -CURL_OPEN[i][k]))
    for k in range(3):
        out["Thumb%d" % (k + 1)] = mix(THUMB_FIST[k], THUMB_GRIP[k], THUMB_OPEN[k])
    return out


# ---- the mesh --------------------------------------------------------------------------------------------------------
BONES = ["Hand"] + ["%s%d" % (n, k) for n in FINGERS + (THUMB,) for k in (1, 2, 3)]
_SETS = {3: "Index3", 4: "Middle3", 5: "Ring3", 11: "Little3", 16: "Index2", 15: "Middle2", 14: "Ring2", 12: "Little2",
         19: "Index1", 18: "Middle1", 17: "Ring1", 13: "Little1", 21: "Thumb3", 22: "Thumb2", 23: "Thumb1", 24: "Hand"}
NAIL_SET = 10


def _smooth(w, edges, rounds, mask=None):
    n = len(w)
    deg = np.bincount(edges.ravel(), minlength=n)[:, None].astype(float)
    for _ in range(rounds):
        s = np.zeros_like(w)
        np.add.at(s, edges[:, 0], w[edges[:, 1]])
        np.add.at(s, edges[:, 1], w[edges[:, 0]])
        new = 0.5 * w + 0.5 * s / deg
        w = new if mask is None else np.where(mask[:, None], new, w)
    return w


def load(level=1):
    """The mesh in its own metres: vertices, quads, uv a corner, nail faces, weights a vertex over BONES."""
    d = np.load(os.path.join(os.path.dirname(os.path.abspath(__file__)), "hand_base.npz"))
    v, f, s, uv = d["v%d" % level], d["f%d" % level], d["s%d" % level], d["uv%d" % level]
    edges = np.unique(np.sort(np.concatenate([f[:, [i, (i + 1) % 4]] for i in range(4)]), 1), axis=0)
    w = np.zeros((len(v), len(BONES)))
    for face, st in zip(f, s):
        if st == NAIL_SET:
            c = v[face].mean(0)
            name = min(JOINTS_M, key=lambda n: np.linalg.norm(c - 0.5 * (np.array(JOINTS_M[n][2]) + np.array(JOINTS_M[n][3])))) + "3"
        else:
            name = _SETS[int(st)]
        w[face, BONES.index(name)] += 1.0
    w /= w.sum(1, keepdims=True)
    # The palm past the knuckles belongs to the fingers (on the back of the hand from the knuckle itself, in the palm from
    # the crease before the webs) and the ball of the thumb to the thumb.
    hand = w[:, 0] > 0.5
    knuckle = np.array([JOINTS_M[n][0] for n in FINGERS])
    nxt = np.array([JOINTS_M[n][1] for n in FINGERS])
    for i in np.nonzero(hand)[0]:
        k = int(np.argmin(np.abs(v[i, 0] - (knuckle[:, 0] + (nxt - knuckle)[:, 0] * 0.3))))
        axis = nxt[k] - knuckle[k]
        t = float(np.dot(v[i] - knuckle[k], axis) / np.dot(axis, axis))
        palm_side = np.clip((v[i, 1] - knuckle[k][1]) / 0.014, 0.0, 1.0)
        if t > 0.02 + 0.26 * palm_side:
            w[i] = 0.0
            w[i, BONES.index(FINGERS[k] + "1")] = 1.0
    a, b = np.array(JOINTS_M[THUMB][0]), np.array(JOINTS_M[THUMB][1])
    t = np.clip(((v - a) @ (b - a)) / np.dot(b - a, b - a), 0.0, 1.0)
    dist = np.linalg.norm(v - (a + t[:, None] * (b - a)), axis=1)
    ball = hand & (w[:, 0] > 0.5) & (dist < 0.010 + 0.008 * t) & (t > 0.18)
    w[ball] = 0.0
    w[ball, BONES.index("Thumb1")] = 1.0
    w = _smooth(w, edges, 3 * level + 1)
    w = _smooth(w, edges, 10 * level, mask=(w[:, 0] > 0.02) & (w[:, 0] < 0.98))
    top = np.argsort(w, 1)[:, :-4]
    np.put_along_axis(w, top, 0.0, 1)
    w[w < 0.01] = 0.0
    w /= w.sum(1, keepdims=True)
    return v, f, uv, s == NAIL_SET, w


def fit(level=1):
    """The left hand of a pedestrian in the hand frame: vertices, quads, uv, nail faces, weights."""
    v, f, uv, nail, w = load(level)
    p = _bend(v)
    out = p.copy()
    for name in FINGERS:
        j = _bend(JOINTS_M[name])
        r = _straighten(name, j)
        share = sum(w[:, BONES.index("%s%d" % (name, k))] for k in (1, 2, 3))[:, None]
        out += share * (j[0] + (p - j[0]) @ r.T - p)
    return out, f, uv, nail, w


def skin(p, w, angles):
    """The vertices `p` of the hand frame in the pose `angles` ({bone: rotation vector})."""
    out = p * w[:, :1]
    for name in FINGERS + (THUMB,):
        r, at = np.eye(3), JOINTS[name][0]
        for k in range(3):
            bone = "%s%d" % (name, k + 1)
            r2 = r @ rotation(angles.get(bone, (0, 0, 0)))
            out = out + w[:, BONES.index(bone)][:, None] * (at + (p - JOINTS[name][k]) @ r2.T)
            at = at + r2 @ (JOINTS[name][k + 1] - JOINTS[name][k])
            r = r2
    return out
