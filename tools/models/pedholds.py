#!/usr/bin/env python3
"""How deep the arms of an armed body go into its own trunk, in every armed animation, and the solver of the two-handed
holds (pedpose.py TWO_HAND_*, PISTOL_* and models3d_draw.cpp kTwoHand*, kPistol*).

    python3 tools/models/pedholds.py                 the table: millimetres of the 404 mm body, arm by arm
    python3 tools/models/pedholds.py --solve NAME    a hold again: pistol_aim, pistol_carry, long_aim, long_carry, tube_aim, or all

The trunk is a radius for each height and bearing, taken from the model's own garments, in the chest's frame; the arm is
its own skin. The first quarter of the upper arm is left out: it starts inside the shoulder."""
import argparse
import math
import os
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pedpose as pp  # noqa: E402

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets", "models")
HERO = pp.GILET | 2 | 16 | 32 | 64 | 1024
TRUNK = ("Pelvis", "Spine", "Spine2", "Spine3", "Chest", "Hip.L", "Hip.R", "Thigh.L", "Thigh.R")
YS = np.arange(0.12, 0.345, 0.005)
NA = 48


class Body:
    def __init__(self):
        self.ped = ped = pp.read_ped(os.path.join(ROOT, "peds", "ped_158.glb"), hair=1, outfit=HERO)
        self.names = names = [ped["names"][n] for n in ped["skinjoints"]]
        self.rest = {n: np.linalg.inv(ped["ibm"][j].T) for j, n in enumerate(names)}
        pos = np.concatenate([p[0] for p in ped["prims"]])
        joints = np.concatenate([p[2] for p in ped["prims"]])
        weights = np.concatenate([p[3] for p in ped["prims"]])
        mats = np.concatenate([[p[5]] * len(p[0]) for p in ped["prims"]])
        dom = np.array(names)[joints[np.arange(len(joints)), weights.argmax(1)]]
        trunk = np.isin(dom, TRUNK) & ~np.isin(mats, ["ped_gilet_skin", "ped_pouch", "ped_holster"])
        self.table = self.profile(pos[trunk])
        rng = np.random.default_rng(1)
        self.arms = {}
        for side in "RL":
            parts = []
            for joint in ("UpperArm", "ForeArm", "Hand"):
                q = pos[dom == "%s.%s" % (joint, side)]
                if joint == "UpperArm":
                    q = q[q[:, 1] < 0.298]
                parts.append((names.index("%s.%s" % (joint, side)), q[rng.permutation(len(q))[:160]]))
            self.arms[side] = parts

    @staticmethod
    def profile(q):
        table = np.zeros((len(YS), NA))
        ang = np.arctan2(q[:, 0], q[:, 2])
        rad = np.hypot(q[:, 0], q[:, 2])
        for i, y in enumerate(YS):
            near = abs(q[:, 1] - y) < 0.006
            for a in range(NA):
                d = abs((ang[near] - (a + 0.5) * 2 * math.pi / NA + 3 * math.pi) % (2 * math.pi) - math.pi)
                r = rad[near][d < 0.13]
                table[i, a] = np.percentile(r, 95) if len(r) else 0.0
        return table

    def depth(self, p):
        """How deep points of the chest's rest frame lie in the trunk (negative: outside)."""
        i = np.clip((p[:, 1] - YS[0]) / 0.005, 0, len(YS) - 1.001)
        a = (np.arctan2(p[:, 0], p[:, 2]) / (2 * math.pi) * NA - 0.5) % NA
        i0, a0 = i.astype(int), a.astype(int) % NA
        fi, fa = i - i0, a - np.floor(a)
        t = self.table
        row0 = t[i0, a0] * (1 - fa) + t[i0, (a0 + 1) % NA] * fa
        row1 = t[i0 + 1, a0] * (1 - fa) + t[i0 + 1, (a0 + 1) % NA] * fa
        d = row0 * (1 - fi) + row1 * fi - np.hypot(p[:, 0], p[:, 2])
        return np.where((p[:, 1] < YS[0]) | (p[:, 1] > 0.325), -1.0, d)

    def measure(self, anim, weapon=None, paired=False):
        mats = pp.build_bones(self.ped, anim)
        inv = np.linalg.inv(mats[self.names.index("Chest")])
        out = {}
        for side in "RL":
            q = np.concatenate([(np.c_[v, np.ones(len(v))] @ (inv @ mats[j]).T)[:, :3] for j, v in self.arms[side]])
            out[side] = max(0.0, float(np.percentile(self.depth(q), 98))) * 1000
        if weapon is not None:
            hand = mats[self.names.index("Hand.R")]
            weapon = weapon + np.array([pp.weapon_shift(self.ped), 0.0, 0.0])
            q = (np.c_[weapon, np.ones(len(weapon))] @ (inv @ hand).T)[:, :3]
            out["gun"] = max(0.0, float(np.percentile(self.depth(q), 98))) * 1000
            axis = hand[:3, :3] @ np.array([0.0, -1.0, 0.0])
            top = hand[:3, :3] @ np.array([0.0, 0.0, -1.0])
            out["pitch"] = math.degrees(math.asin(max(-1, min(1, axis[1]))))
            out["yaw"] = math.degrees(math.atan2(-axis[0], -axis[2]))
            out["up"] = top[1]
        return out


_body = None
_guns = {}


def gun_points(model):
    if model not in _guns:
        tris, _n, _c = pp.read_weapon(os.path.join(ROOT, "weapons", "wpn_%d.glb" % model))
        q = tris.reshape(-1, 3)
        _guns[model] = q[np.random.default_rng(1).permutation(len(q))[:400]]
    return _guns[model]


def cases():
    out = []
    for model in (0, 1, 2, 4, 6, 7, 10):
        cls = 2.0 if model in (1, 2, 6) else (4.0 if model == 10 else (3.0 if model == 4 else 1.0))
        for name, amp, run, attack, rest in (("stand rest", 0, 0, 0, 1), ("walk rest", 1, 0, 0, 1), ("run rest", 1, 1, 0, 1),
                                             ("stand carry", 0, 0, 0, 0), ("walk carry", 1, 0, 0, 0), ("run carry", 1, 1, 0, 0),
                                             ("stand aim", 0, 0, 1, 1), ("walk aim", 1, 0, 1, 1), ("run aim", 1, 1, 1, 1),
                                             ("half aim", 1, 0, 0.5, 1)):
            out.append((model, cls, name, amp, run, attack, rest))
    return out


def one(case):
    global _body
    _body = _body or Body()
    model, cls, name, amp, run, attack, rest = case
    worst = []
    for k in range(8 if amp else 1):
        phase = k / 8.0 * 2.0 * math.pi
        worst.append(_body.measure(lambda n: pp.joint_anim(n, phase, amp, run, cls, attack, -1.0, 0.0, 0.0, 0.0, None,
                                                           rest, 0.0, model), gun_points(model)))
    f = lambda k, g: g(w[k] for w in worst)  # noqa: E731
    return (model, name, f("R", max), f("L", max), f("gun", max), f("pitch", min), f("pitch", max), f("yaw", min),
            f("yaw", max), f("up", min))


def table():
    with ProcessPoolExecutor(8) as pool:
        rows = list(pool.map(one, cases(), chunksize=3))
    print("wpn  %-12s %6s %6s %6s   pitch        yaw          up" % ("", "right", "left", "gun"))
    for r in rows:
        print("%3d  %-12s %6.1f %6.1f %6.1f   %4.0f..%-4.0f   %4.0f..%-4.0f   %.2f" % r)
    return rows


# --- the solver -------------------------------------------------------------------------------------------------------
# Of each hold: the shoulders' own turns it is drawn under (the lean of the chest they take out, the run's lowering),
# the barrel's pitch and yaw (yaw above 0 to his right), how far ahead the fist is wanted, and the guns that hang in it.
HOLDS = {
    "pistol_aim": {"turns": (0.11, 0.20), "pitch": 0.0, "yaw": 0.0, "fist": (-0.006, 0.292, -0.105), "guns": (0, 3), "lean": -0.11},
    "pistol_carry": {"turns": (0.0, 0.09, 0.31), "pitch": -38.0, "yaw": 0.0, "fist": (-0.008, 0.238, -0.088), "guns": (0, 3), "lean": 0.0},
    "long_aim": {"turns": (0.11, 0.20), "pitch": 0.0, "yaw": 0.0, "fist": (-0.036, 0.286, -0.072), "guns": (1, 6), "lean": -0.11},
    "tube_aim": {"turns": (0.11, 0.20), "pitch": 0.0, "yaw": 0.0, "fist": (-0.056, 0.304, -0.070), "guns": (2,), "lean": -0.11},
    "long_carry": {"turns": (0.0, 0.09, -0.05), "pitch": -28.0, "yaw": -30.0, "fist": (-0.040, 0.236, -0.070), "guns": (1, 2, 6), "lean": 0.0},
}
# The left palm on the gun, from the holds of the first-person view, which were set by eye there: (hold row right, left).
GRIPS = {"pistol": ((-0.368, 0.283, 0.481, 1.151, -0.134, -0.266), (1.326, -0.102, 0.771, 1.122, 0.023, -0.206)),
         "long": ((-0.216, -0.474, 0.225, 2.675, -1.273, -0.542), (0.865, -1.062, 0.492, 0.766, -0.279, -0.055))}


def chain(body, row, side, turn):
    """The skinning matrices of the upper arm, the forearm and the hand in the chest's rest frame."""
    def at(p):
        m = np.eye(4)
        m[:3, 3] = p
        return m

    p = [body.rest["%s.%s" % (n, side)][:3, 3] for n in ("Shoulder", "UpperArm", "ForeArm", "Hand")]
    g = at(p[0]) @ pp.rot_x(turn) @ at(p[1] - p[0]) @ pp.arm_pose(*row[:3])
    out = [g @ at(-p[1])]
    g = g @ at(p[2] - p[1]) @ pp.rot_x(row[3])
    out.append(g @ at(-p[2]))
    g = g @ at(p[3] - p[2]) @ pp.twist_roll_lean(0.0, row[5], row[4])
    out.append(g @ at(-p[3]))
    return out


def least_squares(cost, x, lo, hi, steps):
    """Levenberg and Marquardt's descent inside bounds: (sum of squares, x)."""
    r, damp = cost(x), 1e-2
    for _ in range(steps):
        jac = np.empty((len(r), len(x)))
        for k in range(len(x)):
            h = 1e-5 if x[k] < hi[k] - 1e-4 else -1e-5
            y = x.copy()
            y[k] += h
            jac[:, k] = (cost(y) - r) / h
        a, g = jac.T @ jac, jac.T @ r
        moved = False
        for _try in range(6):
            y = np.clip(x - np.linalg.solve(a + damp * (np.diag(np.diag(a)) + 1e-6 * np.eye(len(x))), g), lo, hi)
            ry = cost(y)
            if ry @ ry < r @ r:
                moved = (r @ r) - (ry @ ry) > 1e-7
                x, r, damp = y, ry, max(damp * 0.3, 1e-7)
                break
            damp *= 5.0
        if not moved:
            break
    return r @ r, x


def solve(name):
    body = Body()
    spec = HOLDS[name]
    grip = [chain(body, row, side, 0.0)[2] for row, side in zip(GRIPS["pistol" if name.startswith("pistol") else "long"], "RL")]
    relative = np.linalg.inv(grip[0]) @ grip[1]          # the left hand as the gun sees it
    palm = np.array([body.rest["Hand.L"][0, 3] + 0.004, body.rest["Hand.L"][1, 3] - 0.018, 0.0, 1.0])
    support = relative @ palm
    pitch, yaw = math.radians(spec["pitch"]), math.radians(spec["yaw"])
    way = np.array([-math.sin(yaw) * math.cos(pitch), math.sin(pitch), -math.cos(yaw) * math.cos(pitch)])
    way = (pp.rot_x(-spec["lean"])[:3, :3] @ way)        # the chest's own lean comes on top
    lean_up = pp.rot_x(-spec["lean"])[:3, :3] @ np.array([0.0, 1.0, 0.0])
    lean_up = lean_up - way * (lean_up @ way)
    lean_up /= np.linalg.norm(lean_up)
    fist = np.array([body.rest["Hand.R"][0, 3], body.rest["Hand.R"][1, 3] - 0.018, 0.0, 1.0])
    guns = [np.c_[gun_points(g)[::5] + np.array([pp.weapon_shift(body.ped), 0.0, 0.0]), np.ones(80)] for g in spec["guns"]]
    skins = {s: [np.c_[v[::3], np.ones(len(v[::3]))] for _j, v in body.arms[s]] for s in "RL"}
    knots = {s: np.array([body.rest["ForeArm.%s" % s][:3, 3].tolist() + [1.0]]) for s in "RL"}

    def cost(v):
        rows = {"R": v[:6], "L": v[6:]}
        res = []
        for i, turn in enumerate(spec["turns"]):
            m = {s: chain(body, rows[s], s, turn) for s in "RL"}
            for s in "RL":
                for part, (skin, mat) in enumerate(zip(skins[s], m[s])):
                    d = body.depth((skin @ mat.T)[:, :3])
                    res.append(np.maximum(0.0, d + (0.0005 if part == 0 else 0.004)) * 130.0)
            for g in guns:
                res.append(np.maximum(0.0, body.depth((g @ m["R"][2].T)[:, :3]) + 0.002) * 110.0)
            if i:
                continue
            hand = m["R"][2]
            res.append((hand[:3, :3] @ np.array([0.0, -1.0, 0.0]) - way) * 45.0)
            res.append([(1.0 - (hand[:3, :3] @ np.array([0.0, 0.0, -1.0])) @ lean_up) * 16.0])
            res.append(((hand @ support)[:3] - (m["L"][2] @ palm)[:3]) * 900.0)
            res.append(((hand[:3, :3] @ relative[:3, :3]) - m["L"][2][:3, :3]).ravel() * 0.55)
            res.append(((hand @ fist)[:3] - np.array(spec["fist"])) * 45.0)
            for s in "RL":                                # the elbows hang: under the shoulder, not up beside it
                knee = (knots[s] @ m[s][0].T)[0]
                res.append([max(0.0, knee[1] - 0.285) * 90.0])
        res.append(np.array([v[4], v[5], v[10], v[11]]) * 0.22)
        res.append(np.array([v[0], v[6]]) * 0.05)
        return np.concatenate(res)

    lo = np.array([-1.7, -1.2, -0.7, 0.05, -1.1, -1.0] * 2)
    hi = np.array([1.7, 1.2, 1.7, 2.45, 1.1, 1.0] * 2)
    rng = np.random.default_rng(int(os.environ.get("SEED", "3")))
    best = None
    for k in range(24):
        start = np.concatenate(GRIPS["pistol" if name.startswith("pistol") else "long"]) if k == 0 else rng.uniform(lo, hi) * 0.7
        r = least_squares(cost, np.clip(start, lo, hi), lo, hi, 60)
        if best is None or r[0] < best[0]:
            best = r
    v = best[1]
    m = {"R": chain(body, v[:6], "R", spec["turns"][0]), "L": chain(body, v[6:], "L", spec["turns"][0])}
    gap = np.linalg.norm((m["R"][2] @ support)[:3] - (m["L"][2] @ palm)[:3]) * 1000
    text = "%s cost %.3f palm off the gun %.1f mm\n    (%s),\n    (%s)" % (
        name, best[0], gap, ", ".join("%.3f" % x for x in v[:6]), ", ".join("%.3f" % x for x in v[6:]))
    return text


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--solve")
    args = parser.parse_args()
    if args.solve:
        with ProcessPoolExecutor(4) as pool:
            print("\n".join(pool.map(solve, HOLDS if args.solve == "all" else args.solve.split(","))))
    else:
        table()
