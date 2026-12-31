"""The undressed body of a pedestrian, from the neck to the toes: body_base.npz fitted to the rig, and the map from the man to the woman.

The base (save_body_base.py) is a man of 1.68 m from Blender Studio's Human Base Meshes (CC0), standing with his arms down and
his legs side by side; the woman is the same mesh in her own shape. `fit` gives him the height and the girth of a build. numpy only.
"""
import os

import numpy as np

# The joints the base stands on, metres, the left side: x to the side, y to the back, z up from the soles. Times SCALE they are
# the joints of the rig as figure_joint() of build_ped.py leaves them; the shoulders stand in from the arm's bone, so that the arm
# hangs a little outwards, as arms do.
JOINTS = {"shoulder": (0.196, 0.004, 1.345), "elbow": (0.214, 0.004, 1.062), "wrist": (0.219, 0.002, 0.832),
          "hip": (0.0940, 0.000, 0.862), "knee": (0.0935, 0.000, 0.478), "ankle": (0.0935, 0.012, 0.105), "toe": (0.1080, -0.120, 0.020)}
# The woman: her own height (1.64 m), shoulders and hips, the hands hanging clear of the hips.
JOINTS_F = {"shoulder": (0.1680, 0.004, 1.3088), "elbow": (0.1935, 0.006, 1.0410), "wrist": (0.2170, -0.002, 0.8140),
            "hip": (0.0925, 0.000, 0.853), "knee": (0.0860, 0.000, 0.4755), "ankle": (0.0820, 0.012, 0.1078), "toe": (0.0950, -0.114, 0.0169)}
SCALE = 0.2398             # metres of the base -> units of the pedestrian
NIPPLE = (0.1050, 1.2350)  # x, z on the chest


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def joint(name, height, ground, woman=False):
    """Where a joint of the left side is in the fitted body (game axes, before the ground lift)."""
    x, y, z = (JOINTS_F if woman else JOINTS)[name]
    return np.array([x * SCALE, (z * SCALE + ground) * height, y * SCALE])


def fit(girth, height, ground, woman=False):
    """(points, faces, {arm, leg, neck, shade}) in the game's axes (y up, the front -z) before the ground lift; `height` is the
    build's height_scale, `ground` where the soles stand. Point i of the woman is point i of the man."""
    d = np.load(os.path.join(os.path.dirname(os.path.abspath(__file__)), "body_base.npz"))
    q = d["points_f" if woman else "points"].astype(float)
    joints = JOINTS_F if woman else JOINTS
    side, x, y, z = np.where(q[:, 0] < 0.0, -1.0, 1.0), np.abs(q[:, 0]), q[:, 1], q[:, 2]
    arm, leg = d["arm"].astype(float), d["leg"].astype(float)
    y = y + 0.020 * smooth(1.28, 1.46, z) * (1.0 - arm)             # the rig's neck stands upright over the trunk
    # a build is stouter about the axis of every limb, which stays where the bone is
    s, e, w = (joints[k] for k in ("shoulder", "elbow", "wrist"))
    axis = arm * np.interp(z, (w[2], e[2], s[2]), (w[0], e[0], s[0])) + leg * (1.0 - arm) * np.interp(z, (joints["ankle"][2], joints["knee"][2], joints["hip"][2]), (joints["ankle"][0], joints["knee"][0], joints["hip"][0]))
    x = axis + (x - axis) * girth
    up = z * SCALE + ground
    ankle = 0.0136
    up = np.where(up > ankle, up * height, ground + (up - ground) * (ankle * height - ground) / (ankle - ground))
    return (np.stack([side * x * SCALE, up, y * girth * SCALE], 1), d["faces"].astype(int),
            {"arm": arm, "leg": leg, "neck": d["neck"].astype(float), "shade": d["shade_f" if woman else "shade"].astype(float)})


class Carry:
    """The way from the man to the woman for anything that is worn, by the skin next to it: a garment cut for him lies on her as
    it lay on him, as loose and in the same folds. The two bodies are one mesh, so the way of every point of the skin is known."""

    def __init__(self, girth, girth_f, height, ground, tree):
        """`tree(points)` gives a function (point, count) -> (indices, distances) of the nearest points."""
        a, _f, layers = fit(girth, height, ground)
        b, _f, _l = fit(girth_f, height, ground, True)
        half = a[:, 0] >= -1e-6                              # one side does for both
        self.at, self.way = a[half], (b - a)[half]
        arm = layers["arm"][half]
        self.sets = [np.where(arm < 0.7)[0], np.where(arm > 0.3)[0]]
        self.trees = [tree(self.at[k]) for k in self.sets]
        top = (layers["neck"][half] > 0.9) & (arm < 0.3)
        self.head = np.array([0.0, *self.way[top][:, 1:].mean(0)])       # the head goes along with the top of the neck

    def skin(self, q, arm, tight):
        """The way of the point q; `arm` is how much of it hangs on the arm, `tight` how closely it follows the skin's relief."""
        side = -1.0 if q[0] < 0.0 else 1.0
        p = np.array([abs(q[0]), q[1], q[2]])
        out = np.zeros(3)
        for which, share in ((0, 1.0 - arm), (1, arm)):
            if share <= 1e-3:
                continue
            index, far = self.trees[which](p, 14 if tight < 0.002 else 56)
            index, far = self.sets[which][np.array(index)], np.array(far)
            wide = max(tight, 0.4 * far.min())
            w = np.exp(-(far ** 2 - far.min() ** 2) / (2.0 * wide * wide))
            out += share * (self.way[index] * w[:, None]).sum(0) / w.sum()
        out[0] *= side * min(1.0, p[0] / 0.004)
        return out


class Skin:
    """The skin of a fitted body as a surface: how far over it a point lies, and which way it faces there."""

    def __init__(self, girth, height, ground, tree, woman=False):
        a, faces, layers = fit(girth, height, ground, woman)
        n = np.zeros_like(a)
        t = a[faces]
        face = np.cross(t[:, 2] - t[:, 0], t[:, 3] - t[:, 1])
        for k in range(4):
            np.add.at(n, faces[:, k], face)
        if (n[:, 0] * a[:, 0] * (layers["arm"] < 0.1)).sum() < 0.0:
            n = -n
        n /= np.linalg.norm(n, axis=1)[:, None] + 1e-15
        half = (a[:, 0] >= -1e-6) & (layers["neck"] < 0.5)
        arm = layers["arm"][half]
        self.at, self.normal = a[half], n[half]
        self.sets = [np.where(arm < 0.7)[0], np.where(arm > 0.3)[0]]
        self.trees = [tree(self.at[k]) for k in self.sets]

    def drawn_in(self, q, on_arm, slack, share):
        """The point q brought nearer to the skin: of what it lies further off than `slack` only `share` is left. What lies
        on something else still does."""
        side = -1.0 if q[0] < 0.0 else 1.0
        p = np.array([abs(q[0]), q[1], q[2]])
        index, far = self.trees[on_arm](p, 40)
        index, far = self.sets[on_arm][np.array(index)], np.array(far)
        w = np.exp(-(far ** 2 - far.min() ** 2) / (2.0 * max(0.0035, 0.4 * far.min()) ** 2))
        w /= w.sum()
        n = (self.normal[index] * w[:, None]).sum(0)
        n /= np.linalg.norm(n) + 1e-15
        off = float((p - (self.at[index] * w[:, None]).sum(0)) @ n)
        if off <= slack:
            return q
        p = p - n * (off - slack) * (1.0 - share)
        return np.array([side * max(p[0], 0.0) if abs(q[0]) > 1e-6 else 0.0, p[1], p[2]])
