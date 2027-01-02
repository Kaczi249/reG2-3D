"""Geometry kernel of carsmith: the mesh collector, the .glb writer, the trimmed surface and the sweeps.

Everything is in the game's model space: +x the car's right, +y up, -z the nose, 1.0 = one cell (64 sprite pixels).

The one idea the generator rests on: a body is ONE smooth grid surface, and everything that is cut into it - windows,
doors, wheel arches, lamps - is a signed distance field evaluated on that surface (`Surface.trim`). The cut pieces keep
the normals of the uncut surface, so a cut never shows as a dent, and every cut hands back its outline, which the
frames, gaskets, door gaps and arch lips are swept along.
"""
import json
import struct

import os

import numpy as np

EPS = 1e-9


def unit(v):
    v = np.asarray(v, float)
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), EPS)


def smoothstep(a, b, x):
    t = np.clip((np.asarray(x, float) - a) / (b - a if b != a else EPS), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def pchip(xs, ys, x):
    """Monotone cubic through the knots: no overshoot, so a profile never bulges where nobody asked it to."""
    xs, ys, x = np.asarray(xs, float), np.asarray(ys, float), np.asarray(x, float)
    h = np.diff(xs)
    d = np.diff(ys) / h
    m = np.zeros_like(ys)
    if len(xs) == 2:
        return np.interp(x, xs, ys)
    for i in range(1, len(xs) - 1):
        if d[i - 1] * d[i] > 0:
            w1, w2 = 2 * h[i] + h[i - 1], h[i] + 2 * h[i - 1]
            m[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i])

    def end(h0, h1, d0, d1):
        v = ((2 * h0 + h1) * d0 - h0 * d1) / (h0 + h1)
        if v * d0 <= 0:
            return 0.0
        return 3 * d0 if d0 * d1 <= 0 and abs(v) > 3 * abs(d0) else v
    m[0], m[-1] = end(h[0], h[1], d[0], d[1]), end(h[-1], h[-2], d[-1], d[-2])
    x = np.clip(x, xs[0], xs[-1])
    i = np.clip(np.searchsorted(xs, x) - 1, 0, len(h) - 1)
    t = (x - xs[i]) / h[i]
    t2, t3 = t * t, t * t * t
    return ((2 * t3 - 3 * t2 + 1) * ys[i] + (t3 - 2 * t2 + t) * h[i] * m[i]
            + (3 * t2 - 2 * t3) * ys[i + 1] + (t3 - t2) * h[i] * m[i + 1])


def smin(k, *fs):
    """Intersection of half spaces (all > 0 inside) with its corners rounded to about radius k."""
    out = fs[0]
    for f in fs[1:]:
        h = np.maximum(k - np.abs(out - f), 0.0) / max(k, EPS)
        out = np.minimum(out, f) - h * h * k * 0.25
    return out


def rmin(r, *fs):
    """Intersection of half planes with true round corners of radius r: a proper distance, so offsets stay even."""
    f = np.minimum.reduce(fs)
    q = np.sqrt(sum(np.maximum(r - g, 0) ** 2 for g in fs))
    return np.where(q > 0, r - q, f)


# ---------------------------------------------------------------- the mesh

class Mesh(object):
    """Triangles per material with their own normals and uvs; `uv=None` is "no sheet, use the material colour"."""

    def __init__(self):
        self.rigid = []     # lists of (material, chunk): the parts the presses move whole (press_points)
        self.shy = []       # (material, chunk) of the pieces footprint.fit keeps a hair behind the sprite's ends
        self.parts = {}
        self.extras = {}
        self.tints = {}     # material -> its own colour, where the name alone does not say it (interior.py)
        self.anchors = {}   # name -> (k, 3) points that go where the metal goes: the cockpit (car.py cabin)
        self.about = {}     # what else the model says of its cockpit (written beside the points)

    def tris(self, mat, pos, nrm, uv=None):
        pos = np.asarray(pos, float).reshape(-1, 3)
        nrm = np.asarray(nrm, float).reshape(-1, 3)
        if not len(pos):
            return
        uv = np.full((len(pos), 2), -1.0) if uv is None else np.asarray(uv, float).reshape(-1, 2)
        t = pos.reshape(-1, 3, 3)
        g = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
        keep = np.linalg.norm(g, axis=1) > 2e-9
        # The winding follows the normals the caller gave: a part is described by where it faces.
        flip = np.einsum('ij,ij->i', g, nrm.reshape(-1, 3, 3).sum(1)) < 0
        order = np.tile(np.array([0, 1, 2]), (len(t), 1))
        order[flip] = (0, 2, 1)
        idx = (np.arange(len(t))[:, None] * 3 + order)[keep].ravel()
        self.parts.setdefault(mat, []).append((pos[idx], unit(nrm[idx]), uv[idx]))

    def poly(self, mat, pts, nrm, uv=None):
        n = len(pts)
        pts = np.asarray(pts, float)
        nrm = np.broadcast_to(np.asarray(nrm, float), (n, 3))
        idx = np.array([(0, i, i + 1) for i in range(1, n - 1)]).ravel()
        self.tris(mat, pts[idx], nrm[idx], None if uv is None else np.asarray(uv)[idx])

    def grid(self, mat, pts, nrm=None, uv=None, close_u=False, close_v=False, flip=False, crease=()):
        """A (n, m, 3) lattice as quads; smooth normals from the lattice unless given. `crease` = hard columns (v)."""
        p = np.asarray(pts, float)
        if close_u:
            p = np.concatenate([p, p[:1]], 0)
        if close_v:
            p = np.concatenate([p, p[:, :1]], 1)
        c = [p[:-1, :-1], p[1:, :-1], p[1:, 1:], p[:-1, 1:]]
        if nrm is None:
            corner = grid_normals(p, close_u, close_v, crease_v=crease)
            if flip:
                corner = -corner
            nn = [corner[:-1, :-1, 1, 1], corner[1:, :-1, 0, 1], corner[1:, 1:, 0, 0], corner[:-1, 1:, 1, 0]]
        else:
            q = np.asarray(nrm, float)
            nn = [q[:-1, :-1], q[1:, :-1], q[1:, 1:], q[:-1, 1:]]
        order = [0, 1, 2, 0, 2, 3]
        pp = np.stack([c[k] for k in order], 2).reshape(-1, 3)
        qq = np.stack([nn[k] for k in order], 2).reshape(-1, 3)
        uu = None
        if uv is not None:
            t = np.asarray(uv, float)
            cc = [t[:-1, :-1], t[1:, :-1], t[1:, 1:], t[:-1, 1:]]
            uu = np.stack([cc[k] for k in order], 2).reshape(-1, 2)
        self.tris(mat, pp, qq, uu)

    def count(self):
        return sum(len(p[0]) for v in self.parts.values() for p in v) // 3

    def bounds(self):
        a = np.concatenate([p[0] for v in self.parts.values() for p in v])
        return a.min(0), a.max(0)

    def whole(self, before):
        """The pieces added since `before` (a copy of the chunk counts) are one part that moves without bending."""
        self.rigid.append([(name, k) for name, v in self.parts.items() for k in range(before.get(name, 0), len(v))])

    def counts(self):
        return {name: len(v) for name, v in self.parts.items()}

    def held(self):
        return {key for part in self.rigid for key in part}

    def press_points(self, fn):
        """map_points for the presses: a headlamp in the squeezed zone goes along with the place it stands on, whole. Bent
        point by point its glass and rim were dented like tin."""
        old = {}
        for part in self.rigid:
            own = [(name, k) for name, k in part if k < len(self.parts.get(name, ()))]
            if own:
                p = np.concatenate([self.parts[name][k][0] for name, k in own])
                c = ((p.min(0) + p.max(0)) / 2)[None]
                d = fn(c.copy()) - c
                old.update({key: self.parts[key[0]][key[1]][0] + d for key in own})
        self.map_points(fn)
        for (name, k), p in old.items():
            self.parts[name][k] = (p,) + tuple(self.parts[name][k][1:])

    def map_points(self, fn):
        """Moves the points and keeps the normals, on purpose: the presses (footprint.fit, belly.ease) shift a flank by
        a pixel at most, and with the unpressed sheet's normals the light still falls as on the smooth drawing. Turned
        with the map (n' = cof(J) n, tried 2026-12-29) every shallow hollow beside a door showed (Big Bug, pickup)."""
        for v in self.parts.values():
            for i, (p, n, u) in enumerate(v):
                v[i] = (fn(p), n, u)
        for k, p in self.anchors.items():
            self.anchors[k] = fn(p)

    def write(self, path, colours, order, dents=None, hit=None):
        """One node, one mesh, one primitive per material - the contract of port/3D/models3d.cpp.

        `dents(points)` -> the damage attributes (damage.py); `hit` -> a preview with that damage done."""
        blob, views, accs, prims, mats = bytearray(), [], [], [], []

        def put(arr, kind, comp, target, bounds=False):
            while len(blob) % 4:
                blob.append(0)
            views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": arr.nbytes, "target": target})
            blob.extend(arr.tobytes())
            a = {"bufferView": len(views) - 1, "componentType": comp, "count": len(arr), "type": kind}
            if bounds:
                a["min"], a["max"] = [float(x) for x in arr.min(0)], [float(x) for x in arr.max(0)]
            accs.append(a)
            return len(accs) - 1

        total_v = 0
        for name in sorted(self.parts, key=lambda n: (order.index(n) if n in order else 999, n)):
            p = np.concatenate([q[0] for q in self.parts[name]])
            n = np.concatenate([q[1] for q in self.parts[name]])
            u = np.concatenate([q[2] for q in self.parts[name]])
            key = np.concatenate([np.round(p * 2e5), np.round(n * 200), np.round(u * 4e4)], 1).astype(np.int64)
            _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
            rank = np.argsort(np.argsort(first))     # keep first-seen order: the file stays deterministic and local
            first = np.sort(first)
            tri = rank[inv.ravel()].reshape(-1, 3)
            tri = tri[(tri[:, 0] != tri[:, 1]) & (tri[:, 1] != tri[:, 2]) & (tri[:, 0] != tri[:, 2])]
            # A box pressed flat against its neighbour has two faces on the same three corners: they would z-fight.
            corner = np.sort(np.unique(np.round(p[first] * 1e4).astype(np.int64), axis=0, return_inverse=True)[1]
                             .ravel()[tri], 1)
            tri = tri[np.sort(np.unique(corner, axis=0, return_index=True)[1])]
            used, tri = np.unique(tri, return_inverse=True)
            first, tri = first[used], tri.reshape(-1, 3)
            total_v += len(first)
            rgb = self.tints.get(name) or colours(name)
            metal = 0.9 if ("chrome" in name or name == "car_rim") else 0.0
            rough = 0.15 if ("glass" in name or "chrome" in name) else 0.35 if "paint" in name else 0.6
            m = {"name": name, "doubleSided": True,
                 "pbrMetallicRoughness": {"baseColorFactor": list(rgb) + [1.0], "metallicFactor": metal,
                                          "roughnessFactor": rough}}
            if name in self.extras:
                m["extras"] = self.extras[name]
            mats.append(m)
            extra = {}
            marks = dents(p[first]) if dents else None
            if marks and hit:
                p, extra = p.copy(), {"COLOR_0": None}
                p[first], tone, deep = hit(name, *marks, p[first])
                t = p[first][tri]
                g = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
                s = np.zeros((len(first), 3))
                for k in range(3):
                    np.add.at(s, tri[:, k], g)
                n = n.copy()
                n[first] = unit(np.where(deep[:, None] > .02, s, n[first]))
                extra["COLOR_0"] = put(np.repeat(tone[:, None], 3, 1).astype('<f4'), "VEC3", 5126, 34962)
            elif marks:
                extra = {"JOINTS_0": put(marks[0], "VEC4", 5123, 34962), "WEIGHTS_0": put(marks[1], "VEC4", 5121, 34962)}
                accs[-1]["normalized"] = True
            attrs = {"POSITION": put(p[first].astype('<f4'), "VEC3", 5126, 34962, True),
                     "NORMAL": put(n[first].astype('<f4'), "VEC3", 5126, 34962),
                     "TEXCOORD_0": put(u[first].astype('<f4'), "VEC2", 5126, 34962), **extra}
            wide = len(first) > 65535
            prims.append({"attributes": attrs, "material": len(mats) - 1,
                          "indices": put(tri.ravel().astype('<u4' if wide else '<u2'), "SCALAR",
                                         5125 if wide else 5123, 34963)})
        while len(blob) % 4:
            blob.append(0)
        node = {"name": "Car", "mesh": 0}
        if self.anchors:
            tidy = lambda p: [round(float(x), 4) for x in p]
            node["extras"] = {"cockpit": {**{k: tidy(p[0]) if k in ("eye", "wheel", "gun", "turret") else [tidy(q) for q in p] for k, p in self.anchors.items()}, **self.about}}
        if getattr(self, "plan", None):     # the drawn car's width and length in cells (drawn.py)
            node.setdefault("extras", {})["plan"] = self.plan
        js = {"asset": {"version": "2.0", "generator": "reG2-3D carsmith"}, "scene": 0,
              "scenes": [{"nodes": [0]}], "nodes": [node],
              "meshes": [{"name": "Car", "primitives": prims}], "materials": mats, "accessors": accs,
              "bufferViews": views, "buffers": [{"byteLength": len(blob)}]}
        head = json.dumps(js, separators=(",", ":")).encode()
        head += b" " * (-len(head) % 4)
        with open(path, "wb") as out:
            out.write(struct.pack("<4sII", b"glTF", 2, 12 + 8 + len(head) + 8 + len(blob)))
            out.write(struct.pack("<II", len(head), 0x4E4F534A) + head)
            out.write(struct.pack("<II", len(blob), 0x004E4942) + bytes(blob))
        return total_v


def grid_normals(p, close_u=False, close_v=False, crease_u=(), crease_v=(), crease=None):
    """Area weighted corner normals (n, m, 2, 2, 3) of a lattice: [.., a, b] is the normal the cell on side a (0 = the
    cell before, 1 = after) in u and b in v sees. A crease line keeps its two sides apart."""
    n, m = p.shape[:2]
    face = np.cross(p[1:, 1:] - p[:-1, :-1], p[:-1, 1:] - p[1:, :-1])
    pad = np.zeros((n + 1, m + 1, 3))
    pad[1:-1, 1:-1] = face
    if close_u:
        pad[0], pad[-1] = pad[-2], pad[1]
    if close_v:
        pad[:, 0], pad[:, -1] = pad[:, -2], pad[:, 1]
    q = np.zeros((n, m, 2, 2, 3))
    for a in (0, 1):
        for b in (0, 1):
            q[:, :, a, b] = pad[a:a + n, b:b + m]
    cu = np.zeros((n, m), bool)
    cv = np.zeros((n, m), bool)
    cu[list(crease_u)] = True
    cv[:, list(crease_v)] = True
    if crease is not None:
        cu |= crease[0]
        cv |= crease[1]
    su, sv = q.sum(2, keepdims=True), q.sum(3, keepdims=True)
    sa = q.sum((2, 3), keepdims=True)
    # A closed or welded grid also meets itself: coincident rim vertices were handled by the pad above.
    out = np.where((~cu & ~cv)[..., None, None, None], sa, q)
    out = np.where((~cu & cv)[..., None, None, None], su, out)
    out = np.where((cu & ~cv)[..., None, None, None], sv, out)
    bad = np.linalg.norm(out, axis=-1, keepdims=True) < 1e-14
    out = np.where(bad, sa, out)
    return unit(out)


# ---------------------------------------------------------------- the trimmed surface

class Outline(object):
    """One boundary of a trimmed region: points, surface normals, and the in-surface direction out of the region."""

    def __init__(self, pts, nrm, out, closed):
        self.p, self.n, self.o, self.closed = pts, nrm, out, closed

    def length(self):
        return float(np.linalg.norm(np.diff(self.p, axis=0), axis=1).sum())


class Surface(object):
    def __init__(self, pts, crease=None, tags=None, normals=None):
        self.p = np.asarray(pts, float)
        self.n = grid_normals(self.p, crease=crease) if normals is None else normals
        self.tags = tags if tags is not None else np.zeros((self.p.shape[0] - 1, self.p.shape[1] - 1), int)
        self._tri = None

    def cell(self, i, j):
        """Corner positions and normals of a cell in loop order."""
        p, n = self.p, self.n
        return (np.array([p[i, j], p[i + 1, j], p[i + 1, j + 1], p[i, j + 1]]),
                np.array([n[i, j, 1, 1], n[i + 1, j, 0, 1], n[i + 1, j + 1, 0, 0], n[i, j + 1, 1, 0]]))

    def triangles(self):
        if self._tri is None:
            p = self.p
            a, b, c, d = p[:-1, :-1], p[1:, :-1], p[1:, 1:], p[:-1, 1:]
            n = self.n
            na, nb, nc, nd = n[:-1, :-1, 1, 1], n[1:, :-1, 0, 1], n[1:, 1:, 0, 0], n[:-1, 1:, 1, 0]
            tri = np.concatenate([np.stack([a, b, c], 2).reshape(-1, 3, 3), np.stack([a, c, d], 2).reshape(-1, 3, 3)])
            nrm = np.concatenate([np.stack([na, nb, nc], 2).reshape(-1, 3, 3),
                                  np.stack([na, nc, nd], 2).reshape(-1, 3, 3)])
            self._tri = (tri, nrm)
        return self._tri

    def cast(self, origin, direction):
        """Nearest hit of a ray: (point, normal) or None."""
        tri, nrm = self.triangles()
        o, d = np.asarray(origin, float), unit(direction)
        e1, e2 = tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]
        h = np.cross(d, e2)
        a = np.einsum('ij,ij->i', e1, h)
        ok = np.abs(a) > 1e-14
        f = 1.0 / np.where(ok, a, 1.0)
        s = o - tri[:, 0]
        u = f * np.einsum('ij,ij->i', s, h)
        q = np.cross(s, e1)
        v = f * (q @ d)
        t = f * np.einsum('ij,ij->i', e2, q)
        ok &= (u >= -1e-6) & (v >= -1e-6) & (u + v <= 1 + 1e-6) & (t > 1e-6)
        if not ok.any():
            return None
        k = np.where(ok)[0][np.argmin(t[ok])]
        n = nrm[k, 0] * (1 - u[k] - v[k]) + nrm[k, 1] * u[k] + nrm[k, 2] * v[k]
        return o + d * t[k], unit(n)

    def trim(self, regions, label, sub=3, true=False):
        """Cut the surface by `regions` (objects with .phi(points, i, j) > 0 inside and .mask of cells it may touch).

        `label(signs, tag)` names the material group of a piece from its inside/outside signs (tuple of bools), or None
        to throw it away. Returns {name: [(pts, nrm, tag)]} polygons and, per region, its outlines per label.
        `true`: the points of the lattice that were taken for points of a line are put back on it (see below)."""
        p = self.p
        nu, nv = p.shape[0] - 1, p.shape[1] - 1
        ii, jj = np.meshgrid(np.arange(nu + 1.0), np.arange(nv + 1.0), indexing='ij')
        nr = len(regions)
        diag = np.maximum(np.linalg.norm(p[1:, 1:] - p[:-1, :-1], axis=-1), np.linalg.norm(p[1:, :-1] - p[:-1, 1:], axis=-1))
        signs = np.zeros((nr, nu, nv), bool)
        active = np.zeros((nr, nu, nv), bool)
        for r, reg in enumerate(regions):
            f = reg.phi(p.reshape(-1, 3), ii.ravel(), jj.ravel()).reshape(nu + 1, nv + 1)
            c = np.stack([f[:-1, :-1], f[1:, :-1], f[1:, 1:], f[:-1, 1:]])
            mask = np.ones((nu, nv), bool) if reg.mask is None else reg.mask
            signs[r] = (c.mean(0) > 0) & mask
            crossing = (c.min(0) < 0) & (c.max(0) > 0)
            active[r] = mask & (crossing | (np.abs(c).min(0) < 0.45 * diag))
        fine = active.any(0)
        polys, edges, off = {}, [dict() for _ in regions], {}
        t = np.linspace(0, 1, sub + 1)

        def emit(name, pts, nrm, tag):
            polys.setdefault(name, []).append((pts, nrm, tag))

        for i in range(nu):
            for j in range(nv):
                tag = self.tags[i, j]
                cp, cn = self.cell(i, j)
                if not fine[i, j]:
                    name = label(tuple(signs[:, i, j]), tag)
                    if name is None:
                        continue
                    # The neighbours that were refined left points on the shared edges: take them, no T-junctions.
                    side = [j > 0 and fine[i, j - 1], i < nu - 1 and fine[i + 1, j],
                            j < nv - 1 and fine[i, j + 1], i > 0 and fine[i - 1, j]]
                    if not any(side):
                        emit(name, cp, cn, tag)
                        continue
                    pp, nn = [], []
                    for e in range(4):
                        a, b = e, (e + 1) % 4
                        for s in (t[:-1] if side[e] else (0.0,)):
                            pp.append(cp[a] * (1 - s) + cp[b] * s)
                            nn.append(cn[a] * (1 - s) + cn[b] * s)
                    mid, midn = cp.mean(0), cn.mean(0)
                    for e in range(len(pp)):
                        g = (e + 1) % len(pp)
                        emit(name, np.array([mid, pp[e], pp[g]]), np.array([midn, nn[e], nn[g]]), tag)
                    continue
                s, w = np.meshgrid(t, t, indexing='ij')
                k = np.stack([(1 - s) * (1 - w), s * (1 - w), s * w, (1 - s) * w], -1).reshape(-1, 4)
                sp, sn = k @ cp, k @ cn
                h = diag[i, j] / sub
                act = [r for r in range(nr) if active[r, i, j]]
                phi = np.zeros((len(sp), nr))
                for r in range(nr):
                    if r in act:
                        v = regions[r].phi(sp, i + s.ravel(), j + w.ravel())
                        near = np.abs(v) < min(0.10 * h, .0014)       # (a shut line is .0032 wide)
                        phi[:, r] = np.where(near, 0.0, v)
                        if true and near.any():
                            # Such a point lies up to a tenth of a cell beside the line, which showed as a tooth on a line that runs
                            # nearly along the lattice: how far it has to go, straight across the line and in the surface.
                            g, x = v.reshape(sub + 1, sub + 1), sp.reshape(sub + 1, sub + 1, 3)
                            for q in np.where(near)[0]:
                                a, b = divmod(int(q), sub + 1)
                                a1, b1 = (a + 1 if a < sub else a - 1), (b + 1 if b < sub else b - 1)
                                e = np.stack([x[a1, b] - x[a, b], x[a, b1] - x[a, b]])
                                way = np.linalg.pinv(e) @ np.array([g[a1, b] - g[a, b], g[a, b1] - g[a, b]])
                                off.setdefault(_key(sp[q]), {}).setdefault(r, -v[q] * way / max(way @ way, .25))
                    else:
                        phi[:, r] = 1.0 if signs[r, i, j] else -1.0
                full = np.concatenate([sp, sn, phi], 1)
                for a in range(sub):
                    for b in range(sub):
                        q = [a * (sub + 1) + b, (a + 1) * (sub + 1) + b, (a + 1) * (sub + 1) + b + 1, a * (sub + 1) + b + 1]
                        f = phi[q]
                        cut = ((f.max(0) > 0) & (f.min(0) < 0)).any()
                        work = [full[q]] if not cut else [full[[q[0], q[1], q[2]]], full[[q[0], q[2], q[3]]]]
                        for r in act:
                            nxt = []
                            for poly in work:
                                nxt.extend(_split(poly, 6 + r))
                            work = nxt
                        for poly in work:
                            sg = []
                            for r in range(nr):
                                f = poly[:, 6 + r]
                                sg.append(bool(f[np.argmax(np.abs(f))] > 0))
                            name = label(tuple(sg), tag)
                            if name is None:
                                continue
                            emit(name, poly[:, :3].copy(), poly[:, 3:6], tag)
                            mid = poly[:, :3].mean(0)
                            for r in act:
                                f = np.abs(poly[:, 6 + r]) < 1e-12
                                for e in range(len(poly)):
                                    g = (e + 1) % len(poly)
                                    if f[e] and f[g]:
                                        edges[r].setdefault((name, sg[r]), []).append((poly[e, :6], poly[g, :6], mid))
        _fair(polys, edges, off=off)
        lines = []
        for r in range(nr):
            lines.append({key: _chain(seg, .9990 if true else .9962) for key, seg in edges[r].items()})
        return polys, lines


def _split(poly, c):
    f = poly[:, c]
    if f.max() <= 0 or f.min() >= 0:
        return [poly]
    a, b = [], []
    n = len(poly)
    for i in range(n):
        p, q = poly[i], poly[(i + 1) % n]
        if p[c] >= 0:
            a.append(p)
        if p[c] <= 0:
            b.append(p)
        if p[c] * q[c] < 0:
            # The crossing is computed from the same end every time, so two neighbours cut their shared edge alike.
            if tuple(p[:3]) > tuple(q[:3]):
                p, q = q, p
            t = p[c] / (p[c] - q[c])
            m = p + (q - p) * t
            m[c] = 0.0
            a.append(m)
            b.append(m)
    return [np.array(x) for x in (a, b) if len(x) >= 3]


def _key(v):
    return tuple(np.round(v[:3] * 5e4).astype(int))


def _fair(polys, edges, passes=5, off=None):
    """Smooth the cuts: a cut crosses the lattice cell by cell and comes out faintly saw-toothed. Its points are relaxed
    along the line (Taubin, so nothing shrinks) and moved in every polygon that shares them; meeting points stay.
    `off` = {point: {region: the way from it to the true line}}."""
    move, seen = {}, {}
    graphs = []
    for d in edges:
        pos, link = {}, {}
        for segs in d.values():
            for a, b, _ in segs:
                ka, kb = _key(a), _key(b)
                if ka == kb:
                    continue
                pos[ka], pos[kb] = a[:3], b[:3]
                link.setdefault(ka, set()).add(kb)
                link.setdefault(kb, set()).add(ka)
        graphs.append((pos, link))
        for k in pos:
            seen[k] = seen.get(k, 0) + 1
    for region, (pos, link) in enumerate(graphs):
        keys = list(pos)
        if not keys:
            continue
        at = {k: i for i, k in enumerate(keys)}
        p = np.array([pos[k] for k in keys])
        free = np.array([len(link[k]) == 2 and seen[k] == 1 for k in keys])
        if off:
            p = p + np.array([off.get(k, {}).get(region, np.zeros(3)) if f else np.zeros(3) for k, f in zip(keys, free)])
        nb = np.array([[at[q] for q in (list(link[k]) * 2)[:2]] for k in keys])
        # A corner of a window is meant: seen over two points either way the line turns there, a saw tooth does not.
        far = nb.copy()
        for c in (0, 1):
            on = nb[nb[:, c]]
            far[:, c] = np.where(on[:, 0] == np.arange(len(p)), on[:, 1], on[:, 0])
        turn = np.einsum('ij,ij->i', unit(p - p[far[:, 0]] + 1e-12), unit(p[far[:, 1]] - p + 1e-12))
        held = free & (turn <= .80)
        free &= turn > .80
        q = p.copy()
        for _ in range(passes):
            for w in (.55, -.57):
                a, b = q[nb[:, 0]], q[nb[:, 1]]
                q = np.where(free[:, None], q + w * (.5 * (a + b) - q), q)
        for k, i in at.items():
            if free[i] or off and held[i]:
                move[k] = q[i]
    if not move:
        return
    for items in polys.values():
        for pts, _, _ in items:
            for v in pts:
                m = move.get(_key(v))
                if m is not None:
                    v[:] = m
    for d in edges:
        for key, segs in d.items():
            out = []
            for a, b, mid in segs:
                a, b = a.copy(), b.copy()
                for v in (a, b):
                    m = move.get(_key(v))
                    if m is not None:
                        v[:3] = m
                out.append((a, b, mid))
            d[key] = out


def _chain(segs, bend=.9962):
    """Loose boundary segments -> outlines."""
    key = _key
    nodes, link = {}, {}
    for a, b, mid in segs:
        ka, kb = key(a), key(b)
        if ka == kb:
            continue
        d = unit(b[:3] - a[:3])
        o = 0.5 * (a[:3] + b[:3]) - mid
        o = unit(o - d * (o @ d))
        for k, v in ((ka, a), (kb, b)):
            if k not in nodes:
                nodes[k] = [v[:3], v[3:6].copy(), o.copy()]
            else:
                nodes[k][1] += v[3:6]
                nodes[k][2] += o
        link.setdefault(ka, set()).add(kb)
        link.setdefault(kb, set()).add(ka)
    # A cut that runs along the border of a cell can lose one short segment there: bridge such gaps.
    ends = [k for k in link if len(link[k]) == 1]
    near = sorted((float(np.linalg.norm(nodes[a][0] - nodes[b][0])), a, b) for i, a in enumerate(ends) for b in ends[i + 1:])
    for d, a, b in near:
        if d < .006 and len(link[a]) == 1 and len(link[b]) == 1 and nodes[a][2] @ nodes[b][2] > 0:
            link[a].add(b)
            link[b].add(a)
    out, left = [], {k: set(v) for k, v in link.items()}
    starts = [k for k in link if len(link[k]) == 1] + list(link)
    for s in starts:
        while left.get(s):
            path, cur = [s], s
            while left[cur]:
                nxt = min(left[cur])
                left[cur].discard(nxt)
                left[nxt].discard(cur)
                path.append(nxt)
                cur = nxt
                if cur == s:
                    break
            closed = path[0] == path[-1] and len(path) > 3
            if closed:
                path = path[:-1]
            if len(path) < 2:
                continue
            p = np.array([nodes[k][0] for k in path])
            n = unit(np.array([nodes[k][1] for k in path]))
            o = np.array([nodes[k][2] for k in path])
            o = unit(o - n * np.einsum('ij,ij->i', o, n)[:, None])
            out.append(_square(_thin(Outline(p, n, o, closed), bend=bend)))
    return out


def _square(line):
    """The way out of the region, square to the line as it runs: summed from the cells the cut crossed it leaned with
    every one of them, and what was swept along it (a frame, a rubber) wavered."""
    p = line.p
    if len(p) < 3:
        return line
    t = (np.roll(p, -1, 0) - np.roll(p, 1, 0)) if line.closed else np.gradient(p, axis=0)
    o = unit(np.cross(line.n, unit(t)))
    if np.einsum('ij,ij->', o, line.o) < 0:
        o = -o
    bad = np.einsum('ij,ij->i', o, line.o) < .3      # a point where the line doubles back keeps what it had
    return Outline(p, line.n, np.where(bad[:, None], line.o, o), line.closed)


def _thin(line, gap=0.0030, far=0.060, bend=0.9962):
    """Drop points closer than `gap`, and those a straight run does not need: what is swept along costs per point."""
    keep = [0]
    last = len(line.p) - 1
    for i in range(1, len(line.p)):
        if i == last and not line.closed:
            keep.append(i)
            break
        a = line.p[i] - line.p[keep[-1]]
        d = np.linalg.norm(a)
        if d < gap:
            continue
        b = line.p[(i + 1) % len(line.p)] - line.p[i]
        if d > far or a @ b < bend * d * np.linalg.norm(b) or line.n[i] @ line.n[keep[-1]] < .995:
            keep.append(i)
    if len(keep) < (6 if line.closed else 2):
        return line
    return Outline(line.p[keep], line.n[keep], line.o[keep], line.closed)


# ---------------------------------------------------------------- sweeps and solids

def frame(mesh, mat, line, profile, uv=None, smooth=False):
    """Sweep a profile [(out, up)] along an outline: `out` away from the cut region in the surface, `up` its normal."""
    prof = np.asarray(profile, float)
    rows = np.stack([line.p + line.o * a + line.n * b for a, b in prof], 1)
    if line.closed:
        rows = np.concatenate([rows, rows[:1]], 0)
    n, o = line.n, line.o
    if line.closed:
        n, o = np.concatenate([n, n[:1]]), np.concatenate([o, o[:1]])
    for k in range(len(prof) - 1):
        d = prof[k + 1] - prof[k]
        nn = unit(n * d[0] - o * d[1])
        nn = np.stack([nn, nn], 1)
        t = None
        if uv is not None:
            t = np.broadcast_to(np.asarray(uv, float), (len(rows), 2, 2))
        mesh.grid(mat, rows[:, k:k + 2], nn, t)


def polyframe(pts, up, closed=False):
    """Tangent frames of a polyline: (tangent, side, up') with up' as close to `up` as the path lets it."""
    p = np.asarray(pts, float)
    if closed:
        t = np.roll(p, -1, 0) - np.roll(p, 1, 0)
    else:
        t = np.gradient(p, axis=0)
    t = unit(t)
    up = np.broadcast_to(np.asarray(up, float), p.shape)
    side = unit(np.cross(t, up))
    return t, side, unit(np.cross(side, t))


def sweep(mesh, mat, pts, up, section, closed=False, caps=True, scale=None, uv=False, round_ends=0):
    """Sweep a closed cross-section [(side, up)] along a polyline. `scale` = per point size factor."""
    p = np.asarray(pts, float)
    sec = np.asarray(section, float)
    t, side, upv = polyframe(p, up, closed)
    s = np.ones(len(p)) if scale is None else np.asarray(scale, float)
    ring = p[:, None] + side[:, None] * (sec[None, :, :1] * s[:, None, None]) + upv[:, None] * (sec[None, :, 1:] * s[:, None, None])
    if round_ends and not closed:
        r = np.abs(sec).max()
        extra0, extra1 = [], []
        for a in np.linspace(0, 1, round_ends + 1)[1:]:
            k, z = np.cos(a * np.pi / 2) * 0.98 + 0.02, np.sin(a * np.pi / 2) * r * 0.6
            extra0.append(p[0] - t[0] * z * s[0] + (ring[0] - p[0]) * k)
            extra1.append(p[-1] + t[-1] * z * s[-1] + (ring[-1] - p[-1]) * k)
        ring = np.concatenate([np.array(extra0[::-1]), ring, np.array(extra1)])
    tex = None
    if uv:
        n, m = ring.shape[0], ring.shape[1] + 1
        u, v = np.meshgrid(np.linspace(0.02, 0.98, n), np.abs(np.linspace(-1, 1, m)) * 0.96 + 0.02, indexing='ij')
        tex = np.stack([u, v], -1)
        ring_c = np.concatenate([ring, ring[:, :1]], 1)
        nn = grid_normals(ring_c, closed, True)
        ctr = ring.mean(1, keepdims=True)
        if np.einsum('ijk,ijk->', nn[:, :-1, 1, 1], ring - ctr) < 0:
            nn = -nn
        mesh.grid(mat, ring_c, nn[:, :, 1, 1], tex)
    else:
        nn = grid_normals(ring, closed, True)[:, :, 1, 1]
        inv = np.einsum('ijk,ijk->', nn, ring - ring.mean(1, keepdims=True)) < 0
        mesh.grid(mat, ring, close_u=closed, close_v=True, flip=inv)
    if caps and not closed:
        for r, d in ((ring[0], -t[0]), (ring[-1], t[-1])):
            mesh.poly(mat, r, d, None if tex is None else np.full((len(r), 2), 0.5))
    return ring


def circle(r, n=8, ry=None, phase=0.0):
    a = np.arange(n) * 2 * np.pi / n + phase
    return np.stack([np.cos(a) * r, np.sin(a) * (r if ry is None else ry)], 1)


def rrect(w, h, r, n=3):
    """Rounded rectangle outline, half sizes w, h."""
    r = min(r, w * 0.999, h * 0.999)
    out = []
    for cx, cy, a0 in ((w - r, h - r, 0), (-w + r, h - r, 90), (-w + r, -h + r, 180), (w - r, -h + r, 270)):
        for a in np.radians(np.linspace(a0, a0 + 90, n + 1)):
            out.append((cx + r * np.cos(a), cy + r * np.sin(a)))
    return np.array(out)


def lathe(mesh, mat, centre, axis, profile, sides=16, up=(0, 1, 0), crease=(), sx=1.0, sy=1.0, tread=0, uv=None):
    """Revolve [(radius, along axis)] round `axis` through `centre`; faces outwards. sx/sy squash it to an ellipse."""
    ax = unit(axis)
    u = np.asarray(up, float)
    if abs(ax @ unit(u)) > 0.95:
        u = np.array([0, 0, 1.0])
    s = unit(np.cross(u, ax))
    u = np.cross(ax, s)
    pr = np.asarray(profile, float)
    a = np.arange(sides) * 2 * np.pi / sides
    ring = s[None] * np.cos(a)[:, None] * sx + u[None] * np.sin(a)[:, None] * sy
    pts = np.asarray(centre, float) + ring[:, None] * pr[None, :, :1] + ax * pr[None, :, 1:]
    # A profile walked with the solid on its left faces outwards; the winding is read off its longest facet.
    d = pr[1:] - pr[:-1]
    k = int(np.argmax((d ** 2).sum(1)))
    face = np.cross(pts[1, k + 1] - pts[0, k], pts[0, k + 1] - pts[1, k])
    flip = face @ (ring[0] * d[k, 1] - ax * d[k, 0]) < 0
    tex = None if uv is None else np.broadcast_to(np.asarray(uv, float), (sides + 1, len(pr), 2))
    if tread:     # the tyre's tiling uv: round the wheel, across the tyre
        lo, hi = pr[:, 1].min(), pr[:, 1].max()
        u_, v_ = np.meshgrid(np.arange(sides + 1) * tread / float(sides), (pr[:, 1] - lo) / max(hi - lo, 1e-6), indexing='ij')
        tex = np.stack([u_, v_], -1)
    mesh.grid(mat, pts, close_u=True, flip=flip, crease=crease, uv=tex)


def rounded_box(mesh, mat, centre, size, r, rot=None, n=2, uv=None, faces=None):
    """A box with rounded edges: a sphere-ish lattice pushed to the box corners, one smooth normal field per corner."""
    c, h = np.asarray(centre, float), np.asarray(size, float) * 0.5
    r = min(r, h.min() * 0.98)
    n = 1 if r <= .0045 else n
    R = np.eye(3) if rot is None else np.asarray(rot, float)
    a = np.radians(np.linspace(0, 90, n + 1))
    ang = np.concatenate([a + np.radians(90 * k) for k in range(4)])          # round y
    sx = np.array([1, -1, -1, 1]).repeat(n + 1)
    sz = np.array([1, 1, -1, -1]).repeat(n + 1)
    lat = np.concatenate([-a[::-1], a])
    sy = np.array([-1] * (n + 1) + [1] * (n + 1))
    dirs = np.stack([np.cos(lat)[:, None] * np.cos(ang)[None], np.repeat(np.sin(lat)[:, None], len(ang), 1),
                     np.cos(lat)[:, None] * np.sin(ang)[None]], -1)
    core = np.stack([np.broadcast_to(sx * (h[0] - r), dirs.shape[:2]), np.repeat((sy * (h[1] - r))[:, None], len(ang), 1),
                     np.broadcast_to(sz * (h[2] - r), dirs.shape[:2])], -1)
    p = c + (core + dirs * r) @ R.T
    d = dirs @ R.T
    p, d = np.concatenate([p, p[:, :1]], 1), np.concatenate([d, d[:, :1]], 1)
    t = None if uv is None else np.broadcast_to(np.asarray(uv, float), p.shape[:2] + (2,))
    mesh.grid(mat, p, d, t)
    for k, s in ((0, -1), (-1, 1)):
        ring = p[k, :-1]
        mesh.poly(mat, ring, R @ np.array([0, s, 0.0]), None if uv is None else np.broadcast_to(np.asarray(uv, float), (len(ring), 2)))
