"""The faces: one realistic head, shaped into the ten faces of the pedestrians.

The mesh is `face_base.npz` (save_face_base.py: the man's and the woman's head of Blender Studio's Human Base Meshes 1.4.1,
CC0, on one topology). `Head(face)` lays it on the pedestrian's skull and gives it the traits of a face; build_ped.py builds
the skin, the lips, the beards, the masks and the brows on what it returns. Needs numpy only.

All lengths are in skull radii, as in build_ped.py: X across, Y up from the head joint, Z to the back. The three scales are
those of a real head once HEAD_SHAPE has drawn the skull in, so nothing on the face is stretched.

Above the brow and round the back the skin is brought onto the skull's own sections (`skull`), because the cranium, the
hair, the helmets and the hats are shared by every face and cut to those.
"""
import os

import numpy as np

SCALE = np.array([10.27, 9.35, 9.69])            # skull radii to a metre of the base: across, up, back
_EYE_M = np.array([0.0329, -0.1218, 1.5737])     # the eyeball in the base's metres (x, y back, z up)
_EYE_RM = 0.0120
EYE_Y, SEAM_Y = 0.130, -0.533                    # the eyeball's centre and the line between the lips
EYE_X = float(_EYE_M[0] * SCALE[0])
EYE_Z = -0.752                                   # the eyeball's centre
EYE_R = _EYE_RM * SCALE                          # its half axes
MOUTH = 0.290                                    # the mouth's half width before the traits


def step(a, b, x):
    t = np.clip((np.asarray(x, float) - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def bell(v, c, w):
    return np.exp(-((np.asarray(v, float) - c) / w) ** 2)


_base = np.load(os.path.join(os.path.dirname(os.path.abspath(__file__)), "face_base.npz"))
FACES, LIP, NECK, CREASE, LASH = (_base["faces"], _base["lip"].astype(bool), _base["neck"].astype(float), _base["crease"].astype(float),
                                          _base["lash"])


def _place(v):
    v = v.astype(float)
    return np.stack([v[:, 0] * SCALE[0], EYE_Y + (v[:, 2] - _EYE_M[2]) * SCALE[1], EYE_Z + (v[:, 1] - _EYE_M[1]) * SCALE[2]], 1)


MALE, FEMALE = _place(_base["male"]), _place(_base["female"])


def ball_z(x, y, lift=0.0):
    """The front of the eyeball at (|x|, y), `lift` off it."""
    q = 1.0 - ((x - EYE_X) / EYE_R[0]) ** 2 - ((y - EYE_Y) / EYE_R[1]) ** 2
    return EYE_Z - np.sqrt(np.maximum(q, 0.0)) * EYE_R[2] - lift


def shape(t, jaw):
    """The base with the traits `t` of a face; `jaw(Y)` is the width of its jaw against the oval one."""
    p = MALE + (FEMALE - MALE) * t["soft"]
    X, Y, Z = p[:, 0].copy(), p[:, 1].copy(), p[:, 2].copy()
    sx = np.where(X >= 0.0, 1.0, -1.0)
    ax = np.abs(X)
    front = step(0.15, -0.35, Z)
    # the jaw and the chin
    wide = np.interp(Y, *jaw) ** 0.55                        # (the base's own jaw is wider than the oval one)
    ax = ax * (1.0 + (wide - 1.0) * step(-0.05, -0.40, Y) * (1.0 - NECK) * step(0.05, 0.35, ax))
    chin = t["chin"] - 1.0
    Z = Z - 0.060 * chin * bell(Y, -0.86, 0.13) * bell(ax, 0.0, 0.24) * front
    Y = Y - 0.055 * chin * step(-0.66, -0.98, Y) * (1.0 - NECK) * front
    ax = ax * (1.0 + 0.10 * chin * bell(Y, -0.90, 0.16) * bell(ax, 0.16, 0.16) * front)
    # the cheekbones, the hollow under them
    ax = ax + 0.030 * (t["cheek"] - 1.0) * bell(Y, -0.08, 0.17) * bell(ax, 0.62, 0.20) * front
    Z = Z - 0.030 * (t["cheek"] - 1.0) * bell(Y, -0.08, 0.15) * bell(ax, 0.46, 0.17) * front
    Z = Z + 0.034 * (t["hollow"] - 0.8) * bell(Y, -0.40, 0.17) * bell(ax, 0.48, 0.14) * front
    ax = ax - 0.030 * (t["hollow"] - 0.8) * bell(Y, -0.42, 0.18) * bell(ax, 0.62, 0.17) * front
    # the brow ridge, and the furrows between the brows
    Z = Z - 0.040 * (t["ridge"] - 1.0) * bell(Y, 0.275, 0.070) * (bell(ax, 0.26, 0.20) + 0.5 * bell(ax, 0.0, 0.12)) * front
    frown = t["frown"]
    Z = Z + frown * 0.022 * bell(ax, 0.070, 0.022) * bell(Y, 0.255, 0.070) * front
    Z = Z - frown * 0.020 * bell(ax, 0.140, 0.045) * bell(Y, 0.225, 0.050) * front
    Y = Y - frown * 0.030 * bell(ax, 0.16, 0.12) * bell(Y, 0.265, 0.065) * front
    # the nose: longer or shorter from the root down (the lip under it gives way), wider, its bridge and its tip
    nose = step(0.36, 0.20, ax) * step(-0.47, -0.36, Y) * (1.0 - step(0.02, 0.18, Y)) * front
    down = np.where(Y > -0.34, step(0.06, -0.34, Y), step(-0.50, -0.34, Y)) * step(0.42, 0.18, ax) * front
    Y = Y - 0.44 * (t["nose_len"] - 1.0) * down
    ax = ax * (1.0 + (0.90 * t["nose_w"] - 1.0) * nose)      # (the base's own nose is a broad one)
    Z = Z - 0.085 * (t["bridge"] - 1.0) * bell(ax, 0.0, 0.085) * bell(Y, -0.02, 0.15) * front
    Z = Z - 0.150 * (t["tip"] - 1.0) * bell(ax, 0.0, 0.13) * bell(Y, -0.23, 0.10) * front
    # the relief round the eyes: a high narrow root of the nose with a notch under the forehead, the orbit sunk beside it and
    # under the brow, and a midface that turns away to the sides instead of lying flat across
    Z = Z - 0.075 * t["root"] * bell(ax, 0.0, 0.062) * bell(Y, 0.075, 0.125) * front
    Z = Z + 0.022 * t["root"] * bell(ax, 0.0, 0.12) * bell(Y, 0.205, 0.048) * front
    Z = Z + 0.045 * t["orbit"] * bell(ax, 0.165, 0.050) * bell(Y, 0.125, 0.085) * front
    Z = Z + 0.040 * t["orbit"] * bell(ax, 0.33, 0.17) * bell(Y, 0.222, 0.030) * front
    turned = step(0.24, 0.62, ax) * step(-0.70, -0.32, Y) * (1.0 - step(-0.30, 0.16, Y)) * front
    Z = Z + 0.060 * t["turned"] * turned
    ax = ax * (1.0 - 0.045 * t["turned"] * turned)
    # the fold from the wing of the nose to the corner of the mouth
    fold_x = 0.205 + 0.14 * step(-0.27, -0.54, Y)
    fold = (t["fold"] - 0.6) * step(-0.62, -0.50, Y) * (1.0 - step(-0.36, -0.22, Y)) * front
    Z = Z + 0.011 * fold * bell(ax, fold_x, 0.026)
    Z = Z - 0.009 * fold * bell(ax, fold_x + 0.060, 0.045)
    ax = np.maximum(ax, 0.0)
    # the mouth: its width, how full the lips are, how far the corners hang
    mouth = t["mouth"] / MOUTH
    by_mouth = bell(Y, SEAM_Y, 0.15) * front
    ax = ax * (1.0 + (mouth - 1.0) * by_mouth * step(0.72, 0.34, ax))
    m = ax / t["mouth"]
    full = (t["lips"] - 1.0) * step(1.05, 0.60, m) * front
    o = Y - SEAM_Y
    Y = Y + 0.55 * full * o * bell(o, 0.0, 0.11)
    Z = Z - 0.050 * full * bell(o, 0.0, 0.085)
    Y = Y - 0.055 * t["droop"] * np.minimum(1.0, m) ** 2.2 * (1.0 - step(1.0, 1.7, m)) * bell(o, 0.0, 0.10) * front
    # the lids turn about the ball: the upper one closes or opens, the lower one goes with it by a third, and the outer corner
    # stands higher or lower; both die out before the brow and the cheekbone
    dx, dy, dz = ax - EYE_X, Y - EYE_Y, Z - EYE_Z
    r = np.sqrt((dx / EYE_R[0]) ** 2 + (dy / EYE_R[1]) ** 2 + (dz / EYE_R[2]) ** 2)
    by_eye = (1.0 - step(1.12, 1.75, r)) * (dz < 0.02)
    edge = -0.012 + 0.10 * dx                                # between the lids
    share = np.where(dy > edge, step(edge - 0.004, edge + 0.018, dy), -0.40 * step(edge + 0.004, edge - 0.018, dy))
    share = share * np.sqrt(np.clip(1.0 - (dx / 0.155) ** 2, 0.0, 1.0))
    turn = by_eye * ((t["lids"] - 1.0) * 0.085 * share) / EYE_R[1]
    u, w = dy / EYE_R[1], dz / EYE_R[2]
    c, n = np.cos(turn), np.sin(turn)
    u, w = u * c - w * n, u * n + w * c
    v = dx / EYE_R[0]
    turn = by_eye * (t["tilt"] - 0.012) / 0.150
    c, n = np.cos(turn), np.sin(turn)
    v, u = v * c - u * n, v * n + u * c
    # nowhere inside the ball
    r = np.sqrt(v * v + u * u + w * w)
    out = np.where((r < 1.012) & (r > 0.6) & (w < 0.0), 1.012 / np.maximum(r, 1e-6), 1.0)
    ax, Y, Z = EYE_X + v * out * EYE_R[0], EYE_Y + u * out * EYE_R[1], EYE_Z + w * out * EYE_R[2]
    return np.stack([np.where(p[:, 0] == 0.0, 0.0, sx * np.maximum(ax, 0.0)), Y, Z], 1)


def on_skull(p, skull, neck):
    """The head brought onto the pedestrian's skull above the brow and behind the cheeks, and its neck into the pedestrian's.

    `skull(Y)` gives the half width, the half depth and the middle of the skull's section, `neck` the half axes of the neck."""
    hx, hz, zc = np.array([skull(y) for y in p[:, 1]]).T
    x, z = p[:, 0], p[:, 2]
    a = np.abs(np.arctan2(x / hx, (zc - z) / hz))
    r = np.sqrt((x / hx) ** 2 + ((z - zc) / hz) ** 2)
    w = np.maximum(step(0.21, 0.385, p[:, 1]), step(1.05, 1.55, a) * step(-0.62, -0.30, p[:, 1]))
    f = np.maximum(r, 1e-3) ** -w
    x, z = x * f, zc + (z - zc) * f
    q = np.sqrt((x / neck[0]) ** 2 + (z / neck[1]) ** 2)
    k = NECK * np.where(q > 1.0, 1.0 - 1.0 / np.maximum(q, 1e-3), 0.0)
    return np.stack([x * (1.0 - k), p[:, 1], z * (1.0 - k)], 1)


def normals(p, faces=FACES):
    n = np.cross(p[faces[:, 2]] - p[faces[:, 0]], p[faces[:, 3]] - p[faces[:, 1]])
    out = np.zeros_like(p)
    for k in range(4):
        np.add.at(out, faces[:, k], n)
    return out / np.maximum(np.linalg.norm(out, axis=1), 1e-12)[:, None]


def cut(p, top):
    """The faces below the height `top`: (points, faces with their source, the border). A face across it is cut there."""
    points, made, out, source, border = [tuple(q) for q in p], {}, [], [], []

    def cross(i, j):
        key = (min(i, j), max(i, j))
        if key not in made:
            i, j = key
            t = (top - p[i][1]) / (p[j][1] - p[i][1])
            q = p[i] + (p[j] - p[i]) * t
            made[key] = len(points)
            border.append(len(points))
            points.append((q[0], top, q[2]))
        return made[key]

    for k, f in enumerate(FACES):
        f = [int(i) for i in f]
        f = [i for n, i in enumerate(f) if i != f[n - 1]]
        under = [p[i][1] < top for i in f]
        if all(under):
            out.append(f)
            source.append(k)
        elif any(under):
            line = []
            for n, i in enumerate(f):
                j = f[(n + 1) % len(f)]
                if p[i][1] < top:
                    line.append(i)
                if (p[i][1] < top) != (p[j][1] < top):
                    line.append(cross(i, j))
            out.append(line)
            source.append(k)
    return np.array(points), out, source, border
