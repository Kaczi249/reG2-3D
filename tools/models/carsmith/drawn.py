"""The size a car is drawn at.

The car table's `w`/`h` (spec `size_px`) is the box the game collides, not the picture: 20 sprites are drawn a pixel or
more wider or longer than their box (the A-Type by 6), and the original game drew them so, overhanging it. The hull is
laid out in the box (hull.py, styles.py: every measure is a share of it), so the finished model is stretched from the
box to the drawn picture here - one place, after the shape is made - and the model says its plan in the node's
`extras.plan` (cells, width and length), which the renderer projects the sprite with instead of the table's box.

The hot dog dummy with the small box (26) shares its big sister's sprite and the game draws it as large as her, so it is
built from her measures (`measures`) and needs no stretch.
"""
import json
import os

import numpy as np

SPECS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "specs", "cars")
SISTER = {26: 23}       # one sprite, drawn at one size, but a collision box of two thirds in the car table


def measures(spec, folder=SPECS):
    """The spec a car is built from: its own, or its sister's where only the box of the car table is smaller."""
    if spec["car"] not in SISTER:
        return spec
    with open(os.path.join(folder, "car_spec_%03d.json" % SISTER[spec["car"]])) as f:
        return dict(json.load(f), car=spec["car"], name=spec["name"], sprite=spec["sprite"])


def stretch(spec):
    """(x, z) factors from the table's box to the drawn picture."""
    if not spec.get("art_px"):
        return 1.0, 1.0
    return spec["art_px"][0] / 2.0 / spec["size_px"][0], spec["art_px"][1] / 2.0 / spec["size_px"][1]


def plan(spec):
    """Width and length of the drawn car, in cells."""
    sx, sz = stretch(spec)
    return [round(spec["size_px"][0] * sx / 64.0, 6), round(spec["size_px"][1] * sz / 64.0, 6)]


def as_drawn(spec):
    """The spec with its box replaced by the drawn picture: what the finished model is checked against."""
    spec = measures(spec)
    sx, sz = stretch(spec)
    if sx == 1.0 and sz == 1.0:
        return spec
    s = dict(spec)
    s["size_px"] = [spec["size_px"][0] * sx, spec["size_px"][1] * sz]
    if spec.get("row_half_widths_px"):
        s["row_half_widths_px"] = [w * sx for w in spec["row_half_widths_px"]]
    if spec.get("station_half_widths_px"):
        s["station_half_widths_px"] = [[i, w * sx] for i, w in spec["station_half_widths_px"]]
    if spec.get("cells_per_px"):
        s["cells_per_px"] = [spec["cells_per_px"][0] * sx, spec["cells_per_px"][1] * sz]
    return s


def _hubs(z):
    """The axle each point of the wheels belongs to: its z."""
    order = np.argsort(z)
    cuts = np.where(np.diff(z[order]) > .012)[0] + 1
    out = np.empty_like(z)
    for part in np.split(order, cuts):
        out[part] = (z[part].min() + z[part].max()) / 2
    return out


def apply(mesh, spec):
    """Stretches the finished mesh to the drawn picture. Wheels move with their axle and stay round, the steering
    wheel likewise; lengths the model states (door hinges, slides, folds) follow."""
    sx, sz = stretch(spec)
    mesh.plan = plan(spec)
    if sx == 1.0 and sz == 1.0:
        return
    import interior
    wheel = interior.wheel_of(mesh)
    k = np.array([sx, 1.0, sz])
    round_parts = [n for n in mesh.parts if "car_tyre" in n or "car_rim" in n]
    if sz != 1.0 and round_parts:
        zs = np.concatenate([p[:, 2] for n in round_parts for p, _, _ in mesh.parts[n]])
        hub = _hubs(zs)
        at = 0
    for name, chunks in mesh.parts.items():
        for i, (p, n, u) in enumerate(chunks):
            q = p * k
            m = n
            if name in round_parts:
                if sz != 1.0:
                    h = hub[at:at + len(p)]
                    at += len(p)
                    q[:, 2] = p[:, 2] + (sz - 1.0) * h
                m = n / [sx, 1.0, 1.0]
            else:
                m = n / k
            chunks[i] = (q, m / np.maximum(np.linalg.norm(m, axis=1, keepdims=True), 1e-9), u)
    for key, p in mesh.anchors.items():
        mesh.anchors[key] = p * k
    interior.round_wheel(mesh, wheel)
    for e in mesh.extras.values():
        if "hinge_x" in e:
            e["hinge_x"] = float(e["hinge_x"]) * sx
        for key in ("slide", "fold"):
            if isinstance(e.get(key), float):
                e[key] = e[key] * sz


def of_glb(spec, path):
    """The spec a built model is checked against: as drawn when the file states its plan, the table's box for an
    older file that does not."""
    import struct
    with open(path, "rb") as f:
        head = f.read(20)
        js = json.loads(f.read(struct.unpack_from("<I", head, 12)[0]))
    said = any("plan" in (n.get("extras") or {}) for n in js.get("nodes", []))
    return as_drawn(spec) if said else spec
