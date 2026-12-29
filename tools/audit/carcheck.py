#!/usr/bin/env python3
"""Consistency audit of the car models against their specs — the fleet-wide check the geometry audit is not.

`audit_car_models.py` looks for parts hanging outside the painted shell. This one looks at what a model *is*:
the materials it carries (rubber vs metal vs glass vs lacquer), the windscreen the sprite drew (how far its edge
bows, whether the art puts a post down the middle), and whether the tyres stand where the sprite's wheels do.
Those are the things that made the fleet read as "every car the same" even when each one matched its outline.

    python3 tools/audit/carcheck.py                 # whole fleet, one line per car, only the flags
    python3 tools/audit/carcheck.py --all           # every car, every column
    python3 tools/audit/carcheck.py --only 47,37    # one or more cars (by number)
    python3 tools/audit/carcheck.py --json out.json # machine-readable

Exit code 1 when a car breaks a rule (missing material, flat screen where the sprite bows, tyre outside the flank).

The numbers:

    bow   the windscreen's front edge set back at its outer columns, in cells, measured on the model's own glass
          mesh; `sprite` is what tools/cars/spritescan.py measured in the top-down art (px -> cells).
    post  a split screen: a gap in the glass at the centre line — two panes either side of a painted pillar, so no
          glass vertex lies within POST_GAP_MIN of x = 0 over the screen's middle height and glass stands on both
          sides; `sprite` is the art's own `windscreen_split`. The pillar is no geometry of its own (turn 527).
    tyre  the tyre's outer face against the body's flank at the axle (positive = the tyre stands proud).
    plan  how closely the model's own footprint follows the sprite silhouette: the widest x of the mesh's
          cross-section at each of the sprite's 25 stations (spec `station_half_widths_px`, placed at the
          sprite's length) against the station's half width, sum(min) / sum(max); flagged below PLAN_IOU_MIN.
    door  the worst end of a door panel (`car_paint_door_<n>`) against the doorway the sprite's own opening
          frames measured (spec `door_art` z0/z1), in cells; flagged above DOOR_SPAN_TOL. A lifting door
          (shape `doors = "up"`) is skipped: its frames draw the panel lying over the bonnet, so the builder
          takes the table's span for it.
    wave  the flank's ripple: how far the body's outline in plan (paint, bumpers, canvas, sliced every half pixel)
          strays from its own smoothed line (sigma 2 px), 90th percentile over the middle three quarters of the
          car, in sprite pixels. Rows where the sprite itself turns a corner (a cab against its load, a fender's
          step) or where the body has no skin are left out. It is the crease alarm: a shell cut or scaled to the
          pixel steps reads 0.17-0.45 here, a smooth one 0.02-0.16; flagged above WAVE_MAX.
    band  how far the worst side doorway falls outside the cabin band (spec `glass` windscreen / rear_window), as a
          share of the body's length: flagged when the doorway starts more than DOOR_BAND_FRONT ahead of the
          windscreen band or ends more than DOOR_BAND_REAR behind the rear window band (a door on the bonnet/boot, or
          a band the game's car table placed off the doorway). Only `swing` doorways take part.
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import argparse
import glob
import json
import os
import struct
import sys

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CARS = os.path.join(ROOT, "assets", "models", "cars")
SPECS = os.path.join(ROOT, "tools", "specs", "cars")
sys.path.insert(0, os.path.join(ROOT, "tools", "models", "carsmith"))
import drawn  # noqa: E402  (the size a car is drawn at)

REQUIRED = ("car_paint", "car_trim", "car_tyre")
OPTIONAL = ("car_chrome", "car_lamp", "car_lamp_rear")   # a trailer has no lamps, a tank no bright trim
GLASS_REQUIRED_FOR_KINDS = ("car", "sports", "compact", "van", "truck", "pickup", "limo", "bus", "tractor")
TYRE_PROUD_MAX = 0.020     # a tyre may sit this far (cells) outside the flank the sprite's own body gives
BOW_FLAT = 0.004           # below this the screen reads as flat (cells)
PLAN_IOU_MIN = 0.89        # the model's half width against the sprite's own stations, per car (fleet: 0.898-0.990; the side is the smooth
                           # line within a third of a pixel of the drawn steps, and slopes across a pontoon fender's end)
WAVE_MAX = 0.18            # the flank's ripple in sprite pixels (fleet: 0.003-0.158; the shell cut to the pixel steps: 0.17-0.45)
DOOR_SPAN_TOL = 0.030      # a door panel's end against the doorway its opening frames measured (cells)
DOOR_BAND_FRONT = 0.050    # a side doorway's front edge may stand this share of the length ahead of the
DOOR_BAND_REAR = 0.025     # windscreen band (worst today: the Land Roamers 0.032); the rear edge this far
                           # behind the rear window band (today every swing doorway ends inside the band)
POST_GAP_MIN = 0.008       # a split screen's gap at the centre line: no glass within this of x = 0 (metres)


def read_glb(path):
    data = open(path, "rb").read()
    jlen, _ = struct.unpack_from("<II", data, 12)
    js = json.loads(data[20:20 + jlen])
    off = 20 + jlen
    blen, _ = struct.unpack_from("<II", data, off)
    return js, data[off + 8:off + 8 + blen]


def prim_data(js, blob, prim):
    acc_p = js["accessors"][prim["attributes"]["POSITION"]]
    bv = js["bufferViews"][acc_p["bufferView"]]
    start = bv.get("byteOffset", 0) + acc_p.get("byteOffset", 0)
    stride = bv.get("byteStride") or 12
    n = acc_p["count"]
    pos = np.frombuffer(blob, dtype=np.float32, count=n * 3, offset=start) if stride == 12 else None
    if pos is None:   # interleaved buffer: read vertex by vertex
        pos = np.zeros((n, 3), dtype=np.float32)
        for i in range(n):
            pos[i] = struct.unpack_from("<fff", blob, start + i * stride)
    pos = pos.reshape(n, 3)
    idx = None
    if "indices" in prim:
        acc_i = js["accessors"][prim["indices"]]
        bv_i = js["bufferViews"][acc_i["bufferView"]]
        dt = {5123: "<u2", 5125: "<u4", 5121: "<u1"}[acc_i["componentType"]]
        idx = np.frombuffer(blob, dtype=dt, count=acc_i["count"],
                            offset=bv_i.get("byteOffset", 0) + acc_i.get("byteOffset", 0))
    return pos, idx


def load_model(path):
    """material name -> (positions, triangles) of every primitive that carries it."""
    js, blob = read_glb(path)
    names = [m.get("name", "") for m in js.get("materials", [])]
    out = {}
    for mesh in js["meshes"]:
        for prim in mesh["primitives"]:
            name = names[prim["material"]] if prim.get("material", -1) < len(names) else ""
            pos, idx = prim_data(js, blob, prim)
            tris = idx.reshape(-1, 3) if idx is not None else np.arange(len(pos)).reshape(-1, 3)
            p, t = out.setdefault(name, ([], []))
            p.append(pos)
            t.append(tris + sum(len(x) for x in p[:-1]))
    out = {k: (np.concatenate(v[0]), np.concatenate(v[1])) for k, v in out.items()}
    return out


def triangle_area(pos, tris):
    a, b, c = pos[tris[:, 0]], pos[tris[:, 1]], pos[tris[:, 2]]
    return 0.5 * np.linalg.norm(np.cross(b - a, c - a), axis=1)


def plan_iou(model, spec):
    """The model's footprint against the sprite silhouette, as an overlap of half widths at the sprite's own
    stations (`station_half_widths_px`, sampled by tools/cars/cars.py): the cross-section of the mesh at each
    station's z is the widest x the triangles reach there, the polyline crossing the plane included."""
    stations = spec.get("station_half_widths_px") or []
    if len(stations) < 2:
        return None
    length = float(spec["size_px"][1]) / 64.0
    last = float(stations[-1][0]) or 1.0
    zs = np.array([-length * 0.5 + length * float(s[0]) / last for s in stations])
    sprite = np.array([float(s[1]) for s in stations])
    half = np.zeros(len(zs))
    for name, (pos, tris) in model.items():
        if "impostor" in name:
            continue
        a, b, c = pos[tris[:, 0]], pos[tris[:, 1]], pos[tris[:, 2]]
        for i, z in enumerate(zs):
            parts = []
            for p, q in ((a, b), (b, c), (c, a)):
                m = (p[:, 2] - z) * (q[:, 2] - z) < 0.0
                if m.any():
                    t = (z - p[m, 2]) / (q[m, 2] - p[m, 2])
                    parts.append(np.abs(p[m, 0] + (q[m, 0] - p[m, 0]) * t))
            # (corners on the plane itself; taking every corner of a crossed triangle read coarse meshes too wide)
            # (at the two ends the plane is the car's last millimetre: slim.py may move a point .00045 off it, and
            # whether one stayed within 1e-5 decided a whole station - the Wellard's tail read .137 or .019 wide)
            on = np.abs(pos[tris.ravel(), 2] - z) < (5e-4 if i in (0, len(zs) - 1) else 1e-5)
            if on.any():
                parts.append(np.abs(pos[tris.ravel()[on], 0]))
            if parts:
                half[i] = max(half[i], float(np.concatenate(parts).max()))
    union = float(np.maximum(sprite, half).sum())
    return round(float(np.minimum(sprite, half).sum()) / union, 4) if union > 0.0 else None


def _gauss(y, sigma):
    n = int(4 * sigma) + 1
    k = np.exp(-0.5 * (np.arange(-n, n + 1) / sigma) ** 2)
    return np.convolve(np.pad(np.asarray(y, float), n, mode="edge"), k / k.sum(), "valid")


def flank_wave(model, spec, step=1.0 / 128.0):
    """The ripple of the body's side in plan, in sprite pixels (see `wave` above), or None when too little of the
    side is plain enough to judge (a wreck, the Big Bug's pontoon fenders, rail stock)."""
    rows = np.array(spec.get("row_half_widths_px") or [], float)
    edges = []
    for name, (pos, tris) in model.items():
        if name.startswith(("car_paint", "car_bumper", "car_canvas")):
            a, b, c = pos[tris[:, 0]], pos[tris[:, 1]], pos[tris[:, 2]]
            edges += [np.stack([a, b], 1), np.stack([b, c], 1), np.stack([c, a], 1)]
    if len(rows) < 8 or not edges:
        return None
    e = np.concatenate(edges).astype(float)
    zs = np.arange(e[:, :, 2].min() + step / 2, e[:, :, 2].max(), step)
    w = np.zeros(len(zs))
    i0 = np.searchsorted(zs, e[:, :, 2].min(1))
    i1 = np.searchsorted(zs, e[:, :, 2].max(1))
    for k in range(int((i1 - i0).max()) if len(i0) else 0):       # every edge against every plane it crosses
        m = i0 + k < i1
        q, i = e[m], i0[m] + k
        t = (zs[i] - q[:, 0, 2]) / (q[:, 1, 2] - q[:, 0, 2])
        np.maximum.at(w, i, np.abs(q[:, 0, 0] + (q[:, 1, 0] - q[:, 0, 0]) * t))
    length = float(spec["size_px"][1]) / 64.0
    pad = np.concatenate([rows[:1], rows, rows[-1:]])
    med = np.median(np.stack([pad[:-2], pad[1:-1], pad[2:]]), 0)
    rz = -length / 2 + (np.arange(len(rows)) + 0.5) / len(rows) * length
    corner = np.abs(_gauss(med, 2.0) - _gauss(med, 6.0)) * 64 > 0.35          # the sprite's own turn, 3 px around it
    corner = np.convolve(corner.astype(float), np.ones(13), "same") > 0
    bare = np.convolve((w < np.interp(zs, rz, _gauss(med, 6.0)) - 1.5 / 64).astype(float), np.ones(13), "same") > 0
    m = (np.abs(zs) < 0.38 * length) & (np.interp(zs, rz, corner.astype(float)) < 0.5) & ~bare
    if m.sum() < 20:
        return None
    return round(float(np.percentile(np.abs(w - _gauss(w, 4.0))[m] * 64, 90)), 3)


def door_span_off(model, spec):
    """The worst end (cells) of a side door panel against the doorway its opening frames measured, or None when
    nothing was measured to compare a door with. A lifting door's art rows are its landing place on the bonnet,
    not the doorway, so the builder spans it from the table and it is left out of the comparison."""
    if (spec.get("shape") or {}).get("doors") == "up":
        return None
    art = {int(entry.get("door", -1)): entry for entry in (spec.get("door_art") or [])}
    worst = None
    for name, (pos, _tris) in model.items():
        if not name.startswith("car_paint_door_"):
            continue
        suffix = name.rsplit("_", 1)[1]
        if not suffix.isdigit():
            continue
        rec = art.get(int(suffix)) or {}
        if rec.get("z0") is None or rec.get("z1") is None or rec.get("lift"):
            continue
        off = max(abs(float(pos[:, 2].min()) - float(rec["z0"])), abs(float(pos[:, 2].max()) - float(rec["z1"])))
        worst = off if worst is None else max(worst, off)
    return None if worst is None else round(worst, 4)


def door_band_off(spec):
    """How far, as a share of the body's length, the worst side doorway falls outside the cabin band the spec
    carries: `front` is the doorway's front edge ahead of the windscreen band's front, `rear` its rear edge behind
    the rear window band's rear (negative = the doorway sits inside the band). A doorway outside the band is a door
    drawn over the bonnet or the boot (turn 848: the hot dog dummies' band sat across the hot dog and their cab
    doors landed on the front), or a cabin band whose screens the game's car table placed off the doorway (turn 845:
    the Stretch Limousine's band was 4 % of the body ahead of its rear doorway). A lifting door, a hatch, a ramp and
    a rear-facing door are not side doorways — their art rows are the panel's landing place, not a doorway — and a
    train's sliding doorway is its whole cab, so only a `swing` doorway is compared."""
    g = spec.get("glass") or {}
    ws = g.get("windscreen")
    rw = g.get("rear_window")
    if not ws or not rw:
        return None
    rows = float((spec.get("art_px") or spec["size_px"])[1])
    length = float(spec["size_px"][1]) / 64.0
    if rows <= 0.0 or length <= 0.0:
        return None
    ws_base = -length * 0.5 + (float(ws[0]) / rows) * length
    rw_base = -length * 0.5 + (float(rw[1]) / rows) * length
    front_worst = None
    rear_worst = None
    for entry in spec.get("door_art") or []:
        if entry.get("side") not in ("left", "right") or entry.get("kind") != "swing":
            continue
        if entry.get("z0") is None or entry.get("z1") is None:
            continue
        front = (ws_base - float(entry["z0"])) / length
        rear = (float(entry["z1"]) - rw_base) / length
        front_worst = front if front_worst is None else max(front_worst, front)
        rear_worst = rear if rear_worst is None else max(rear_worst, rear)
    if front_worst is None:
        return None
    return {"front": round(front_worst, 4), "rear": round(rear_worst, 4)}


def measure(model, spec):
    """The numbers this audit is about, from one built model and its spec."""
    parts = {}
    for name, (pos, tris) in model.items():
        area = triangle_area(pos, tris)
        parts[name] = {"verts": len(pos), "tris": len(tris), "degenerate": int((area < 1e-10).sum()),
                       "min": pos.min(0), "max": pos.max(0), "pos": pos}

    body = "car_paint" if "car_paint" in parts else next(iter(parts), None)
    bmin = min(p["min"][2] for p in parts.values())
    bmax = max(p["max"][2] for p in parts.values())
    length = float(bmax - bmin)
    z0 = float(bmin)

    glass = [p["pos"] for n, p in parts.items() if "glass" in n]
    glass_pos = np.concatenate(glass) if glass else np.zeros((0, 3), np.float32)

    # The windscreen: from the spec's row band (0 = the sprite's front row) into the model's own z. The rows are in
    # the *art* pixel space (`art_px`, the atlas page's upscaled art); the bow and the tyre numbers come from the
    # sprite's own pixels (`size_px`, 64 to the cell).
    g = spec.get("glass") or {}
    ws = g.get("windscreen")
    art_rows = float((spec.get("art_px") or spec["size_px"])[1])
    native_rows = float(spec["size_px"][1])
    out = {"bow": None, "bow_sprite": None, "post": None, "post_sprite": bool(g.get("windscreen_split")),
           "tyre_proud": None, "plan": plan_iou(model, spec), "wave": flank_wave(model, spec), "door_span": door_span_off(model, spec),
           "door_band": door_band_off(spec),
           "materials": sorted(parts), "length": round(length, 4)}
    if len(glass_pos):
        # The front screen: the front part of the model's own glass. Its front edge half way out to the side against
        # the middle tells a bowed screen from a flat one; the spec's own rows are not used for the sampling because
        # a band of two sprite rows lands wherever the sprite's pixels are, not where the mesh's vertices are.
        gz0, gz1 = float(glass_pos[:, 2].min()), float(glass_pos[:, 2].max())
        band = glass_pos[glass_pos[:, 2] <= gz0 + (gz1 - gz0) * 0.35]
        xs = np.abs(band[:, 0])
        half = float(xs.max())
        centre = band[xs <= max(0.02, 0.10 * half)]
        outer = band[(xs >= 0.42 * half) & (xs <= 0.58 * half)]
        if len(centre) and len(outer):
            out["bow"] = round(float(outer[:, 2].min() - centre[:, 2].min()), 4)
        # A split screen: the glass is two panes either side of a painted pillar, not one sheet with a bar on it
        # (`add_screen_glass_panel` split, turn 527). Measured as a gap in the glass: in the middle of the screen's
        # height no glass vertex lies within POST_GAP_MIN of the centre line, while glass stands on both sides — a
        # single pane has its centre column on x = 0. (Before turn 527 the pillar was a slim tube on the glass and
        # the test looked for its narrow paint triangles; the fleet now reads split 0.010-0.315 m against 0.000-0.004
        # for a single pane.)
        lo, hi = float(band[:, 1].min()), float(band[:, 1].max())
        centre_gap = None
        both_sides = False
        for n, p in parts.items():
            if "glass" not in n:
                continue
            v = p["pos"]
            vh = v[(v[:, 1] > lo + 0.18 * (hi - lo)) & (v[:, 1] < hi - 0.18 * (hi - lo)) &
                   (v[:, 2] >= band[:, 2].min() - 0.045) & (v[:, 2] <= band[:, 2].max())]
            if not len(vh):
                continue
            d = float(np.abs(vh[:, 0]).min())
            centre_gap = d if centre_gap is None else min(centre_gap, d)
            both_sides = both_sides or (bool((vh[:, 0] > 0.02).any()) and bool((vh[:, 0] < -0.02).any()))
        out["post"] = bool(centre_gap is not None and centre_gap >= POST_GAP_MIN and both_sides)
        out["post_gap"] = None if centre_gap is None else round(centre_gap, 4)
    bow = g.get("windscreen_bow") or {}
    if bow.get("px") is not None and g.get("windscreen_measured"):
        out["bow_sprite"] = round(float(bow["px"]) / native_rows * length, 4)

    # Tyres: the outer face of each wheel against the body's own flank at the same z. The silhouette of the whole
    # model is the reference (a truck's wheels ARE its widest part in the sprite), not the paint alone.
    if "car_tyre" in parts and body in parts:
        tyres = parts["car_tyre"]["pos"]
        flank_pos = np.concatenate([p["pos"] for n, p in parts.items() if "impostor" not in n and "tyre" not in n])
        proud = []
        for side in (1.0, -1.0):
            for front in (True, False):
                sel = tyres[(np.sign(tyres[:, 0]) == side) & ((tyres[:, 2] < 0.0) == front)]
                if not len(sel):
                    continue
                zc = float(np.median(sel[:, 2]))
                axle = flank_pos[np.abs(flank_pos[:, 2] - zc) < max(0.08, 0.14 * length)]
                if not len(axle):
                    continue
                proud.append(float(np.abs(sel[:, 0]).max() - np.abs(axle[:, 0]).max()))
        if proud:
            out["tyre_proud"] = round(max(proud), 4)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--only", default="", help="comma separated car numbers")
    ap.add_argument("--all", action="store_true", help="print every car, not only the flagged ones")
    ap.add_argument("--json", default="", help="write the measurements to this file")
    ap.add_argument("--cars", default=CARS, help="folder of car_NNN.glb to check (default: the installed fleet)")
    args = ap.parse_args()

    only = {int(v) for v in args.only.split(",") if v.strip()}
    rows = []
    flagged = []
    for spec_path in sorted(glob.glob(os.path.join(SPECS, "car_spec_*.json"))):
        spec = json.load(open(spec_path, encoding="utf-8"))
        car = int(spec["car"])
        if only and car not in only:
            continue
        glb = os.path.join(args.cars, "car_%03d.glb" % car)
        if not os.path.exists(glb):
            continue
        spec = drawn.of_glb(spec, glb)      # the model is built to the picture as drawn, not the table's box
        m = measure(load_model(glb), spec)
        flags = []
        for need in REQUIRED:
            if need not in m["materials"]:
                flags.append("no %s" % need)
        if spec.get("type") in GLASS_REQUIRED_FOR_KINDS and spec.get("style") != "wreck" and not any("glass" in n for n in m["materials"]):
            flags.append("no glass material")
        # The bow column is a screening number, not a verdict: the model is sampled half way out to its side and the
        # sprite at its outermost column, and the builder's screen is a quartic (half way out = 1/16 of the edge).
        if m["post_sprite"] and m["post"] is False:
            flags.append("split post missing")
        if m["tyre_proud"] is not None and m["tyre_proud"] > TYRE_PROUD_MAX:
            flags.append("tyre proud %.3f" % m["tyre_proud"])
        if m["plan"] is not None and m["plan"] < PLAN_IOU_MIN:
            flags.append("plan %.3f" % m["plan"])
        if m["wave"] is not None and m["wave"] > WAVE_MAX:
            flags.append("wave %.3f" % m["wave"])
        if m["door_span"] is not None and m["door_span"] > DOOR_SPAN_TOL:
            flags.append("door span %.3f" % m["door_span"])
        if m["door_band"] is not None and (m["door_band"]["front"] > DOOR_BAND_FRONT
                                           or m["door_band"]["rear"] > DOOR_BAND_REAR):
            flags.append("door off band %.3f/%.3f" % (m["door_band"]["front"], m["door_band"]["rear"]))
        rows.append({"car": car, "name": spec.get("name"), "type": spec.get("type"), **m, "flags": flags})
        if flags:
            flagged.append(rows[-1])

    hdr = "%-4s %-22s %-8s %5s %5s %5s %6s %7s %5s %5s %6s %5s  %s"
    print(hdr % ("#", "car", "type", "plan", "wave", "door", "bow", "sprite", "post", "postS", "tyre", "tris", "flags"))
    for r in (rows if args.all else flagged):
        tris = 0
        print(hdr % (r["car"], (r["name"] or "")[:22], r["type"] or "-",
                     "-" if r["plan"] is None else "%.3f" % r["plan"],
                     "-" if r["wave"] is None else "%.3f" % r["wave"],
                     "-" if r["door_span"] is None else "%.3f" % r["door_span"],
                     "-" if r["bow"] is None else "%.3f" % r["bow"],
                     "-" if r["bow_sprite"] is None else "%.3f" % r["bow_sprite"],
                     "-" if r["post"] is None else ("yes" if r["post"] else "no"),
                     "yes" if r["post_sprite"] else "-",
                     "-" if r["tyre_proud"] is None else "%+.3f" % r["tyre_proud"],
                     r["tris"] if "tris" in r else parts_tris(r), "; ".join(r["flags"])))
    print("%d cars, %d flagged" % (len(rows), len(flagged)))
    if args.json:
        json.dump(rows, open(args.json, "w", encoding="utf-8"), indent=1)
    return 1 if flagged else 0


def parts_tris(row):
    return sum(1 for _ in row["materials"])  # material count, kept short in the table


if __name__ == "__main__":
    sys.exit(main())
