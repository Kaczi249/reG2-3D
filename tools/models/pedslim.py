"""Takes out of a skinned model the triangles nobody can see the lack of.

    python3 tools/models/pedslim.py <in.glb> <out.glb> [--tol 0.00012] [--report]
    python3 tools/models/pedslim.py --peds           # assets/models/peds/ped_*.glb in place

The pedestrian builder (tools/models/blender/build_ped.py) lofts every garment with the same fine rings on a flat
back as round a collar: 280 000 triangles a file, most of them under a square millimetre on screen at arm's length.
This is carsmith/slim.py's way for a finished .glb: a vertex is pulled onto a neighbour when

  - the surface stays where it was (TOL, model units: 0.00012 is half a millimetre of a 1.75 m body),
  - the shading stays (TURN between the two vertex normals, FACET between a face and the one that replaces it),
  - and everything the vertex carries is what its faces would have interpolated there anyway: the uv, the skin weights
    and the baked shade must be linear across the faces round it. So a seam of the uv, the band where two bones blend
    and a painted fold all keep their vertices, and a limb bends where it bent.

Borders of a piece and doubled vertices (creases, colour borders) stay to the point. The result is a subset of the
original vertices, so no attribute is invented. Joints, inverse bind matrices, materials and everything else in the
file are copied as they are.

That pass finds little (a garment is curved everywhere: about a seventh of the triangles), so every piece also gets
a second, coarser list of triangles over the SAME vertices: the primitive's `extras.far` names its index accessor.
It moves the surface by up to FAR x TOL (7 mm of a body), which is under a pixel from FAR_FROM metres on, and the
game draws it from there (models3d_draw.cpp, REG2_3D_PEDLOD). A viewer that knows nothing of `far` shows the fine
model.
"""
import argparse
import glob
import json
import os
import struct
import sys

import numpy as np

TOL = .00012
TURN = 7.0
FACET = 16.0
SHARP = .05
# How far off the linear prediction a carried value may be: uv (tiles), a skin weight, a colour channel.
UV_TOL, WEIGHT_TOL, SHADE_TOL = .004, .02, .03
# The far list: TOL x, TURN, FACET, and how much looser the carried values are held.
FAR, FAR_TURN, FAR_FACET, FAR_CARRIED = 8.0, 25.0, 45.0, 7.5
FAR_WORTH = .8  # not written when it saves less than a fifth

# name part -> (TOL x, TURN, FACET): the face and the hands are looked at closely; cloth is soft and matt.
CLASSES = (
    (("skin_f", "lip", "brow", "eye", "iris", "pupil", "seam"), (0.6, 5.0, 12.0)),
    (("skin", "gloves", "mannequin"), (1.0, 7.0, 16.0)),
    (("hair", "beard"), (2.0, 12.0, 24.0)),
    (("",), (1.6, 9.0, 20.0)),
)
COMPONENTS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
TYPES = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}


def limits(name):
    return next(v for keys, v in CLASSES if any(k in name for k in keys))


def _face(p, t):
    g = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])
    a = np.linalg.norm(g, axis=1)
    return g / np.maximum(a, 1e-15)[:, None], a


def _thin(p, t, a):
    e = np.stack([np.linalg.norm(p[t[:, k]] - p[t[:, k - 1]], axis=1) for k in range(3)]).max(0)
    return a / np.maximum(e * e, 1e-15)


def _link(t, N, v, w):
    """True where v and w have exactly two neighbours in common."""
    a, b = t[:, [0, 1, 2]].ravel(), t[:, [1, 2, 0]].ravel()
    near = np.unique(np.concatenate([a * N + b, b * N + a]))
    s = np.append(np.searchsorted(near, np.arange(N) * N), len(near))
    deg = s[v + 1] - s[v]
    row = np.repeat(np.arange(len(v)), deg)
    x = near[np.arange(deg.sum()) - np.repeat(np.cumsum(deg) - deg, deg) + np.repeat(s[v], deg)] % N
    q = w[row] * N + x
    i = np.minimum(np.searchsorted(near, q), len(near) - 1)
    return np.bincount(row, near[i] == q, len(v)) == 2


def reduce(P, Q, X, t, tol, turn, facet, passes=24):
    """P positions, Q normals, X the carried values scaled so that 1 is their tolerance, t triangles (indices).

    Returns the triangles left, as indices into the same vertices.
    """
    N = len(P)
    turn, facet = np.cos(np.radians(turn)), np.cos(np.radians(facet))
    t = t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])]
    _, spot, times = np.unique(np.round(P * 2e6).astype(np.int64), axis=0, return_inverse=True, return_counts=True)
    fixed = times[spot.ravel()] > 1
    for _ in range(passes):
        if not len(t):
            break
        a, b = t[:, [0, 1, 2]].ravel(), t[:, [1, 2, 0]].ravel()
        lo, hi = np.minimum(a, b), np.maximum(a, b)
        edge, uses = np.unique(lo * N + hi, return_counts=True)
        lock = fixed.copy()
        rim = edge[uses != 2]
        lock[rim // N] = lock[rim % N] = True
        fn, fa = _face(P, t)
        # What a face interpolates: X at a point d from its first corner is dX1 (a1.d) + dX2 (a2.d).
        e1, e2 = P[t[:, 1]] - P[t[:, 0]], P[t[:, 2]] - P[t[:, 0]]
        g11, g12, g22 = (e1 * e1).sum(1), (e1 * e2).sum(1), (e2 * e2).sum(1)
        det = np.maximum(g11 * g22 - g12 * g12, 1e-30)
        a1 = (g22[:, None] * e1 - g12[:, None] * e2) / det[:, None]
        a2 = (g11[:, None] * e2 - g12[:, None] * e1) / det[:, None]
        dx1, dx2 = X[t[:, 1]] - X[t[:, 0]], X[t[:, 2]] - X[t[:, 0]]
        e = edge[uses == 2]
        v, w = np.concatenate([e // N, e % N]), np.concatenate([e % N, e // N])
        ok = ~lock[v] & (np.einsum('ij,ij->i', Q[v], Q[w]) > turn)
        v, w = v[ok], w[ok]
        if not len(v):
            break
        corner = t.ravel()
        order = np.argsort(corner, kind="stable")
        start = np.searchsorted(corner[order], np.arange(N + 1))
        deg = start[v + 1] - start[v]
        row = np.repeat(np.arange(len(v)), deg)
        at = np.arange(deg.sum()) - np.repeat(np.cumsum(deg) - deg, deg) + np.repeat(start[v], deg)
        f = order[at] // 3
        tri = t[f]
        step = P[w[row]] - P[v[row]]
        off = np.abs(np.einsum('ij,ij->i', step, fn[f]))
        stays = (tri != w[row][:, None]).all(1)
        new = np.where(tri == v[row][:, None], w[row][:, None], tri)
        nn, na = _face(P, new)
        back = np.abs(np.einsum('ij,ij->i', -step, nn))
        # The neighbour's values against what this face would give there.
        guess = dx1[f] * np.einsum('ij,ij->i', a1[f], step)[:, None] + dx2[f] * np.einsum('ij,ij->i', a2[f], step)[:, None]
        carried = np.abs(guess - (X[w[row]] - X[v[row]])).max(1) if X.shape[1] else np.zeros(len(row))
        bad = (off > tol) | (carried > 1.0) | (stays & ((np.einsum('ij,ij->i', nn, fn[f]) < facet) | (back > 2 * tol)
                                                        | (_thin(P, new, na) < np.minimum(SHARP, .8 * _thin(P, tri, fa[f])))))
        cost = np.zeros(len(v))
        np.maximum.at(cost, row, off)
        good = np.bincount(row, bad, len(v)) == 0
        good &= np.bincount(row, ~stays, len(v)) == 2
        cost += np.linalg.norm(P[v] - P[w], axis=1) * 1e-4
        r = np.where(good)[0]
        if len(r):
            r = r[_link(t, N, v[r], w[r])]
        if not len(r):
            break
        rank = np.empty(len(r))
        rank[np.lexsort((w[r], v[r], cost[r]))] = np.arange(len(r))
        best = np.full(len(t), np.inf)
        full = np.full(len(v), np.inf)
        full[r] = rank
        np.minimum.at(best, f, full[row])
        wins = np.ones(len(v), bool)
        np.logical_and.at(wins, row, best[f] == full[row])
        win = np.where(wins & np.isfinite(full))[0]
        to = np.arange(N)
        to[v[win]] = w[win]
        wait = to[to[v[win]]] != to[v[win]]
        to[v[win][wait]] = v[win][wait]
        t = to[t]
        t = t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])]
    return t


class Glb(object):
    def __init__(self, path):
        data = open(path, "rb").read()
        if data[:4] != b"glTF":
            raise SystemExit("%s: not a .glb" % path)
        size = struct.unpack("<I", data[12:16])[0]
        self.json = json.loads(data[20:20 + size])
        self.bin = data[20 + size + 8:]

    def read(self, index):
        a = self.json["accessors"][index]
        if "sparse" in a:
            raise SystemExit("sparse accessors are not handled")
        view = self.json["bufferViews"][a["bufferView"]]
        kind, n = np.dtype(TYPES[a["componentType"]]), COMPONENTS[a["type"]]
        at = view.get("byteOffset", 0) + a.get("byteOffset", 0)
        stride = view.get("byteStride", 0)
        if stride and stride != kind.itemsize * n:
            raw = np.frombuffer(self.bin, np.uint8, stride * a["count"], at).reshape(a["count"], stride)
            return raw[:, :kind.itemsize * n].copy().view(kind).reshape(a["count"], n)
        return np.frombuffer(self.bin, kind, a["count"] * n, at).reshape(a["count"], n)


def slim(src, dst, scale=1.0, report=False):
    g = Glb(src)
    j = g.json
    out, views = bytearray(), []

    def put(array, target=None):
        while len(out) % 4:
            out.append(0)
        view = {"buffer": 0, "byteOffset": len(out), "byteLength": array.nbytes}
        if target:
            view["target"] = target
        out.extend(array.tobytes())
        views.append(view)
        return len(views) - 1

    # Everything that is not a primitive's own (inverse bind matrices, animation tracks) is copied as it is.
    own = set()
    for mesh in j["meshes"]:
        for prim in mesh["primitives"]:
            if "targets" in prim:
                raise SystemExit("morph targets are not handled")
            own.update(prim["attributes"].values())
            own.add(prim["indices"])
            if "far" in prim.get("extras", {}):
                own.add(prim["extras"].pop("far"))  # of an earlier run: made again below
                if not prim["extras"]:
                    del prim["extras"]
    accessors = []
    moved = {}
    for i, a in enumerate(j["accessors"]):
        if i in own:
            continue
        b = dict(a)
        b["bufferView"] = put(np.ascontiguousarray(g.read(i)))
        b.pop("byteOffset", None)
        moved[i] = len(accessors)
        accessors.append(b)

    before = after = far = 0
    rows = []
    for mesh in j["meshes"]:
        for prim in mesh["primitives"]:
            name = j["materials"][prim["material"]].get("name", "") if "material" in prim else ""
            attrs = {k: g.read(v) for k, v in prim["attributes"].items()}
            t = g.read(prim["indices"]).reshape(-1, 3).astype(np.int64)
            P = attrs["POSITION"].astype(np.float64)
            Q = attrs["NORMAL"].astype(np.float64) if "NORMAL" in attrs else np.zeros_like(P)
            carried = []
            if "TEXCOORD_0" in attrs:
                carried.append(attrs["TEXCOORD_0"].astype(np.float64) / UV_TOL)
            if "JOINTS_0" in attrs and "WEIGHTS_0" in attrs:
                joints, weights = attrs["JOINTS_0"].astype(np.int64), attrs["WEIGHTS_0"].astype(np.float64)
                if attrs["WEIGHTS_0"].dtype != np.float32:
                    weights /= np.iinfo(attrs["WEIGHTS_0"].dtype).max
                used = np.unique(joints[weights > 0])
                dense = np.zeros((len(P), len(used)))
                col = np.searchsorted(used, joints)
                for k in range(joints.shape[1]):
                    hit = weights[:, k] > 0
                    np.add.at(dense, (np.where(hit)[0], col[hit, k]), weights[hit, k])
                carried.append(dense / WEIGHT_TOL)
            if "COLOR_0" in attrs:
                shade = attrs["COLOR_0"].astype(np.float64)
                if attrs["COLOR_0"].dtype != np.float32:
                    shade /= np.iinfo(attrs["COLOR_0"].dtype).max
                carried.append(shade / SHADE_TOL)
            X = np.concatenate(carried, 1) if carried else np.zeros((len(P), 0))
            k, turn, facet = limits(name)
            left = reduce(P, Q, X, t, TOL * k * scale, turn, facet)
            keep, index = np.unique(left, return_inverse=True)
            coarse = reduce(P, Q, X / FAR_CARRIED, left, TOL * FAR * scale, FAR_TURN, FAR_FACET)
            if len(coarse) > FAR_WORTH * len(left):
                coarse = None
            before, after = before + len(t), after + len(left)
            far += len(left) if coarse is None else len(coarse)
            rows.append((len(t), len(left), len(left) if coarse is None else len(coarse), name))
            new = {}
            for key, values in attrs.items():
                src_acc = j["accessors"][prim["attributes"][key]]
                a = {k2: src_acc[k2] for k2 in ("componentType", "type", "normalized") if k2 in src_acc}
                part = np.ascontiguousarray(values[keep])
                a["count"] = len(part)
                a["bufferView"] = put(part, 34962)
                if key == "POSITION":
                    a["min"], a["max"] = part.min(0).tolist(), part.max(0).tolist()
                accessors.append(a)
                new[key] = len(accessors) - 1
            wide = len(keep) > 65535
            idx = index.reshape(-1).astype(np.uint32 if wide else np.uint16)
            accessors.append({"componentType": 5125 if wide else 5123, "type": "SCALAR", "count": len(idx),
                              "bufferView": put(idx, 34963)})
            prim["attributes"] = new
            prim["indices"] = len(accessors) - 1
            if coarse is not None:
                idx = np.searchsorted(keep, coarse).reshape(-1).astype(np.uint32 if wide else np.uint16)
                accessors.append({"componentType": 5125 if wide else 5123, "type": "SCALAR", "count": len(idx),
                                  "bufferView": put(idx, 34963)})
                prim.setdefault("extras", {})["far"] = len(accessors) - 1

    def remap(node, key):
        if key in node:
            node[key] = moved[node[key]]
    for skin in j.get("skins", []):
        remap(skin, "inverseBindMatrices")
    for anim in j.get("animations", []):
        for sampler in anim["samplers"]:
            remap(sampler, "input")
            remap(sampler, "output")
    if j.get("images"):
        for image in j["images"]:
            if "bufferView" in image:
                raise SystemExit("embedded images are not handled")
    j["accessors"], j["bufferViews"] = accessors, views
    while len(out) % 4:
        out.append(0)
    j["buffers"] = [{"byteLength": len(out)}]
    text = json.dumps(j, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    with open(dst, "wb") as fh:
        fh.write(b"glTF" + struct.pack("<II", 2, 12 + 8 + len(text) + 8 + len(out)))
        fh.write(struct.pack("<I", len(text)) + b"JSON" + text)
        fh.write(struct.pack("<I", len(out)) + b"BIN\0" + bytes(out))
    if report:
        for was, now, away, name in sorted(rows, reverse=True):
            print("  %6d -> %6d  %3d%%   far %6d  %3d%%  %s" % (was, now, 100 * now // max(was, 1), away,
                                                              100 * away // max(was, 1), name))
    print("%s: %d -> %d triangles (%d%%), far %d (%d%%), %d KiB" % (
        os.path.basename(dst), before, after, 100 * after // max(before, 1), far, 100 * far // max(before, 1),
        os.path.getsize(dst) // 1024))
    return before, after


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("files", nargs="*")
    ap.add_argument("--peds", action="store_true", help="assets/models/peds/ped_*.glb, in place")
    ap.add_argument("--tol", type=float, default=TOL, help="how far the surface may move, model units")
    ap.add_argument("--report", action="store_true")
    a = ap.parse_args()
    scale = a.tol / TOL
    if a.peds:
        root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
        for path in sorted(glob.glob(os.path.join(root, "assets", "models", "peds", "ped_*.glb"))):
            slim(path, path, scale, a.report)
    elif len(a.files) == 2:
        slim(a.files[0], a.files[1], scale, a.report)
    else:
        ap.error("give <in.glb> <out.glb>, or --peds")


if __name__ == "__main__":
    sys.exit(main())
