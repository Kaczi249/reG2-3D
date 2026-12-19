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
"""

import os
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


def slivers(parts, ratio=0.02):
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


def main():
    args = sys.argv[1:]
    only = None
    if "--only" in args:
        only = args[args.index("--only") + 1].split(",")
    margins = {"side": SIDE_MARGIN, "end": END_MARGIN, "top": TOP_MARGIN, "bottom": BOTTOM_MARGIN}
    if "--min" in args:
        margins["end"] = margins["side"] = float(args[args.index("--min") + 1])
    files = sorted(glob.glob(os.path.join(CARS, "*.glb")))
    if only:
        files = [f for f in files if any(os.path.basename(f).startswith(o) for o in only)]
    if "--slivers" in args:
        for path in files:
            report = slivers(load_parts(path))
            if report:
                print("%-12s %s" % (os.path.basename(path),
                                    ", ".join("%s %d" % (k, v) for k, v in sorted(report.items(), key=lambda kv: -kv[1]))))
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


if __name__ == "__main__":
    main()
