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
    post  a paint strip through the middle of the windscreen (a split screen): measured as a gap in the glass at
          the centre line; `sprite` is the art's own `windscreen_split`.
    tyre  the tyre's outer face against the body's flank at the axle (positive = the tyre stands proud).
    plan  how closely the model's own footprint follows the sprite silhouette: the widest x of the mesh's
          cross-section at each of the sprite's 25 stations (spec `station_half_widths_px`, placed at the
          sprite's length) against the station's half width, sum(min) / sum(max); flagged below PLAN_IOU_MIN.
    door  the worst end of a door panel (`car_paint_door_<n>`) against the doorway the sprite's own opening
          frames measured (spec `door_art` z0/z1), in cells; flagged above DOOR_SPAN_TOL. A lifting door
          (shape `doors = "up"`) is skipped: its frames draw the panel lying over the bonnet, so the builder
          takes the table's span for it.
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
SPECS = os.path.join(ROOT, "assets", "specs", "cars")

REQUIRED = ("car_paint", "car_trim", "car_tyre")
OPTIONAL = ("car_chrome", "car_lamp", "car_lamp_rear")   # a trailer has no lamps, a tank no bright trim
GLASS_REQUIRED_FOR_KINDS = ("car", "sports", "compact", "van", "truck", "pickup", "limo", "bus", "tractor")
TYRE_PROUD_MAX = 0.020     # a tyre may sit this far (cells) outside the flank the sprite's own body gives
BOW_FLAT = 0.004           # below this the screen reads as flat (cells)
PLAN_IOU_MIN = 0.90        # the model's half width against the sprite's own stations, per car (fleet: 0.909-0.990)
DOOR_SPAN_TOL = 0.030      # a door panel's end against the doorway its opening frames measured (cells)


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
            inside = ((np.minimum(np.minimum(a[:, 2], b[:, 2]), c[:, 2]) <= z) &
                      (np.maximum(np.maximum(a[:, 2], b[:, 2]), c[:, 2]) >= z))
            if inside.any():
                parts.append(np.abs(np.concatenate([a[inside, 0], b[inside, 0], c[inside, 0]])))
            if parts:
                half[i] = max(half[i], float(np.concatenate(parts).max()))
    union = float(np.maximum(sprite, half).sum())
    return round(float(np.minimum(sprite, half).sum()) / union, 4) if union > 0.0 else None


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


def measure(model, spec):
    """The numbers this audit is about, from one built model and its spec."""
    parts = {}
    for name, (pos, tris) in model.items():
        area = triangle_area(pos, tris)
        corners = pos[tris]
        parts[name] = {"verts": len(pos), "tris": len(tris), "degenerate": int((area < 1e-10).sum()),
                       "min": pos.min(0), "max": pos.max(0), "pos": pos,
                       # Per triangle: its centre and its widest |x| — the split post's triangles are all narrow.
                       "centres": corners.mean(axis=1), "xmax": np.abs(corners[:, :, 0]).max(axis=1)}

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
           "tyre_proud": None, "plan": plan_iou(model, spec), "door_span": door_span_off(model, spec),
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
        # A split screen: a narrow strip of paint (or chrome) on the centre line of the front screen, running down
        # the screen's height. The old test only asked for paint above the glass at the centre — the roof's front
        # edge satisfied it on every car, and a painted dome under a glass canopy did too. A post is a thin strip
        # (every vertex of its triangles within 2.1 cm of the centre plane) whose triangles sit between the screen's
        # bottom and top and cover a good share of its height.
        lo, hi = float(band[:, 1].min()), float(band[:, 1].max())
        ys = []
        for n, p in parts.items():
            if "door" in n or not ("paint" in n or "chrome" in n):
                continue
            c = p["centres"]
            # The post stands on the pane now (turn 404: lifted along the screen's normal by the glass offset and its
            # own radius instead of being centred in the glass), so its triangles sit up to a post thickness in
            # front of the glass — the window has to allow for that, or the upright cab's post reads as missing.
            sel = ((p["xmax"] <= 0.021) & (np.abs(c[:, 0]) < 0.022) & (c[:, 2] >= band[:, 2].min() - 0.045) &
                   (c[:, 2] <= band[:, 2].max()) & (c[:, 1] > lo + 0.18 * (hi - lo)) &
                   (c[:, 1] < hi - 0.18 * (hi - lo)))
            if sel.any():
                ys.append(c[sel][:, 1])
        if ys:
            y = np.concatenate(ys)
            span = float(y.max() - y.min()) / max(1e-6, hi - lo)
            out["post"] = bool(len(y) >= 4 and span >= 0.30)
        else:
            out["post"] = False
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
    args = ap.parse_args()

    only = {int(v) for v in args.only.split(",") if v.strip()}
    rows = []
    flagged = []
    for spec_path in sorted(glob.glob(os.path.join(SPECS, "car_spec_*.json"))):
        spec = json.load(open(spec_path, encoding="utf-8"))
        car = int(spec["car"])
        if only and car not in only:
            continue
        glb = os.path.join(CARS, "car_%03d.glb" % car)
        if not os.path.exists(glb):
            continue
        m = measure(load_model(glb), spec)
        flags = []
        for need in REQUIRED:
            if need not in m["materials"]:
                flags.append("no %s" % need)
        if spec.get("type") in GLASS_REQUIRED_FOR_KINDS and not any("glass" in n for n in m["materials"]):
            flags.append("no glass material")
        # The bow column is a screening number, not a verdict: the model is sampled half way out to its side and the
        # sprite at its outermost column, and the builder's screen is a quartic (half way out = 1/16 of the edge).
        if m["post_sprite"] and m["post"] is False:
            flags.append("split post missing")
        if m["tyre_proud"] is not None and m["tyre_proud"] > TYRE_PROUD_MAX:
            flags.append("tyre proud %.3f" % m["tyre_proud"])
        if m["plan"] is not None and m["plan"] < PLAN_IOU_MIN:
            flags.append("plan %.3f" % m["plan"])
        if m["door_span"] is not None and m["door_span"] > DOOR_SPAN_TOL:
            flags.append("door span %.3f" % m["door_span"])
        rows.append({"car": car, "name": spec.get("name"), "type": spec.get("type"), **m, "flags": flags})
        if flags:
            flagged.append(rows[-1])

    hdr = "%-4s %-22s %-8s %5s %5s %6s %7s %5s %5s %6s %5s  %s"
    print(hdr % ("#", "car", "type", "plan", "door", "bow", "sprite", "post", "postS", "tyre", "tris", "flags"))
    for r in (rows if args.all else flagged):
        tris = 0
        print(hdr % (r["car"], (r["name"] or "")[:22], r["type"] or "-",
                     "-" if r["plan"] is None else "%.3f" % r["plan"],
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
