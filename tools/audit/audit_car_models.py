#!/usr/bin/env python3
"""Geometry audit for the generated car models (`assets/models/cars/*.glb`).

Reads every GLB straight from disk (no Blender; numpy only) and reports the parts that reach outside
the painted body's own box: a decoration hanging in front of the nose or past the tail, or a plate
standing off the flank, is what reads as a broken model in the viewport. The margins below leave the
legitimate protrusions (bumper bars, number plates, mirrors, aerials, wheels) alone, so what is left
is the geometry the builder should not have produced.

Usage:
    python3 tools/audit/audit_car_models.py                  # all models
    python3 tools/audit/audit_car_models.py --only car_036   # one or more models (prefix match)
    python3 tools/audit/audit_car_models.py --min 0.06       # end overhang threshold in metres
    python3 tools/audit/audit_car_models.py --doubles        # faces built twice (coincident triangles, z-fighting)
    python3 tools/audit/audit_car_models.py --overlaps       # faces lying on top of each other (coplanar overlap,
                                                              # 0.3 mm by default; --overlap-tol <m> widens it)
    python3 tools/audit/audit_car_models.py --overlaps --where   # also print the centroid of each flagged pair (model
                                                              # axes, cells: x lateral, y up, z along with the nose
                                                              # at -z) — --where works with --slivers/--overlaps/
                                                              # --doubles/--intersect, up to WHERE_LIMIT a model
"""

import os
import re
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import glob
import json
import os
import struct
import sys

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))  # the reG2-3D folder
CARS = os.path.join(ROOT, "assets", "models", "cars")

# How far a part may legitimately reach outside the painted shell (metres).
SIDE_MARGIN = 0.030     # mirrors, side markers, wheel arches
END_MARGIN = 0.060      # bumper bars, number plates, couplings
TOP_MARGIN = 0.230      # aerials, roof signs, beacons
BOTTOM_MARGIN = 0.120   # chassis rails, wheels

# Sub-assemblies that are meant to reach past the shell.
STRUCTURAL = ("car_tyre", "car_rim", "car_underbody")

_FMT = {5126: "<f4", 5123: "<u2", 5125: "<u4", 5121: "<u1", 5122: "<i2"}
_WIDTH = {5126: 4, 5123: 2, 5125: 4, 5121: 1, 5122: 2}


def parse_glb(path):
    with open(path, "rb") as fh:
        data = fh.read()
    length = struct.unpack("<I", data[12:16])[0]
    doc = json.loads(data[20:20 + length])
    off = 20 + length
    bin_len = struct.unpack("<I", data[off:off + 4])[0]
    return doc, data[off + 8:off + 8 + bin_len]


def accessor(doc, blob, idx, columns):
    acc = doc["accessors"][idx]
    view = doc["bufferViews"][acc["bufferView"]]
    dtype = np.dtype(_FMT[acc["componentType"]])
    row = _WIDTH[acc["componentType"]] * columns
    stride = view.get("byteStride") or row
    base = view.get("byteOffset", 0) + acc.get("byteOffset", 0)
    if stride == row:
        raw = np.frombuffer(blob, dtype=dtype, count=acc["count"] * columns, offset=base)
    else:
        raw = np.concatenate([np.frombuffer(blob, dtype=dtype, count=columns,
                                            offset=base + i * stride) for i in range(acc["count"])])
    return raw.reshape(acc["count"], columns)


def load_parts(path):
    """material name -> (positions (N,3), triangles (M,3) indices)."""
    doc, blob = parse_glb(path)
    names = [m["name"] for m in doc["materials"]]
    parts = {}
    for mesh in doc["meshes"]:
        for prim in mesh["primitives"]:
            name = names[prim["material"]] if "material" in prim else "?"
            pos = accessor(doc, blob, prim["attributes"]["POSITION"], 3).astype(np.float64)
            idx = accessor(doc, blob, prim["indices"], 1).astype(np.int64).reshape(-1, 3)
            if name in parts:
                old_pos, old_idx = parts[name]
                parts[name] = (np.vstack([old_pos, pos]), np.vstack([old_idx + len(old_pos), idx]))
            else:
                parts[name] = (pos, idx)
    return parts


def seams(parts):
    """Boundary (used once) and overlapped (used more than twice) edges per material, after welding by position.
    A shell that is open along an edge has a gap there; the count says where the body is not closed."""
    out = {}
    for name, (pos, idx) in parts.items():
        weld = {}
        remap = []
        for p in pos:
            key = (round(float(p[0]), 4), round(float(p[1]), 4), round(float(p[2]), 4))
            remap.append(weld.setdefault(key, len(weld)))
        edges = {}
        for tri in idx:
            a, b, c = remap[int(tri[0])], remap[int(tri[1])], remap[int(tri[2])]
            if a == b or b == c or a == c:
                continue
            for u, v in ((a, b), (b, c), (c, a)):
                key = (u, v) if u < v else (v, u)
                edges[key] = edges.get(key, 0) + 1
        out[name] = (sum(1 for n in edges.values() if n == 1), sum(1 for n in edges.values() if n > 2),
                     len(edges))
    return out


def _note(samples, item, limit):
    """Records one diagnostic location for `--where` (at most `limit` entries); `samples=None` records nothing."""
    if samples is not None and len(samples) < limit:
        samples.append(item)


def slivers(parts, ratio=0.02, samples=None, limit=12):
    """Needle triangles: area tiny against the longest edge. They shade badly (their normal is noise) and they come
    from a rounded section landing almost on a straight one."""
    out = {}
    for name, (pos, idx) in parts.items():
        count = 0
        for tri in idx:
            a, b, c = pos[int(tri[0])], pos[int(tri[1])], pos[int(tri[2])]
            ab, ac, bc = b - a, c - a, c - b
            area = 0.5 * float(np.linalg.norm(np.cross(ab, ac)))
            longest = max(float(np.linalg.norm(ab)), float(np.linalg.norm(ac)), float(np.linalg.norm(bc)))
            if longest > 1e-6 and area / (longest * longest) < ratio:
                count += 1
                _note(samples, (name, (a + b + c) / 3.0), limit)
        if count:
            out[name] = count
    return out


def doubles(parts, tol=0.0001, samples=None, limit=12):
    """Faces built twice: two triangles whose three corners coincide (within `tol`), the same plane, the same
    geometry — the mesh doubles itself up there and the two shade against each other (z-fighting). The turn 521
    fleet had 624 such triangle sets (tube chains that capped every joint face to face, a gap line drawn twice at a
    shared door edge, an ornament built inside a bigger one, a canopy pane with its centre column in twice)."""
    out = {}
    for name, (pos, idx) in parts.items():
        seen = {}
        for tri in idx:
            key = tuple(sorted(tuple(int(round(float(c) / tol)) for c in pos[int(i)]) for i in tri))
            seen[key] = seen.get(key, 0) + 1
        count = 0
        for key, n in seen.items():
            if n > 1:
                count += 1
                _note(samples, (name, tuple(c * tol for c in key[0])), limit)
        if count:
            out[name] = count
    return out


def _plane_basis(n):
    ax = np.array([1.0, 0.0, 0.0]) if abs(n[0]) < 0.9 else np.array([0.0, 1.0, 0.0])
    u = np.cross(n, ax)
    u /= np.linalg.norm(u)
    return u, np.cross(n, u)


def _clip_poly(subject, clipper):
    out = list(subject)
    for i in range(len(clipper)):
        a, b = clipper[i], clipper[(i + 1) % len(clipper)]
        inp, out = out, []
        if not inp:
            break

        def side(p):
            return (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])

        for j in range(len(inp)):
            p, q = inp[j], inp[(j + 1) % len(inp)]
            sp, sq = side(p), side(q)
            if sp >= 0:
                out.append(p)
            if (sp > 0 and sq < 0) or (sp < 0 and sq > 0):
                t = sp / (sp - sq)
                out.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
    return out


def _poly_area(poly):
    if len(poly) < 3:
        return 0.0
    return abs(sum(poly[i][0] * poly[(i + 1) % len(poly)][1] - poly[(i + 1) % len(poly)][0] * poly[i][1]
                   for i in range(len(poly)))) * 0.5


def _ccw(poly):
    s = sum(poly[i][0] * poly[(i + 1) % len(poly)][1] - poly[(i + 1) % len(poly)][0] * poly[i][1]
            for i in range(len(poly)))
    return poly if s > 0 else poly[::-1]


def overlaps(parts, dmax=0.0003, amin=2e-7, cosmin=0.995, samples=None, limit=12):
    """Faces lying almost on top of each other: two triangles of one material that face the same way, stand in the
    same plane (within `dmax`), and overlap in the plane by at least `amin` square metres without sharing a vertex.
    Unlike `doubles` (identical corners only) this finds a face laid 0.6 mm over another, or one segmente written
    twice at a slightly different width — both z-fight where the eye can see them (the bumper rub strip's segments
    overlapped 0.6 mm on 76 cars, turn 522)."""
    out = {}
    for name, (pos, idx) in parts.items():
        T = pos[idx].astype(np.float64)
        n = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])
        ln = np.linalg.norm(n, axis=1)
        ok = ln > 1e-12
        T = T[ok]
        n = n[ok] / ln[ok][:, None]
        groups = {}
        for i, k in enumerate(map(tuple, np.round(n / 0.02).astype(np.int64))):
            groups.setdefault(k, []).append(i)
        count = 0
        for ids in groups.values():
            ids = np.array(ids)
            if len(ids) < 2:
                continue
            for a in range(len(ids)):
                i = ids[a]
                rest = ids[a + 1:]
                dist = (T[rest] - T[i][0]) @ n[i]
                for b in np.where(np.abs(dist).max(axis=1) <= dmax)[0]:
                    j = rest[b]
                    if float(n[i] @ n[j]) < cosmin:
                        continue
                    if set(map(tuple, np.round(T[i], 6))) & set(map(tuple, np.round(T[j], 6))):
                        continue
                    u, v = _plane_basis(n[i])
                    pa = [(float(p @ u), float(p @ v)) for p in T[i]]
                    pb = [(float(p @ u), float(p @ v)) for p in T[j]]
                    if _poly_area(_clip_poly(_ccw(pa), _ccw(pb))) >= amin:
                        count += 1
                        _note(samples, (name, (T[i].mean(0) + T[j].mean(0)) / 2.0), limit)
        if count:
            out[name] = count
    return out


def body_box(parts):
    pts = np.vstack([pos for name, (pos, _idx) in parts.items() if name == "car_paint"])
    return pts.min(0), pts.max(0)


def mesh_islands(idx, count):
    """Connected components over shared vertices; the exporter splits a face's corners, so this groups faces."""
    parent = list(range(count))

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    for tri in idx:
        a = find(int(tri[0]))
        for o in (int(tri[1]), int(tri[2])):
            b = find(o)
            if b != a:
                parent[b] = a
    roots = {}
    for i in range(count):
        roots.setdefault(find(i), []).append(i)
    return list(roots.values())


def audit(path, margins):
    """Returns (body lo/hi, list of (material, n verts, worst overhang per axis, centroid))."""
    parts = load_parts(path)
    lo, hi = body_box(parts)
    hits = []
    for name, (pos, _idx) in sorted(parts.items()):
        if name == "car_paint" or name in STRUCTURAL:
            continue
        side = np.abs(pos[:, 0]) - max(-lo[0], hi[0])
        end = np.maximum(lo[2] - pos[:, 2], pos[:, 2] - hi[2])
        top = pos[:, 1] - hi[1]
        bottom = lo[1] - pos[:, 1]
        bad = ((side > margins["side"]) | (end > margins["end"]) |
               (top > margins["top"]) | (bottom > margins["bottom"]))
        if bad.any():
            out = pos[bad]
            hits.append((name, int(bad.sum()), len(pos),
                         (float(side.max()), float(end.max()), float(top.max()), float(bottom.max())),
                         out.mean(0), out.min(0), out.max(0)))
    return lo, hi, hits


# ---- left/right asymmetry (audit --symmetry) ----
# The user's rule (turn 419: "modele powinny być symetryczne, od maski po zderzak"): every vertex of the body and
# its fittings must have a mirror twin at (-x, y, z) within a small tolerance. The doors are excluded: the game's
# own door table and the art's open-door frames are not symmetric (a bus's door on one side, a van's sliding door,
# the Bulwark's four door offsets), and the door cut carries the door seams, handles and door glass with it. The
# roof beacon, the turret and the exhausts are single fittings by design.
SYMMETRY_SKIP = ("door", "beacon", "turret", "exhaust")


def symmetry(parts, tol=0.006):
    """(unmatched, total, {material: unmatched}) — vertices whose mirror image (-x, y, z) has no vertex within
    `tol` in the mirror-symmetric materials."""
    pts = []
    mats = []
    for name, (pos, _idx) in parts.items():
        if any(skip in name for skip in SYMMETRY_SKIP):
            continue
        for v in pos:
            pts.append((float(v[0]), float(v[1]), float(v[2])))
            mats.append(name)
    if not pts:
        return 0, 0, {}
    P = np.array(pts)
    cell = np.floor(P / tol).astype(np.int64)
    buckets = {}
    for i, key in enumerate(map(tuple, cell)):
        buckets.setdefault(key, []).append(i)
    by = {}
    unmatched = 0
    for i in range(len(P)):
        x, y, z = P[i]
        gx, gy, gz = np.floor(np.array([-x, y, z]) / tol).astype(np.int64)
        hit = False
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    for j in buckets.get((gx + dx, gy + dy, gz + dz), ()):
                        qx, qy, qz = P[j]
                        if abs(qx + x) < tol and abs(qy - y) < tol and abs(qz - z) < tol:
                            hit = True
                            break
                    if hit:
                        break
                if hit:
                    break
            if hit:
                break
        if not hit:
            unmatched += 1
            by[mats[i]] = by.get(mats[i], 0) + 1
    return unmatched, len(P), by


# ---- door panels against their own glass (audit --doors) ----
# A door is a painted panel (`car_paint_door_<n>`) with its window hung on the same door (`car_glass_door_<n>`), and
# the renderer swings both about one hinge read from the meshes' bounds. So the glass has to lie inside the panel's
# own span along the car: a pane that reaches past the panel's front edge moves that hinge forward (the panel then
# swings about a point ahead of its own edge and a gap opens at the front), and a window that sits on the body over a
# doorway (body glass, not door glass) stays behind when the door opens. Since turn 903 the panel carries its window
# frame too (the cabin's flank band over the doorway is the door's own paint), so the pane lies inside the panel's
# outline in height as well — it may neither rise above the panel's top line nor hang below its bottom one.
DOOR_BODY_GLASS_TOL = 3          # body-glass faces on the flank inside a doorway before it is reported
DOOR_TOP_TOL = 0.006             # glass may start this far below the panel's top edge
# Behind an open door: the hull is a closed shell with its backfaces culled, so what is seen through the opening is
# the first surface of something else standing behind the door panel — the dark interior (`car_trim`), the body's own
# paint (an upper wall or the tub's inside left behind), or nothing at all (straight through the vehicle).
INSIDE_TRIM_MIN = 0.95           # share of the doorway's area that must be backed by trim
INSIDE_GRID_Z, INSIDE_GRID_Y = 8, 6
WHERE_LIMIT = 12          # `--where`: location lines printed per model (the first flagged items of that model)


def doors_report(parts):
    """{door index: {overhang, top, body}} — the door glass against its panel, per door, in model units."""
    out = {}
    panels = {}
    glass = {}
    for name, (pos, idx) in parts.items():
        if not len(idx):
            continue
        m = re.match(r"^car_(paint|glass)_door_(\d)$", name)
        if m:
            P = pos[np.unique(idx)]
            (panels if m.group(1) == "paint" else glass)[int(m.group(2))] = P
    body = []
    if "car_glass" in parts and len(parts["car_glass"][1]):
        gp, gi = parts["car_glass"]
        G = gp[gi]
        nrm = np.cross(G[:, 1] - G[:, 0], G[:, 2] - G[:, 0])
        ln = np.linalg.norm(nrm, axis=1)
        ln[ln == 0] = 1.0
        body = (G, nrm / ln[:, None], G.mean(1))
    for d, P in sorted(panels.items()):
        z0, z1 = float(P[:, 2].min()), float(P[:, 2].max())

        def lines(V):
            """{(z bin): top, bottom} of a vertex set over the panel's own z span."""
            top, bot = {}, {}
            for v in V:
                k = int(min(11, max(0, (float(v[2]) - z0) / max(1e-4, z1 - z0) * 12.0)))
                y = float(v[1])
                top[k] = max(top.get(k, -1e9), y)
                bot[k] = min(bot.get(k, 1e9), y)
            return top, bot

        # The panel's top edge is its own top line along z, not its highest vertex: a twisted loft quad at one end
        # pokes a corner up to a couple of centimetres above the belt (the Fire Truck's door carries one face to
        # 0.341 over a belt at 0.315) and the glass is laid on the belt, so the highest corner is not the edge.
        ptop, pbot = lines(P)
        y_lo, y_hi = float(P[:, 1].min()), float(P[:, 1].max())
        half = max(abs(float(P[:, 0].min())), abs(float(P[:, 0].max())))
        side = 1.0 if abs(P[:, 0].max()) >= abs(P[:, 0].min()) else -1.0
        rec = {"overhang": 0.0, "front": 0.0, "rear": 0.0, "top": float("inf"), "bot": float("inf"), "body": 0}
        G = glass.get(d)
        if G is not None:
            front = float(G[:, 2].min()) - z0
            rear = z1 - float(G[:, 2].max())
            rec["front"], rec["rear"] = front, rear
            rec["overhang"] = max(0.0, -front) + max(0.0, -rear)
            # The pane's bottom line must reach the panel: it sits on the panel's top edge (the older geometry, the
            # window carried by the body's wall above the door) or lies inside the panel's outline (since turn 903
            # the panel includes the window frame, so the bottom line is below the panel's top and the top line
            # under it). `top` is the gap between the pane's bottom line and the panel's top line (positive = the
            # pane floats above the panel), `bot` the pane's bottom line against the panel's bottom one (negative =
            # the pane hangs below the door).
            gtop, gbot = lines(G)
            gap = [gbot[k] - ptop[k] for k in gbot if k in ptop]
            low = [gbot[k] - pbot[k] for k in gbot if k in pbot]
            rec["top"] = min(gap) if gap else float("inf")
            rec["bot"] = min(low) if low else float("inf")
        if body:
            Gb, nb, Gm = body
            if G is None:
                sel = ((nb[:, 0] * side) > 0.7) & (Gm[:, 2] > z0 + 0.01) & (Gm[:, 2] < z1 - 0.01) & \
                      (Gm[:, 1] > y_lo) & (Gm[:, 1] < y_hi) & (Gm[:, 0] * side > 0.5 * half)
                rec["body"] = int(sel.sum())
        out[d] = rec
    return out


def insides_report(parts, nz=INSIDE_GRID_Z, ny=INSIDE_GRID_Y):
    """{door name: {trim, none, paint, cells}} — what stands behind the door panel once it swings away.

    The doorway's own area is sampled on a grid; at every sample the surfaces covering that (z, y) are sorted from
    outside in and the first one whose normal faces the viewer is the one seen through the opening (the renderer
    culls backfaces, so the far side's skin is not visible from here).

    A cell is part of the doorway only where the panel (or its own glass) actually stands: the panel's bounding
    rectangle reaches past its outline on a body whose doorway sits at the foot of a raked screen (the Land Roamers'
    door starts on the cowl, where the body is already below the rectangle's top corner) and those cells are
    outside the car — counting them made a correct shell read 0.59."""
    out = {}
    for name, (pos, idx) in sorted(parts.items()):
        m = re.match(r"^car_paint_door_(\d+)([LR]?)$", name)
        if not m or not len(idx):
            continue
        P = pos[np.unique(idx)]
        side = 1.0 if abs(P[:, 0].max()) >= abs(P[:, 0].min()) else -1.0
        z0, z1 = float(P[:, 2].min()) + 0.004, float(P[:, 2].max()) - 0.004
        y0, y1 = float(P[:, 1].min()), float(P[:, 1].max())
        pane = parts.get(name.replace("car_paint_door_", "car_glass_door_"))
        if pane is not None and len(pane[1]):
            y0 = min(y0, float(pane[0][np.unique(pane[1])][:, 1].min()) - 0.004)
        # only the triangles that can reach the doorway's box, and only the ones facing the viewer on this side
        near = {}
        for pname, (pp, pi) in parts.items():
            if not len(pi):
                continue
            T = pp[pi]
            keep = (T[:, :, 2].max(1) > z0) & (T[:, :, 2].min(1) < z1) & \
                   (T[:, :, 1].max(1) > y0) & (T[:, :, 1].min(1) < y1) & (T[:, :, 0].max(1) * side > 0.0)
            if not keep.any():
                continue
            T = T[keep]
            n = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])
            ln = np.linalg.norm(n, axis=1)
            ln[ln == 0] = 1.0
            front = (n[:, 0] / ln) * side > 0.05
            if front.any():
                near[pname] = T[front]

        def covers(tris, zz, yy):
            a, b, c = tris[:, 0][:, [2, 1]], tris[:, 1][:, [2, 1]], tris[:, 2][:, [2, 1]]
            v0, v1 = b - a, c - a
            den = v0[:, 0] * v1[:, 1] - v1[:, 0] * v0[:, 1]
            ok = np.abs(den) > 1e-14
            p = np.array([zz, yy]) - a
            safe = np.where(ok, den, 1.0)
            u = np.where(ok, (p[:, 0] * v1[:, 1] - v1[:, 0] * p[:, 1]) / safe, -1.0)
            v = np.where(ok, (v0[:, 0] * p[:, 1] - p[:, 0] * v0[:, 1]) / safe, -1.0)
            return bool((ok & (u >= -1e-6) & (v >= -1e-6) & (u + v <= 1.0 + 1e-6)).any())

        own = [pos[idx]]
        if pane is not None and len(pane[1]):
            own.append(pane[0][pane[1]])
        trim = none = paint = cells = 0
        for j in range(ny):
            yy = y0 + (y1 - y0) * (j + 0.5) / ny
            for i in range(nz):
                zz = z0 + (z1 - z0) * (i + 0.5) / nz
                if not any(covers(T, zz, yy) for T in own):
                    continue
                hits = []
                for pname, T in near.items():
                    a, b, c = T[:, 0][:, [2, 1]], T[:, 1][:, [2, 1]], T[:, 2][:, [2, 1]]
                    v0, v1 = b - a, c - a
                    den = v0[:, 0] * v1[:, 1] - v1[:, 0] * v0[:, 1]
                    ok = np.abs(den) > 1e-14
                    p = np.array([zz, yy]) - a
                    safe = np.where(ok, den, 1.0)
                    u = np.where(ok, (p[:, 0] * v1[:, 1] - v1[:, 0] * p[:, 1]) / safe, -1.0)
                    v = np.where(ok, (v0[:, 0] * p[:, 1] - p[:, 0] * v0[:, 1]) / safe, -1.0)
                    inside = ok & (u >= -1e-6) & (v >= -1e-6) & (u + v <= 1.0 + 1e-6)
                    if inside.any():
                        hits.append((float(np.abs(T[inside][:, :, 0]).max()), pname))
                if not hits:
                    continue
                hits.sort(reverse=True)
                cells += 1
                inner = next((n for _x, n in hits if "door" not in n), None)
                if inner is None:
                    none += 1
                elif inner.startswith("car_trim"):
                    trim += 1
                else:
                    paint += 1
        out[name] = {"trim": trim, "none": none, "paint": paint, "cells": cells}
    return out


def _print_where(samples):
    """The `--where` lines: material (or material pair) and the centroid in model axes (x lateral, y up, z along)."""
    for name, p in samples:
        print("    %-18s (%+.3f %+.3f %+.3f)" % (name, p[0], p[1], p[2]))


def main():
    args = sys.argv[1:]
    only = None
    if "--only" in args:
        only = args[args.index("--only") + 1].split(",")
    margins = {"side": SIDE_MARGIN, "end": END_MARGIN, "top": TOP_MARGIN, "bottom": BOTTOM_MARGIN}
    if "--min" in args:
        margins["end"] = margins["side"] = float(args[args.index("--min") + 1])
    where = "--where" in args
    files = sorted(glob.glob(os.path.join(CARS, "*.glb")))
    if only:
        files = [f for f in files if any(os.path.basename(f).startswith(o) for o in only)]
    if "--slivers" in args:
        for path in files:
            samples = [] if where else None
            report = slivers(load_parts(path), samples=samples, limit=WHERE_LIMIT)
            if report:
                print("%-12s %s" % (os.path.basename(path),
                                    ", ".join("%s %d" % (k, v) for k, v in sorted(report.items(), key=lambda kv: -kv[1]))))
                if where:
                    _print_where(samples)
        return
    if "--doubles" in args:
        total = 0
        for path in files:
            samples = [] if where else None
            report = doubles(load_parts(path), samples=samples, limit=WHERE_LIMIT)
            total += sum(report.values())
            if report:
                print("%-12s %s" % (os.path.basename(path),
                                    ", ".join("%s %d" % (k, v) for k, v in sorted(report.items(), key=lambda kv: -kv[1]))))
                if where:
                    _print_where(samples)
        print("fleet: %d duplicated triangle sets" % total)
        return
    if "--overlaps" in args:
        tol = float(args[args.index("--overlap-tol") + 1]) if "--overlap-tol" in args else None
        total = 0
        for path in files:
            samples = [] if where else None
            report = overlaps(load_parts(path), **({"dmax": tol} if tol is not None else {}),
                              samples=samples, limit=WHERE_LIMIT)
            total += sum(report.values())
            if report:
                print("%-12s %s" % (os.path.basename(path),
                                    ", ".join("%s %d" % (k, v) for k, v in sorted(report.items(), key=lambda kv: -kv[1]))))
                if where:
                    _print_where(samples)
        print("fleet: %d overlapping coplanar face pairs" % total)
        return
    if "--seams" in args:
        total = {}
        for path in files:
            report = seams(load_parts(path))
            worst = max(report.items(), key=lambda kv: kv[1][0])
            print("%-12s open %5d  overlap %5d   worst %-16s open %4d overlap %4d   body open %4d"
                  % (os.path.basename(path), sum(v[0] for v in report.values()),
                     sum(v[1] for v in report.values()), worst[0], worst[1][0], worst[1][1],
                     report.get("car_paint", (0, 0, 0))[0]))
            for name, v in report.items():
                acc = total.setdefault(name, [0, 0, 0])
                acc[0] += v[0]
                acc[1] += v[1]
                acc[2] += v[2]
        print("totals:")
        for name in sorted(total):
            print("  %-18s open %6d  overlap %6d  edges %6d" % (name, total[name][0], total[name][1], total[name][2]))
        return
    if "--symmetry" in args:
        tot_unmatched = tot_verts = 0
        for path in files:
            unmatched, total, by = symmetry(load_parts(path))
            tot_unmatched += unmatched
            tot_verts += total
            if unmatched:
                top = sorted(by.items(), key=lambda kv: -kv[1])[:3]
                print("%-12s %5d/%-5d %4.1f%%  %s" % (os.path.basename(path), unmatched, total,
                                                     100.0 * unmatched / max(1, total),
                                                     ", ".join("%s %d" % (k, v) for k, v in top)))
        print("fleet: %d/%d unmatched (%.2f%%)" % (tot_unmatched, tot_verts,
                                                    100.0 * tot_unmatched / max(1, tot_verts)))
        return
    if "--doors" in args:
        for path in files:
            rep = doors_report(load_parts(path))
            if not rep:
                continue
            bad = {d: r for d, r in rep.items() if r["overhang"] > 0.001 or r["body"] > DOOR_BODY_GLASS_TOL
                   or r.get("bot", float("inf")) < -DOOR_TOP_TOL}
            if not bad:
                continue
            bits = []
            for d, r in sorted(bad.items()):
                if r["overhang"] > 0.001:
                    bits.append("door%d glass overhang front %+.4f rear %+.4f" % (d, r["front"], r["rear"]))
                if r.get("bot", float("inf")) < -DOOR_TOP_TOL:
                    bits.append("door%d glass %.3f below panel bottom" % (d, -r["bot"]))
                if r["body"] > DOOR_BODY_GLASS_TOL:
                    bits.append("door%d %d body-glass faces in the doorway" % (d, r["body"]))
            print("%-12s %s" % (os.path.basename(path), "; ".join(bits)))
        return
    if "--insides" in args:
        short = doors = 0
        cells = trim = none = paint = 0
        for path in files:
            rep = insides_report(load_parts(path))
            bits = []
            for name, r in sorted(rep.items()):
                # A rear door's leaves (2L/2R) are a cap on the tail plane: there is no flank doorway to sample (the
                # probe's grid is in z and y), so a panel with no cell at all is not a door here.
                if not r["cells"]:
                    continue
                doors += 1
                cells += r["cells"]
                trim += r["trim"]
                none += r["none"]
                paint += r["paint"]
                share = r["trim"] / float(max(1, r["cells"]))
                if share < INSIDE_TRIM_MIN or r["paint"] or r["none"]:
                    short += 1
                    bits.append("%s trim %.2f paint %d see-through %d of %d"
                                % (name.replace("car_paint_door_", "door"), share, r["paint"], r["none"], r["cells"]))
            if bits:
                print("%-12s %s" % (os.path.basename(path), "; ".join(bits)))
        print("fleet: %d/%d doors backed by trim over %.2f of the doorway, %d cells paint, %d see-through (%.3f trim)"
              % (doors - short, doors, INSIDE_TRIM_MIN, paint, none, trim / float(max(1, cells))))
        return
    if "--intersect" in args:
        total = {}
        for path in files:
            samples = [] if where else None
            report = crossings(load_parts(path), samples=samples, limit=WHERE_LIMIT)
            top = sorted(report.items(), key=lambda kv: -kv[1])[:3]
            print("%-12s %6d pairs: %s" % (os.path.basename(path), sum(report.values()),
                                          ", ".join("%s/%s %d" % (k[0], k[1], v) for k, v in top)))
            if where and samples:
                _print_where(samples)
            for (a, b), n in report.items():
                key = "%s/%s" % tuple(sorted((a, b)))
                total[key] = total.get(key, 0) + n
        print("totals:")
        for key, n in sorted(total.items(), key=lambda kv: -kv[1])[:16]:
            print("  %-42s %7d" % (key, n))
        return
    bad = 0
    for path in files:
        lo, hi, hits = audit(path, margins)
        if not hits:
            continue
        bad += 1
        print("%s  body x±%.3f y[%.3f,%.3f] z[%.3f,%.3f]"
              % (os.path.basename(path), max(-lo[0], hi[0]), lo[1], hi[1], lo[2], hi[2]))
        for name, n, total, worst, centre, mn, mx in hits:
            print("    %-16s %3d/%-4d side %+.3f end %+.3f top %+.3f bot %+.3f  at (%+.3f %+.3f %+.3f)"
                  "  size (%.3f %.3f %.3f)"
                  % (name, n, total, worst[0], worst[1], worst[2], worst[3],
                     centre[0], centre[1], centre[2], *(mx - mn)))
    print("%d/%d models with overhangs" % (bad, len(files)))


# ---- triangle crossings: polygons that cut through each other instead of touching (audit --intersect) ----
# Broad phase: a uniform grid over the model's own box; every triangle is put in the cells its AABB touches. Only
# pairs from different cells buckets are tested, and only once per pair. Narrow phase (numpy): segment-vs-triangle
# tests (Moller) for the 6 edge/face combinations; a pair that shares a vertex (welded by position) is touching,
# not crossing, and is skipped unless the other triangle still cuts through an edge.
def _tri_tri_cross(a, b):
    """a, b: (M, 3, 3) arrays; True where the two triangles intersect properly (not coplanar, not merely touching)."""

    def normals(t):
        n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
        ln = np.linalg.norm(n, axis=1, keepdims=True)
        ln[ln == 0] = 1.0
        return n / ln

    def edges(t):
        return [(t[:, 0], t[:, 1] - t[:, 0]), (t[:, 1], t[:, 2] - t[:, 1]), (t[:, 2], t[:, 0] - t[:, 2])]

    na, nb = normals(a), normals(b)
    hit = np.zeros(len(a), dtype=bool)
    for seg_t, plane_t, plane_n in ((a, b, nb), (b, a, na)):
        for s, e in edges(seg_t):
            d0 = np.einsum('ij,ij->i', s - plane_t[:, 0], plane_n)
            d1 = np.einsum('ij,ij->i', s + e - plane_t[:, 0], plane_n)
            # Both ends have to be clearly off the plane: an edge that only touches the other triangle at a shared
            # vertex (a strip ending on the body's own station line) is a contact, not a crossing.
            cross = (d0 * d1) < 0.0
            cross &= (np.abs(d0) > 1e-5) & (np.abs(d1) > 1e-5)
            denom = d0 - d1
            denom[np.abs(denom) < 1e-12] = 1.0
            t = d0 / denom
            p = s + e * t[:, None]
            e0 = plane_t[:, 1] - plane_t[:, 0]
            e1 = plane_t[:, 2] - plane_t[:, 0]
            v0 = p - plane_t[:, 0]
            d00 = np.einsum('ij,ij->i', e0, e0)
            d01 = np.einsum('ij,ij->i', e0, e1)
            d11 = np.einsum('ij,ij->i', e1, e1)
            d20 = np.einsum('ij,ij->i', v0, e0)
            d21 = np.einsum('ij,ij->i', v0, e1)
            det = d00 * d11 - d01 * d01
            det[np.abs(det) < 1e-14] = 1.0
            bu = (d11 * d20 - d01 * d21) / det
            bv = (d00 * d21 - d01 * d20) / det
            inside = (bu >= 1e-5) & (bv >= 1e-5) & (bu + bv <= 1.0 - 1e-5)
            hit |= cross & inside
    return hit


def crossings(parts, cell=0.08, samples=None, limit=12):
    """Per material pair: number of triangle pairs that cut through each other (not touching)."""
    tris, mats, owner = [], [], []
    for name, (pos, idx) in parts.items():
        if len(idx) == 0:
            continue
        tris.append(pos[idx])
        mats.extend([name] * len(idx))
    if not tris:
        return {}
    T = np.concatenate(tris)
    mats = np.array(mats)
    mn, mx = T.reshape(-1, 3).min(0), T.reshape(-1, 3).max(0)
    n = np.maximum(1, np.ceil((mx - mn) / cell).astype(int))
    # triangle AABBs -> cells
    tmin = T.min(1)
    tmax = T.max(1)
    imin = np.floor((tmin - mn) / cell).astype(int).clip(0, n - 1)
    imax = np.floor((tmax - mn) / cell).astype(int).clip(0, n - 1)
    buckets = {}
    for i in range(len(T)):
        x0, y0, z0 = imin[i]
        x1, y1, z1 = imax[i]
        for x in range(x0, x1 + 1):
            for y in range(y0, y1 + 1):
                for z in range(z0, z1 + 1):
                    buckets.setdefault((x, y, z), []).append(i)
    pairs = set()
    for bucket in buckets.values():
        if len(bucket) < 2:
            continue
        arr = np.array(bucket)
        for k in range(len(arr)):
            a = arr[k]
            others = arr[k + 1:]
            # no self-material crossings are interesting for the sheet: only different materials/cross parts
            sel = others[mats[others] != mats[a]]
            for b in sel:
                pairs.add((min(int(a), int(b)), max(int(a), int(b))))
    if not pairs:
        return {}
    P = np.array(sorted(pairs))
    A = T[P[:, 0]]
    B = T[P[:, 1]]
    # drop pairs that share a vertex position (touching pieces)
    def keys(t):
        return [tuple(np.round(t[i, j], 5)) for i in range(len(t)) for j in range(3)]
    # batch test
    hit = np.zeros(len(P), dtype=bool)
    for s in range(0, len(P), 20000):
        hit[s:s + 20000] = _tri_tri_cross(A[s:s + 20000], B[s:s + 20000])
    out = {}
    for i in np.nonzero(hit)[0]:
        a, b = mats[P[i, 0]], mats[P[i, 1]]
        key = tuple(sorted((a, b)))
        out[key] = out.get(key, 0) + 1
        _note(samples, ("%s/%s" % key, (T[P[i, 0]].mean(0) + T[P[i, 1]].mean(0)) / 2.0), limit)
    return out


if __name__ == "__main__":
    main()
