#!/usr/bin/env python3
"""Checks what the driver sees from a car's cabin (the first-person view's eye, extras `cockpit.eye`).

For every car model with a cabin it reports, from the eye point in the built .glb:

  near    the distance to the nearest surface that is not glass, and its material: under the view's near plane
          the surface is cut open and the level shows through it
  screen  how much of a fan of rays ahead leaves through glass (the windscreen), and between which angles up and
          down the windscreen opens on the line straight ahead: the eye is at window height when level (0) is inside
  wheel   how much of the steering wheel's rim the eye sees, and how much of it stands inside the bodywork or the
          dashboard (a rim point with other metal between it and the hub's side of the column)
  rim     the widest gap in the wheel's rim, in degrees (its 32 sides leave 11: more is a piece missing), how far it is
          from round, and the room between it and the nearest thing that is not the wheel
  leak    how well the cabin fits its body: the furniture seen from above, from both sides and from the front, in
          half sprite pixels (1/128 cell) where a piece of it stands more than LEAK_AIR outside everything that is not
          cabin (paint, glass, trim); `back` is the same from behind, where a truck's carpet shows under its cab

    python3 tools/models/carsmith/cabincheck.py                 # every car, one line each, the flagged ones marked
    python3 tools/models/carsmith/cabincheck.py 31 --verbose    # one car in detail

Axes of the model: x across (the driver sits at +x), y up, -z ahead; the unit is a map cell.
"""

import argparse
import glob
import json
import os
import struct
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
CARS = os.path.join(HERE, "..", "..", "..", "assets", "models", "cars")
GAP, OVAL, ROOM = 25.0, 0.0012, 0.004       # the rim's limits: degrees, cells, cells
NEAR = 0.015          # the first-person view's near plane (frame3d.cpp kEyeNear)
LEAK_AIR, LEAK_MAX, LEAK_BACK = 0.0025, 25, 150      # fleet 2026-12-29: cars 0; trucks up to 20 a side and 128 behind
CLEAR = 0.028         # the room the eye wants around it: the near plane's corner at the view's edge


def load(path):
    data = open(path, "rb").read()
    n = struct.unpack("<I", data[12:16])[0]
    doc = json.loads(data[20:20 + n])
    blob = data[20 + n + 8:]
    cockpit = None
    for node in doc["nodes"]:
        cockpit = cockpit or node.get("extras", {}).get("cockpit")

    def accessor(i):
        a = doc["accessors"][i]
        v = doc["bufferViews"][a["bufferView"]]
        kind = {5126: "<f4", 5125: "<u4", 5123: "<u2", 5121: "u1"}[a["componentType"]]
        width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]
        start = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        stride = v.get("byteStride", 0)
        if stride and stride != np.dtype(kind).itemsize * width:
            raw = np.frombuffer(blob, np.uint8, stride * a["count"], start).reshape(a["count"], stride)
            return np.frombuffer(raw[:, :np.dtype(kind).itemsize * width].tobytes(), kind).reshape(a["count"], width)
        return np.frombuffer(blob, kind, a["count"] * width, start).reshape(a["count"], width)

    tris, names = [], []
    for mesh in doc["meshes"]:
        for prim in mesh["primitives"]:
            pos = accessor(prim["attributes"]["POSITION"]).astype(np.float64)
            idx = accessor(prim["indices"]).ravel().astype(np.int64)
            t = pos[idx].reshape(-1, 3, 3)
            tris.append(t)
            names += [doc["materials"][prim["material"]]["name"]] * len(t)
    return cockpit, np.concatenate(tris), np.array(names)


def first_hits(origin, dirs, tris):
    """For each direction: the index of the first triangle hit and its distance (inf, -1 when none). Both faces count."""
    a, e1, e2 = tris[:, 0], tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0]
    s = origin - a
    out_t = np.full(len(dirs), np.inf)
    out_i = np.full(len(dirs), -1)
    for k, d in enumerate(dirs):
        p = np.cross(d, e2)
        det = np.einsum("ij,ij->i", e1, p)
        ok = np.abs(det) > 1e-12
        inv = np.where(ok, 1.0 / np.where(ok, det, 1.0), 0.0)
        u = np.einsum("ij,ij->i", s, p) * inv
        q = np.cross(s, e1)
        v = (q @ d) * inv
        t = np.einsum("ij,ij->i", e2, q) * inv
        hit = ok & (u >= 0) & (v >= 0) & (u + v <= 1) & (t > 1e-5)
        if hit.any():
            t = np.where(hit, t, np.inf)
            i = int(np.argmin(t))
            out_t[k], out_i[k] = t[i], i
    return out_t, out_i


def point_tri_distance(p, tris):
    """The distance from p to every triangle."""
    a, b, c = tris[:, 0], tris[:, 1], tris[:, 2]
    ab, ac, ap = b - a, c - a, p - a
    d1, d2 = np.einsum("ij,ij->i", ab, ap), np.einsum("ij,ij->i", ac, ap)
    bp = p - b
    d3, d4 = np.einsum("ij,ij->i", ab, bp), np.einsum("ij,ij->i", ac, bp)
    cp = p - c
    d5, d6 = np.einsum("ij,ij->i", ab, cp), np.einsum("ij,ij->i", ac, cp)
    va, vb, vc = d3 * d6 - d5 * d4, d5 * d2 - d1 * d6, d1 * d4 - d3 * d2
    denom = va + vb + vc
    safe = np.where(np.abs(denom) > 1e-18, denom, 1.0)
    v, w = vb / safe, vc / safe
    closest = a + ab * v[:, None] + ac * w[:, None]          # inside the face
    def pick(mask, pts):
        closest[mask] = pts[mask]
    with np.errstate(divide="ignore", invalid="ignore"):
        pick((d1 <= 0) & (d2 <= 0), a)
        pick((d3 >= 0) & (d4 <= d3), b)
        pick((d6 >= 0) & (d5 <= d6), c)
        e = (vc <= 0) & (d1 >= 0) & (d3 <= 0)
        pick(e, a + ab * np.nan_to_num(d1 / (d1 - d3))[:, None])
        e = (vb <= 0) & (d2 >= 0) & (d6 <= 0)
        pick(e, a + ac * np.nan_to_num(d2 / (d2 - d6))[:, None])
        e = (va <= 0) & ((d4 - d3) >= 0) & ((d5 - d6) >= 0)
        pick(e, b + (c - b) * np.nan_to_num((d4 - d3) / ((d4 - d3) + (d5 - d6)))[:, None])
    return np.linalg.norm(closest - p, axis=1)


def direction(yaw, pitch):
    """yaw to the right (+x), pitch up, from straight ahead (-z)."""
    return np.array([np.sin(yaw) * np.cos(pitch), np.sin(pitch), -np.cos(yaw) * np.cos(pitch)])


def opening(eye, tris, names, yaws=(0.0,)):
    """Between which angles (degrees, down negative) the lines ahead of the eye leave through glass: the unbroken
    run around level, the narrowest of the headings asked for. A sun visor or the mirror hanging in the glass ends
    the run, the glass over them does not count."""
    glass = np.char.startswith(names, "car_glass")
    # The wheel's own rim crosses this line in most cars: it is left out, the line is about the windscreen's frame.
    frame = np.char.find(names, "cabin_wheel") < 0
    pitches = np.arange(-30, 31, 1)
    low, high = -99, 99
    for yaw in yaws:
        _, hit = first_hits(eye, [direction(np.radians(yaw), np.radians(p)) for p in pitches], tris[frame])
        clear = [bool(h >= 0 and glass[frame][h]) for h in hit]
        # A wiper's arm lies across the glass a degree or two thick: it does not end the opening.
        for i in range(1, 60):
            if not clear[i] and clear[i - 1] and (clear[i + 1] or (i < 59 and clear[i + 2])):
                clear[i] = True
        if not clear[30]:
            return None, None
        lo = hi = 30
        while lo > 0 and clear[lo - 1]:
            lo -= 1
        while hi < 60 and clear[hi + 1]:
            hi += 1
        low, high = max(low, int(pitches[lo])), min(high, int(pitches[hi]))
    return low, high


BELOW, ABOVE = 14.0, 9.0   # how far the driver wants to see under and over level through the windscreen, degrees


def settle_eye(eye, tris, names, reach=0.08, step=0.005, lean=0.05):
    """The eye moved, as little as it takes, to where the driver looks out through the windscreen: level at
    least BELOW degrees over its foot (the road from a car's length ahead) and ABOVE under what hangs from its head
    (the visor, the mirror), a little to either side too, and CLEAR + a little from everything solid (the roof). The
    height goes first; where no height will do (a windscreen that is a slit from the seat) the eye also leans towards
    the glass, up to `lean`."""
    eye = np.array(eye, float)
    solid = ~np.char.startswith(names, "car_glass")

    def rate(y, z):
        at = np.array([eye[0], y, z])
        if float(point_tri_distance(at, tris[solid]).min()) < CLEAR + 0.004:
            return None
        lo, hi = opening(at, tris, names, (-10.0, 0.0, 10.0))
        if lo is None:
            return -99.0
        return float(min(-lo - BELOW, hi - ABOVE))

    best, best_at = -100.0, eye
    for forward in np.arange(0.0, lean + 1e-6, 0.01):
        z = eye[2] - forward
        heights = [eye[1]]
        for k in range(1, int(round(reach / step)) + 1):
            heights += [eye[1] + k * step, eye[1] - k * step]
        for y in heights:
            r = rate(y, z)
            if r is None:
                continue
            if r >= 0:
                return np.array([eye[0], y, z])
            # A step forward has to earn its keep: a degree more than what the seat's own place gave.
            if r > best + (1.0 if forward > 0 else 0.0):
                best, best_at = r, np.array([eye[0], y, z])
    return best_at


def rim_state(cockpit, tris, names):
    """The widest gap in the steering wheel's rim (degrees), how far it is from a circle about its anchor and axis, and
    the least room around it. The rim is measured on its own triangles, not on where it should be."""
    centre, axis, r = np.array(cockpit["wheel"], float), np.array(cockpit["wheel_axis"], float), cockpit["wheel_r"]
    axis /= np.linalg.norm(axis)
    side = np.cross(axis, [0.0, 1.0, 0.0])
    side /= np.linalg.norm(side)
    up = np.cross(side, axis)
    wheel = np.char.find(names, "cabin_wheel") >= 0
    p = tris[wheel & (names == "car_trim_cabin_wheel")].reshape(-1, 3) - centre
    far = np.hypot(p @ side, p @ up)
    on = far > r * 0.80
    if not on.any():
        return 360.0, r, 0.0
    a = np.sort(np.degrees(np.arctan2(p @ up, p @ side))[on])
    gap = float(np.diff(np.r_[a, a[0] + 360.0]).max())
    # The outermost point of the rim in each twelfth of the turn: the same distance all round on a round wheel.
    twelfth = ((np.degrees(np.arctan2(p @ up, p @ side)) % 360.0) // 30).astype(int)
    outer = [far[on & (twelfth == k)].max() for k in range(12) if (on & (twelfth == k)).any()]
    solid = tris[~wheel & ~np.char.startswith(names, "car_glass")]
    rim = [centre + r * (np.cos(b) * side + np.sin(b) * up) for b in np.linspace(0, 2 * np.pi, 24, endpoint=False)]
    near = solid[np.linalg.norm(solid.mean(1) - centre, axis=1) < 0.25]
    return gap, float(max(outer) - min(outer)), min(float(point_tri_distance(q, near).min()) for q in rim)


def _samples(tris, px):
    """Points on the triangles, close enough to fill a grid of `px`."""
    a, b, c = tris[:, 0].astype(float), tris[:, 1].astype(float), tris[:, 2].astype(float)
    e = np.maximum(np.maximum(np.linalg.norm(b - a, axis=1), np.linalg.norm(c - b, axis=1)), np.linalg.norm(a - c, axis=1))
    n = np.clip(np.ceil(e / (px * .5)).astype(int), 1, 48)
    out = []
    for k in np.unique(n):
        m = n == k
        i, j = np.meshgrid(np.arange(k + 1), np.arange(k + 1))
        ok = i + j <= k
        u, v = (i[ok] / k)[None, :, None], (j[ok] / k)[None, :, None]
        out.append((a[m][:, None] * (1 - u - v) + b[m][:, None] * u + c[m][:, None] * v).reshape(-1, 3))
    return np.concatenate(out)


def leak(tris, names, px=1 / 128.0):
    """Where the cabin shows outside its body, per direction of view (see `leak` above)."""
    cabin = np.char.find(names, "cabin") >= 0
    if not cabin.any() or cabin.all():
        return None
    cab, body = _samples(tris[cabin], px), _samples(tris[~cabin & (np.char.find(names, "impostor") < 0)], px)
    lo = np.minimum(cab.min(0), body.min(0)) - px
    dim = np.ceil((np.maximum(cab.max(0), body.max(0)) - lo) / px).astype(int) + 2
    out = {}
    for name, ax, sign in (("top", 1, 1), ("right", 0, 1), ("left", 0, -1), ("front", 2, -1), ("back", 2, 1)):
        o = [i for i in range(3) if i != ax]

        def far(p):
            g = np.full((dim[o[0]], dim[o[1]]), -np.inf)
            c = ((p[:, o] - lo[o]) / px).astype(int)
            np.maximum.at(g, (c[:, 0], c[:, 1]), sign * p[:, ax])
            return g
        c, b = far(cab), np.pad(far(body), 1, constant_values=-np.inf)
        near = np.max([b[1 + i:b.shape[0] - 1 + i, 1 + j:b.shape[1] - 1 + j] for i in (-1, 0, 1) for j in (-1, 0, 1)], 0)
        out[name] = int((np.isfinite(c) & (c > near + LEAK_AIR)).sum())
    return out


def check(path, verbose=False):
    cockpit, tris, names = load(path)
    if not cockpit or "eye" not in cockpit:
        return None
    eye = np.array(cockpit["eye"], float)
    glass = np.char.startswith(names, "car_glass")
    # The tank's room (turret.py) is drawn alone and only from inside: its windows are holes, and it may stand out of the body.
    own = np.char.endswith(names, "_inside")
    room_only = bool(own.any())
    if room_only:
        tris, names, glass = tris[own], np.char.replace(np.char.replace(names[own], "_inside", ""), "_turret", ""), glass[own]
    solid = ~glass
    # --- the room around the eye
    dist = point_tri_distance(eye, tris[solid])
    i = int(np.argmin(dist))
    near, near_what = float(dist[i]), names[solid][i]
    # --- the windscreen: a fan ahead, and the line straight ahead from 30 down to 30 up
    fan = [direction(np.radians(y), np.radians(p)) for y in (-24, -12, 0, 12, 24) for p in (-9, -3, 3, 9)]
    _, hit = first_hits(eye, fan, tris)
    through = float(np.mean([glass[h] if h >= 0 else room_only for h in hit]))
    pitches = np.arange(-30, 31, 2)
    # The wheel's own rim crosses this line in most cars: it is left out, the line is about the windscreen's frame.
    frame = np.char.find(names, "cabin_wheel") < 0
    _, hit = first_hits(eye, [direction(0.0, np.radians(p)) for p in pitches], tris[frame])
    open_at = [int(p) for p, h in zip(pitches, hit) if (glass[frame][h] if h >= 0 else room_only)]
    lo, hi = (min(open_at), max(open_at)) if open_at else (None, None)
    level_t, level_hit = first_hits(eye, [direction(0.0, 0.0)], tris[frame])
    level_what = names[frame][level_hit[0]] if level_hit[0] >= 0 else "nothing"
    # --- the steering wheel's rim
    seen = sunk = None
    gap = oval = room = 0.0
    if "wheel" in cockpit and "wheel_axis" in cockpit:
        centre, axis, r = np.array(cockpit["wheel"], float), np.array(cockpit["wheel_axis"], float), cockpit["wheel_r"]
        axis /= np.linalg.norm(axis)
        side = np.cross(axis, [0.0, 1.0, 0.0])
        side /= np.linalg.norm(side)
        up = np.cross(side, axis)
        rim = [centre + r * (np.cos(a) * side + np.sin(a) * up) for a in np.linspace(0, 2 * np.pi, 24, endpoint=False)]
        wheel = np.char.find(names, "cabin_wheel") >= 0
        other = solid & ~wheel
        seen_n = sunk_n = 0
        for p in rim:
            # Seen: nothing but the wheel itself and glass between the eye and the rim point.
            d = p - eye
            length = np.linalg.norm(d)
            t, _ = first_hits(eye, [d / length], tris[other])
            seen_n += t[0] > length - 0.004
            # Sunk: from the hub the rim point is behind other metal (the dash, the door, the body).
            d = p - centre
            t, _ = first_hits(centre + axis * 0.004, [d / np.linalg.norm(d)], tris[other])
            sunk_n += t[0] < r - 0.003
        seen, sunk = seen_n / len(rim), sunk_n / len(rim)
        gap, oval, room = rim_state(cockpit, tris, names)
    flags = []
    if near < CLEAR:
        flags.append("eye %.3f from %s" % (near, near_what))
    if lo is None or not (lo <= 0 <= hi):
        flags.append("level looks at %s" % level_what)
    elif hi < 4:
        flags.append("glass ends %d deg over level" % hi)
    if sunk:
        flags.append("wheel %.0f%% in the body" % (sunk * 100))
    if gap > GAP:
        flags.append("a gap of %.0f degrees in the wheel's rim" % gap)
    if oval > OVAL:
        flags.append("wheel out of round by %.4f" % oval)
    if seen is not None and room < ROOM:
        flags.append("wheel %.4f from something" % room)
    if seen is not None and seen < 0.5:
        flags.append("wheel %.0f%% seen" % (seen * 100))
    fit = None if room_only else leak(tris, names)
    if fit and max(fit[k] for k in ("top", "right", "left", "front")) > LEAK_MAX:
        flags.append("cabin outside the body: %s" % ", ".join("%s %d" % (k, v) for k, v in fit.items() if v > LEAK_MAX))
    if fit and fit["back"] > LEAK_BACK:
        flags.append("cabin shows %d behind" % fit["back"])
    row = {"leak": fit, "near": near, "near_what": near_what, "through": through, "lo": lo, "hi": hi, "level": level_what,
           "seen": seen, "sunk": sunk, "gap": gap, "oval": oval, "room": room, "flags": flags, "eye": eye.tolist()}
    if verbose:
        print(json.dumps(row, indent=1))
    return row


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("cars", nargs="*", type=int, help="car numbers (default: all)")
    parser.add_argument("--dir", default=CARS)
    parser.add_argument("--verbose", action="store_true")
    args = parser.parse_args()
    paths = sorted(glob.glob(os.path.join(args.dir, "car_*.glb")))
    if args.cars:
        paths = [p for p in paths if int(os.path.basename(p)[4:7]) in args.cars]
    bad = 0
    with ProcessPoolExecutor(max(1, min(8, (os.cpu_count() or 2) // 3))) as pool:
        rows = list(pool.map(check, paths, [args.verbose] * len(paths)))
    for path, row in zip(paths, rows):
        if row is None:
            continue
        number = os.path.basename(path)[4:7]
        screen = "none" if row["lo"] is None else "%+d..%+d" % (row["lo"], row["hi"])
        print("%s near %.3f %-28s screen %-8s fan %3.0f%% wheel seen %s sunk %s gap %3.0f oval %.4f room %.4f leak %s %s" % (
            number, row["near"], row["near_what"][4:], screen, row["through"] * 100,
            "-" if row["seen"] is None else "%3.0f%%" % (row["seen"] * 100),
            "-" if row["sunk"] is None else "%3.0f%%" % (row["sunk"] * 100), row["gap"], row["oval"], row["room"],
            "-" if not row["leak"] else "%d/%d" % (max(row["leak"][k] for k in ("top", "right", "left", "front")), row["leak"]["back"]),
            ("  ! " + "; ".join(row["flags"])) if row["flags"] else ""))
        bad += bool(row["flags"])
    print("%d flagged" % bad)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
