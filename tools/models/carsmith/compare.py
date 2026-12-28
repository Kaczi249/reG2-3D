#!/usr/bin/env python3
"""A model seen from straight above beside its sprite, at the sprite's scale: where the drawing and the model part.

    python3 tools/models/carsmith/compare.py out.png 8,42,70 [--cars build/carsmith] [--atlases build/atlases] [--scale 4]

Three pictures a car, nose down as the sprite is stored: the sprite, the model (paint lit from above, glass dark), and
the sprite with the model's edges drawn over it (cyan: glass, yellow: the outline, magenta: the roof rail and the
creases of the body). No Blender: a z-buffer in numpy.
"""
import argparse
import json
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
TONE = [("emblem", None), ("glass", (22, 26, 34)), ("tyre", (14, 14, 16)), ("lamp_rear", (190, 40, 40)), ("lamp", (250, 240, 200)), ("chrome", (205, 205, 215)),
        ("rim", (150, 150, 155)), ("bumper", (60, 60, 64)), ("trim", (40, 38, 38)), ("canvas", (70, 80, 60)), ("beacon_red", (230, 30, 30)),
        ("beacon_blue", (40, 80, 240)), ("roofsign", (250, 220, 110)), ("paint", (196, 140, 84))]


def load(path):
    data = open(path, "rb").read()
    n = struct.unpack_from("<I", data, 12)[0]
    js, blob = json.loads(data[20:20 + n]), data[28 + n:]

    def view(i, comps, dtype):
        a = js["accessors"][i]
        bv = js["bufferViews"][a["bufferView"]]
        off, stride = bv.get("byteOffset", 0) + a.get("byteOffset", 0), bv.get("byteStride") or 0
        if stride and stride != np.dtype(dtype).itemsize * comps:
            raw = np.frombuffer(blob, np.uint8, stride * a["count"], off).reshape(a["count"], stride)[:, :np.dtype(dtype).itemsize * comps]
            return np.ascontiguousarray(raw).view(dtype).reshape(a["count"], comps)
        return np.frombuffer(blob, dtype, a["count"] * comps, off).reshape(a["count"], comps)
    out = []
    for mesh in js["meshes"]:
        for prim in mesh["primitives"]:
            name = js["materials"][prim["material"]].get("name", "")
            if "cabin" in name:
                continue
            p = view(prim["attributes"]["POSITION"], 3, "<f4")
            acc = js["accessors"][prim["indices"]]
            idx = view(prim["indices"], 1, {5123: "<u2", 5125: "<u4", 5121: "<u1"}[acc["componentType"]]).reshape(-1, 3)
            out.append((name, p[idx]))
    return out


def top(model, w, h, px):
    """(rgb, class) of the model from above: w x h pixels, px pixels a cell, the nose (-z) at the bottom."""
    depth = np.full((h, w), -1e9)
    rgb = np.zeros((h, w, 3))
    cls = np.zeros((h, w), int)
    for name, tris in model:
        key, tone = next(((k, t) for k, t in TONE if k in name), ("paint", TONE[-1][1]))
        if tone is None:
            continue
        kind = {"glass": 2, "paint": 1}.get(key, 3)
        n = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
        x = tris[..., 0] * px + w / 2.0
        y = h / 2.0 + tris[..., 2] * px          # the picture's row 0 is the tail
        y = h - y
        for t in range(len(tris)):
            x0, x1 = int(max(np.floor(x[t].min()), 0)), int(min(np.ceil(x[t].max()), w - 1))
            y0, y1 = int(max(np.floor(y[t].min()), 0)), int(min(np.ceil(y[t].max()), h - 1))
            if x1 < x0 or y1 < y0:
                continue
            gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + .5, np.arange(y0, y1 + 1) + .5)
            ax, ay, bx, by, cx, cy = x[t, 0], y[t, 0], x[t, 1], y[t, 1], x[t, 2], y[t, 2]
            d = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
            if abs(d) < 1e-9:
                continue
            u = ((by - cy) * (gx - cx) + (cx - bx) * (gy - cy)) / d
            v = ((cy - ay) * (gx - cx) + (ax - cx) * (gy - cy)) / d
            inside = (u >= -1e-4) & (v >= -1e-4) & (u + v <= 1 + 1e-4)
            if not inside.any():
                continue
            hgt = u * tris[t, 0, 1] + v * tris[t, 1, 1] + (1 - u - v) * tris[t, 2, 1]
            sub = depth[y0:y1 + 1, x0:x1 + 1]
            win = inside & (hgt > sub)
            if not win.any():
                continue
            sub[win] = hgt[win]
            shade = (.42 + .58 * abs(n[t, 1]) ** 1.5) if kind == 1 else 1.0
            rgb[y0:y1 + 1, x0:x1 + 1][win] = np.array(tone) * shade
            cls[y0:y1 + 1, x0:x1 + 1][win] = kind
    return rgb, cls, depth


def main():
    from PIL import Image, ImageDraw
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("out")
    ap.add_argument("ids")
    ap.add_argument("--cars", default=os.path.join(ROOT, "build", "carsmith"))
    ap.add_argument("--atlases", default=os.path.join(ROOT, "build", "atlases"))
    ap.add_argument("--scale", type=int, default=4, help="pixels per art pixel")
    a = ap.parse_args()
    atlas = json.load(open(os.path.join(a.atlases, "car_body.json")))
    first, pages, tiles = {}, {}, []
    for e in atlas["sprites"]:
        first.setdefault(e["index"], e)
    for car in [int(x) for x in a.ids.split(",")]:
        spec = json.load(open(os.path.join(ROOT, "tools", "specs", "cars", "car_spec_%03d.json" % car)))
        e = first[spec["sprite"]]
        page = atlas["sheet"] if not e["page"] else atlas["sheet"].replace(".png", "_%d.png" % (e["page"] + 1))
        if page not in pages:
            pages[page] = Image.open(os.path.join(a.atlases, page)).convert("RGBA")
        r, k = spec["art_rect"], a.scale
        art = pages[page].crop((e["x"] + r[0], e["y"] + r[1], e["x"] + r[2], e["y"] + r[3]))
        w, h = art.width * k, art.height * k
        px = k * spec["art_px"][1] / (spec["size_px"][1] / 64.0)
        rgb, cls, depth = top(load(os.path.join(a.cars, "car_%03d.glb" % car)), w, h, px)
        big = art.resize((w, h), Image.NEAREST)
        base = Image.new("RGBA", (w, h), (96, 98, 108, 255))
        base.alpha_composite(big)
        model = np.where(cls[..., None] > 0, rgb, (96, 98, 108)).astype(np.uint8)
        over = np.array(base.convert("RGB"))
        edge = lambda m: m & ~(np.roll(m, 1, 0) & np.roll(m, -1, 0) & np.roll(m, 1, 1) & np.roll(m, -1, 1))
        gy, gx = np.gradient(np.where(cls == 1, depth, 0.0))
        steep = (cls == 1) & (np.hypot(gx, gy) * px > 1.6)      # the paint's walls: rails, valleys, the fall of the flanks
        over[edge(steep)] = (255, 60, 255)
        over[edge(cls == 2)] = (0, 255, 255)
        over[edge(cls > 0)] = (255, 255, 0)
        tile = Image.new("RGB", (3 * w + 40, h + 30), (96, 98, 108))
        for i, im in enumerate((base.convert("RGB"), Image.fromarray(model), Image.fromarray(over))):
            tile.paste(im, (10 + i * (w + 10), 24))
        ImageDraw.Draw(tile).text((10, 6), "%d %s" % (car, spec["name"]), fill=(255, 255, 255))
        tiles.append(tile)
    sheet = Image.new("RGB", (sum(t.width for t in tiles), max(t.height for t in tiles)), (96, 98, 108))
    x = 0
    for t in tiles:
        sheet.paste(t, (x, 0))
        x += t.width
    sheet.save(a.out)


if __name__ == "__main__":
    main()
