"""Spreads the bend of a pedestrian's shoulder over more of the skin.

    python3 tools/models/pedshoulders.py <in.glb> <out.glb> [--report]
    python3 tools/models/pedshoulders.py --peds      # assets/models/peds/ped_*.glb in place

The builder (tools/models/blender/build_ped.py) hands a sleeve over from the trunk to the arm within a hand's breadth. That
is enough for an arm that swings by the side; raised to wave it folded the cloth into itself, a notch on top of the shoulder
and a torn armpit. Here the handing over is evened out along the surface (a step of heat flow over each garment, so the
inner side of an arm and the flank it hangs beside stay apart) and the weights are given out again:

    trunk (1 - t)^2, collar bone 2 t (1 - t), arm t^2

with t going from 0 on the trunk to 1 on the arm. The renderer turns the collar bone's skin half of the arm's way
(models3d_draw.cpp, HalfwayShoulder), so the three make a curve. What is sewn or laid onto a garment goes with the cloth under
it. The shade baked into the armpit of a hanging arm is held off black too: on a raised one it was a dark patch. Nothing else
changes; the gilet has its own armhole (seat_armholes). A file that was done is left alone
(`asset.extras.shoulders`), so this runs after pedslim.py, once.
"""
import argparse
import glob
import json
import os
import struct
import sys

import numpy as np

SPREAD = .0085         # cells: how far the handing over is spread along the surface (the sigma of the heat step)
LAID = .0045           # cells: how near something has to lie to go with the garment under it
WORN = .016            # the same for a vest or a top, which spans the hollows of the body
ALIKE = .45            # and how different its weights may have been
LIT, LIT_LOW = .68, .040   # the least of the baked shade in the armpit, and how far down from the shoulder it is held, cells
FLANK = .014           # cells under the armpit in which the flank lets go of the arm
ARM = ("UpperArm", "ForeArm", "Hand", "Index", "Middle", "Ring", "Little", "Thumb")
COMPONENTS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
TYPES = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}


def pieces(n, edges):
    """The number of its connected piece for each of n points."""
    at = np.arange(n)
    while True:
        low = at.copy()
        np.minimum.at(low, edges[:, 0], at[edges[:, 1]])
        np.minimum.at(low, edges[:, 1], at[edges[:, 0]])
        low = low[low]
        if (low == at).all():
            return at
        at = low


def heat(P, tri, X, sigma):
    """X evened out over the surface: (M + tau K) Y = M X by conjugate gradients, K the cotangent matrix."""
    n = len(P)
    mass, edges, weights = np.zeros(n), [], []
    for k in range(3):
        a, b, c = tri[:, k], tri[:, (k + 1) % 3], tri[:, (k + 2) % 3]
        u, v = P[a] - P[c], P[b] - P[c]
        area2 = np.linalg.norm(np.cross(u, v), axis=1)
        good = area2 > 1e-12
        np.add.at(mass, a, area2 / 6.0)
        edges.append(np.stack([a, b], 1)[good])
        weights.append(np.clip((u * v).sum(1)[good] / area2[good], .02, 20.0) * .5)
    e, w, mass = np.concatenate(edges), np.concatenate(weights) * sigma * sigma * .5, np.maximum(mass, 1e-9)[:, None]

    def apply(y):
        d = (y[e[:, 0]] - y[e[:, 1]]) * w[:, None]
        out = mass * y
        for i in range(y.shape[1]):
            out[:, i] += np.bincount(e[:, 0], d[:, i], n) - np.bincount(e[:, 1], d[:, i], n)
        return out
    diag = mass[:, 0] + np.bincount(e[:, 0], w, n) + np.bincount(e[:, 1], w, n)
    y = X.copy()
    r = mass * X - apply(y)
    z = r / diag[:, None]
    p, rz = z.copy(), (r * z).sum(0)
    for _ in range(400):
        q = apply(p)
        alpha = rz / np.maximum((p * q).sum(0), 1e-30)
        y += alpha * p
        r -= alpha * q
        z = r / diag[:, None]
        new = (r * z).sum(0)
        if new.max() < 1e-16:
            break
        p, rz = z + p * (new / np.maximum(rz, 1e-30)), new
    return y


def off_the_flank(P, tri, t, joint):
    """What is left of the arm's share t at each point: under the armpit the flank is the trunk's alone. Where that begins is
    the height below which the arm and the trunk do not hang together any more."""
    left = np.ones(len(P))
    used = np.unique(tri)
    for depth in np.arange(.014, .046, .002):
        low = tri[(P[tri][:, :, 1] < joint - depth).all(1)]
        if not len(low):
            break
        piece = pieces(len(P), np.concatenate([low[:, :2], low[:, 1:]]))
        below = np.unique(low)
        arm = np.unique(piece[below[t[below] > .995]])
        trunk = np.unique(piece[below[(t[below] < .005)]])
        if len(arm) and len(trunk) and not len(np.intersect1d(arm, trunk)):
            flank = used[np.isin(piece[used], trunk)]
            k = np.clip((P[flank, 1] - (joint - depth - FLANK)) / FLANK, 0.0, 1.0)
            left[flank] = k * k * (3.0 - 2.0 * k)
            break
    return left


def nearest(to, of, chunk=512):
    """(index into `of`, distance) of the nearest point for each of `to`."""
    at, far = np.zeros(len(to), int), np.zeros(len(to))
    for i in range(0, len(to), chunk):
        d = ((to[i:i + chunk, None] - of[None]) ** 2).sum(2)
        at[i:i + chunk] = d.argmin(1)
        far[i:i + chunk] = np.sqrt(d.min(1))
    return at, far


def shoulders(src, dst, report=False):
    data = open(src, "rb").read()
    size = struct.unpack("<I", data[12:16])[0]
    doc = json.loads(data[20:20 + size])
    blob = bytearray(data[20 + size + 8:])
    if doc["asset"].get("extras", {}).get("shoulders"):
        print("%s: done already" % os.path.basename(src))
        return False

    def view(i):
        a = doc["accessors"][i]
        v = doc["bufferViews"][a["bufferView"]]
        c, t = COMPONENTS[a["type"]], np.dtype(TYPES[a["componentType"]])
        return np.ndarray((a["count"], c), t, blob, v.get("byteOffset", 0) + a.get("byteOffset", 0),
                          (v.get("byteStride", 0) or t.itemsize * c, t.itemsize))

    names = [doc["nodes"][k]["name"] for k in doc["skins"][0]["joints"]]
    prims, start = [], 0
    for m in doc["meshes"]:
        for p in m["primitives"]:
            a = p["attributes"]
            prims.append((doc["materials"][p["material"]]["name"], a, start, view(p["indices"]).astype(int).reshape(-1, 3) + start))
            start += len(view(a["POSITION"]))
    P = np.concatenate([view(a["POSITION"]).astype(float) for _n, a, _s, _t in prims])
    W = np.zeros((start, len(names)))
    for _n, a, s, _t in prims:
        joints, w = view(a["JOINTS_0"]).astype(int), view(a["WEIGHTS_0"]).astype(float)
        for k in range(4):
            np.add.at(W, (np.arange(s, s + len(w)), joints[:, k]), w[:, k])
    W /= W.sum(1, keepdims=True)
    label = np.concatenate([[i] * len(view(a["POSITION"])) for i, (_n, a, _s, _t) in enumerate(prims)])
    _, first, weld = np.unique(np.round(P, 5), axis=0, return_index=True, return_inverse=True)
    weld = weld.ravel()
    # the gilet and its skin are left out: where another layer has a point at the same place, that layer's weights are read
    order = np.concatenate([np.arange(s, s + len(view(a["POSITION"]))) for pick in (True, False) for n, a, s, _t in prims if ("gilet" in n) == pick])
    first[weld[order]] = order
    tri = weld[np.concatenate([t for n, _a, _s, t in prims if "gilet" not in n])]
    tri = tri[(tri[:, 0] != tri[:, 1]) & (tri[:, 1] != tri[:, 2]) & (tri[:, 2] != tri[:, 0])]
    P, W, label = P[first], W[first], label[first]
    gilet = np.array(["gilet" in n for n, _a, _s, _t in prims])[label]
    piece = pieces(len(P), np.concatenate([tri[:, :2], tri[:, 1:]]))
    new, done = W.copy(), np.zeros(len(P), bool)
    joints = {n: -view(doc["skins"][0]["inverseBindMatrices"])[k, 12:15] for k, n in enumerate(names)}
    lit = np.zeros(len(P))                  # how far the shade is held, 0..1
    for side in (".L", ".R"):
        arm = np.array([n.endswith(side) and n.startswith(ARM) for n in names])
        collar = names.index("Shoulder" + side)
        chest = names.index("Chest")
        t = W[:, arm].sum(1) + .5 * W[:, collar]
        for k in np.unique(piece[(t > .05) & (t < .95)]):
            own = np.where(piece == k)[0]
            if len(own) < 150 or t[own].max() < .995 or t[own].min() > .1:
                continue
            part = tri[piece[tri[:, 0]] == k]
            was = t[own] * off_the_flank(P, part, t, joints["UpperArm" + side][1])[own]
            at = np.full(len(P), -1)
            at[own] = np.arange(len(own))
            to = np.clip(heat(P[own], at[part], was[:, None], SPREAD)[:, 0], 0.0, 1.0)
            to = np.clip((to - .004) / .992, 0.0, 1.0)
            move = np.abs(to - t[own]) > 1e-4
            move |= (to > 0.0) & (np.linalg.norm(P[own] - joints["UpperArm" + side], axis=1) < LIT_LOW)
            own, to = own[move], to[move]
            limb = W[own] * arm
            limb[:, names.index("UpperArm" + side)] += 1e-4
            rest = W[own] * ~arm
            rest[:, collar] = 0.0
            rest[:, chest] += 1e-4
            out = limb / limb.sum(1, keepdims=True) * (to ** 2)[:, None] + rest / rest.sum(1, keepdims=True) * ((1.0 - to) ** 2)[:, None]
            out[:, collar] += 2.0 * to * (1.0 - to)
            # down the inner side of the arm and of the flank beside it, and not in front or behind
            near = np.linalg.norm(P[own] - joints["UpperArm" + side], axis=1)
            lit[own] = np.clip(to / .25, 0.0, 1.0) * np.clip((LIT_LOW - near) / (LIT_LOW * .35), 0.0, 1.0)
            new[own] = out
            done[own] = True
            if report:
                print("  %s %-34s %5d points, by %.2f at most" % (side[1], ", ".join(sorted({prims[i][0][4:] for i in label[own]}))[:34],
                                                                  len(own), np.abs(new[own] - W[own]).sum(1).max() / 2))
    # what is sewn or laid onto the cloth
    cloth = np.where(done)[0]
    loose = np.where(~done & ~gilet & (np.abs(P[:, 0]) < np.abs(P[cloth, 0]).max() + .01) & (P[:, 1] > P[cloth, 1].min()) & (P[:, 1] < P[cloth, 1].max() + .01))[0]
    # (not the neck, the hair and the beards, which hang from the head)
    loose = loose[W[loose][:, [i for i, n in enumerate(names) if n.startswith(("Head", "Neck"))]].sum(1) < .01]
    share_of = W[:, [i for i, n in enumerate(names) if n.startswith(ARM)]].sum(1)
    # A vest or a top never was the arm's, whatever part of an arm hangs beside it: it goes with the trunk's cloth, and all the way.
    most = np.zeros(len(P))
    np.maximum.at(most, piece, share_of)
    big = np.bincount(piece, minlength=len(P))[piece[loose]] >= 150
    worn = big & (most[piece[loose]] < .995) & np.array([n.startswith(("ped_vest", "ped_mannequin_brief")) for n, _a, _s, _t in prims])[label[loose]]
    hit, far = nearest(P[loose], P[cloth])
    trunk = cloth[new[cloth][:, [i for i, n in enumerate(names) if n.startswith(ARM)]].sum(1) < .4]
    under = cloth[hit]
    body = np.array(["mannequin" in n for n, _a, _s, _t in prims])[label]
    for bare in (True, False):              # the undressed look's top lies on the body, a vest on the clothes
        mine, on = worn & (body[loose] == bare), trunk[body[trunk] == bare]
        if mine.any():
            at, far[mine] = nearest(P[loose[mine]], P[on])
            under[mine] = on[at]
    far = np.where(worn, far * LAID / WORN, far)
    with_it = (far < LAID) & (worn | (np.abs(W[loose] - W[under]).sum(1) < ALIKE))
    share = np.clip((LAID - far) / (LAID * .4), 0.0, 1.0)[:, None]
    moved = loose[with_it]
    whole = worn[with_it][:, None]
    new[moved] = W[moved] + (new[under[with_it]] - np.where(whole, W[moved], W[under[with_it]])) * share[with_it]
    new = np.maximum(new, 0.0)
    lit[moved] = lit[under[with_it]]
    done[moved] = True
    # back into the file, four bones a vertex
    for n, a, s, _t in prims:
        if "gilet" in n:
            continue
        bones, w = view(a["JOINTS_0"]), view(a["WEIGHTS_0"])
        mine = weld[s:s + len(w)]
        for i in np.where(done[mine])[0]:
            row = new[mine[i]]
            top = np.argsort(-row)[:4]
            bones[i], w[i] = np.where(row[top] > 0.0, top, 0), row[top] / row[top].sum() * (1.0 if w.dtype.kind == "f" else np.iinfo(w.dtype).max)
        if "COLOR_0" in a:
            shade = view(a["COLOR_0"])
            least = LIT * (1.0 if shade.dtype.kind == "f" else np.iinfo(shade.dtype).max)
            shade[:, :3] = shade[:, :3] + np.maximum(least - shade[:, :3].astype(float), 0.0) * lit[mine][:, None]
    doc["asset"].setdefault("extras", {})["shoulders"] = 1
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    with open(dst, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 12 + 8 + len(text) + 8 + len(blob)))
        f.write(struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(blob), b"BIN\0") + blob)
    print("%s: %d points of %d, %d of them laid on" % (os.path.basename(src), done.sum(), len(P), len(moved)))
    return True


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("files", nargs="*")
    ap.add_argument("--peds", action="store_true", help="assets/models/peds/ped_*.glb, in place")
    ap.add_argument("--report", action="store_true")
    a = ap.parse_args()
    if a.peds:
        root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
        for path in sorted(glob.glob(os.path.join(root, "assets", "models", "peds", "ped_*.glb"))):
            shoulders(path, path, a.report)
    elif len(a.files) == 2:
        shoulders(a.files[0], a.files[1], a.report)
    else:
        ap.error("give <in.glb> <out.glb>, or --peds")


if __name__ == "__main__":
    sys.exit(main())
