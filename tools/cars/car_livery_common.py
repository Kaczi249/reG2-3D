"""Livery common part: what the engine repaints, and what of the sprite art is fixed.

The game paints a car in the engine: the sprite's lacquer pixels use the palette range the
style file's CARI remap table recolours (palette entries p3081..p3117).  A model therefore
must not bake the default livery's colour into the paint: the lacquer is the engine's, the
rest of the art (glass, chrome, lamps, tyres, shut lines, outlines) is the same in every
livery and belongs to the model / sheet as it is.

The vehicle atlas (tools/atlas/car_atlas.py, `atlas_pojazdy_lakiery.*`) draws every livery
variant of a sprite side by side, in the same canvas as the spec (`canvas_px`).  Comparing
the variants pixel by pixel gives the ground truth the single-sprite heuristics
(`spriteanalysis.material_posterior` paint weight, `PortCarLivery::Analyze` in the runtime)
can only guess at:

    lacquer(p)  = p is opaque and ANY variant differs from the default cell at p
    common(p)   = p is opaque and EVERY variant is identical to the default cell at p

`lacquer` is authoritative: a remap only touches lacquer palette entries, so a pixel that
changes IS lacquer.  `common` is the part common to all variants - the art that can be put
on the model unchanged.

Outputs (into --out):
    car_livery_common.rgba   raw atlas (magic "RGBA", u32 w, u32 h, w*h*4 bytes):
                             R = lacquer mask (255/0), G = common mask (255/0),
                             B = 0, A = opaque mask (255/0)
    car_livery_common.json   per-sprite index: sheet rect, sprite, cars sharing it, pixel
                             counts, variant count, the remaps and the median lacquer
                             colour of every variant (the engine's livery presets)
    car_livery_common.png    review sheet: default art | mask | common-only art | recoloured
    car_livery_specs.md      cross-check against the car specs: body_px vs lacquer,
                             materials.paint vs lacquer

    python3 tools/cars/car_livery_common.py --atlas "/path/to/atlas-pojazdy" --out /tmp/livery
    python3 tools/cars/car_livery_common.py --atlas ... --out ... --only 0,19,82

A sprite with fewer than three variants (car 4, 12, 52 have the default + one remap) leaves
lacquer pixels of untouched palette entries equal in both cells, so its `lacquerPx` is a
LOWER BOUND and the entry is flagged `"lowerBound": true`; the spec's own `body_px` is
written beside it for that case.
"""

import argparse
import json
import os
import struct

import numpy as np

MAGIC = b"RGBA"


# ----------------------------------------------------------------------------- io

def read_rgba(path):
    """Read one of our .rgba atlases: magic 'RGBA', u32 w, u32 h, RGBA rows."""
    with open(path, "rb") as f:
        magic, w, h = struct.unpack("<4sII", f.read(12))
        if magic != MAGIC:
            raise ValueError("%s: not an RGBA atlas" % path)
        data = np.frombuffer(f.read(w * h * 4), dtype=np.uint8)
    return data.reshape(h, w, 4)


def write_rgba(path, img):
    """Write an RGBA atlas in the runtime's own format (PortMipTexture::Load)."""
    h, w, c = img.shape
    assert c == 4
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", MAGIC, w, h))
        f.write(np.asarray(img, dtype=np.uint8).tobytes())


def read_png(path):
    from PIL import Image
    return np.asarray(Image.open(path).convert("RGBA"))


def write_png(path, img):
    from PIL import Image
    Image.fromarray(np.asarray(img, dtype=np.uint8), "RGBA").save(path)


# ----------------------------------------------------------------------------- masks

def group_variants(atlas_json):
    """Variant rects by sprite, the default cell (remap 0) first."""
    groups = {}
    for r in atlas_json["rects"]:
        groups.setdefault(r["sprite"], []).append(r)
    for rects in groups.values():
        rects.sort(key=lambda r: (r["remap"] != 0, r["remap"]))
    return groups


def cell(img, r):
    return img[r["y"]:r["y"] + r["h"], r["x"]:r["x"] + r["w"]]


def backdrop(cell_rgb):
    """The flat backdrop the atlas draws the cells on: the corner colour, flood filled from the border.

    The livery atlas PNG is opaque (its cells have no alpha, the backdrop is a dark solid), so the
    silhouette has to be recovered from the backdrop: what the flood fill from the cell border cannot
    reach is the car.  A dark pixel inside the art that happens to have the backdrop colour is not
    reached either, so it stays part of the car."""
    bg = np.all(cell_rgb == cell_rgb[0, 0], axis=-1)
    reach = np.zeros_like(bg)
    reach[0, :] = bg[0, :]
    reach[-1, :] = bg[-1, :]
    reach[:, 0] = bg[:, 0]
    reach[:, -1] = bg[:, -1]
    while True:
        grown = reach.copy()
        grown[1:, :] |= reach[:-1, :]
        grown[:-1, :] |= reach[1:, :]
        grown[:, 1:] |= reach[:, :-1]
        grown[:, :-1] |= reach[:, 1:]
        grown &= bg
        if (grown == reach).all():
            return reach
        reach = grown


def sprite_masks(img, rects):
    """Per-pixel masks of one sprite compared over all its livery variants."""
    base = cell(img, rects[0]).astype(np.int16)
    opaque = (base[..., 3] >= 128) & ~backdrop(base[..., :3].astype(np.uint8))
    vary = np.zeros(opaque.shape, dtype=bool)
    alpha_bad = 0
    for r in rects[1:]:
        v = cell(img, r).astype(np.int16)
        vary |= np.any(v != base, axis=-1)
        alpha_bad += int(np.count_nonzero(v[..., 3] != base[..., 3]))
    vary &= opaque
    common = opaque & ~vary
    return base.astype(np.uint8), opaque, vary, common, alpha_bad


def lacquer_colours(img, rects, vary):
    """Median RGB of the lacquer pixels per variant: the engine's repaint colour."""
    out = {}
    for r in rects:
        px = cell(img, r)[vary]
        if px.size:
            med = np.median(px[:, :3].astype(np.float32), axis=0)
            out[str(r["remap"])] = [int(round(float(v))) for v in med]
    return out


# ----------------------------------------------------------------------------- packing

def pack(sizes, width=1024):
    """Shelf-pack (w, h) rects; returns positions [(x, y)] and the sheet size."""
    pos, x, y, rowh = [], 0, 0, 0
    for w, h in sizes:
        if x + w > width:
            x, y, rowh = 0, y + rowh, 0
        pos.append((x, y))
        x += w
        rowh = max(rowh, h)
    return pos, (width, y + rowh)


# ----------------------------------------------------------------------------- review sheet

def review_sheet(entries, sheet_img):
    """Every sprite as four tiles: default art | mask | common-only art | recoloured lacquer."""
    cs = 128
    out = np.zeros((len(entries) * cs, 4 * cs, 4), dtype=np.uint8)
    for i, e in enumerate(entries):
        sx, sy, w, h = e["sheet"]
        base = sheet_img[sy:sy + h, sx:sx + w]
        lacq = base[..., 0] > 127
        common = base[..., 1] > 127
        opaque = base[..., 3] > 127
        tiles = [base]
        m = np.zeros_like(base)
        m[lacq] = (255, 60, 60, 255)
        m[common] = (60, 200, 90, 255)
        tiles.append(m)
        t = base.copy()
        t[..., 3] = np.where(common, 255, 0).astype(np.uint8)
        tiles.append(t)
        t = base.copy()
        t[lacq, 0] = 30
        t[lacq, 1] = 120
        t[lacq, 2] = 230
        tiles.append(t)
        for j, tile in enumerate(tiles):
            y0, x0 = i * cs, j * cs
            dst = out[y0:y0 + h, x0:x0 + w]
            dst[opaque] = tile[opaque]
    return out


# ----------------------------------------------------------------------------- per-car lookup

def load_meta(path):
    """Read the index car_livery_common.json written by this tool (or build()'s return value)."""
    return json.load(open(path, encoding="utf-8"))


def load_sheet(path):
    """Read the mask atlas (R = lacquer, G = common, A = opaque)."""
    return read_rgba(path)


def masks_for_car(meta, sheet, car, box=None, flip=True):
    """The lacquer and common masks of one car on the sprite's art grid, or None without variants.

    `box` is the art box inside the sprite canvas the way `atlas.art_box` crops it, (x0, y0, x1, y1):
    the livery atlas draws the whole canvas (`canvas_px`), while `spritescan.SpriteParts` works on the
    art box, so the mask is cropped by the same box.  `flip=True` turns the rows the way SpriteParts
    does (`rgb = rgb[::-1]`, row 0 = the front), which is the orientation of `parts.mask`."""
    entry = None
    for e in meta["sprites"]:
        if car in e["cars"]:
            entry = e
            break
    if entry is None:
        return None
    x, y, w, h = entry["sheet"]
    block = sheet[y:y + h, x:x + w]
    if box is not None:
        x0, y0, x1, y1 = box
        block = block[y0:y1, x0:x1]
    lacquer = block[..., 0] > 127
    common = block[..., 1] > 127
    if flip:
        lacquer = lacquer[::-1]
        common = common[::-1]
    return {"lacquer": np.ascontiguousarray(lacquer), "common": np.ascontiguousarray(common),
            "lowerBound": bool(entry.get("lowerBound")), "variants": entry.get("variants", 0)}


# ----------------------------------------------------------------------------- spec check

def spec_check(entries, specs_dir):
    rows = []
    for e in entries:
        car = e["cars"][0]
        p = os.path.join(specs_dir, "car_spec_%03d.json" % car)
        if not os.path.exists(p):
            rows.append((car, e["name"], e["lacquerPx"], e["commonPx"], None, None))
            continue
        parts = json.load(open(p, encoding="utf-8")).get("parts", {})
        rows.append((car, e["name"], e["lacquerPx"], e["commonPx"],
                     parts.get("body_px"), (parts.get("materials") or {}).get("paint")))
    return rows


def spec_report(rows):
    L = ["# Livery common part vs car specs", "",
         "| car | name | lacquer (truth) | common | spec body_px | body_px-lacq | spec mat.paint | paint-lacq |",
         "|---:|---|---:|---:|---:|---:|---:|---:|"]
    for car, name, lacq, common, body_px, paint in rows:
        if body_px is None:
            L.append("| %d | %s | %d | %d | n/a | | n/a | |" % (car, name, lacq, common))
        else:
            L.append("| %d | %s | %d | %d | %d | %+d | %d | %+d |" %
                     (car, name, lacq, common, body_px, body_px - lacq, paint, paint - lacq))
    return "\n".join(L) + "\n"


# ----------------------------------------------------------------------------- main

def build(atlas_dir, out_dir, specs_dir=None, only=None, write_atlas=True):
    jl = json.load(open(os.path.join(atlas_dir, "atlas_pojazdy_lakiery.json"), encoding="utf-8"))
    img = read_png(os.path.join(atlas_dir, jl["image"]))
    groups = group_variants(jl)
    names = {c["sprite"]: c["name"] for c in jl["cars"]}
    cars_of = {}
    for c in jl["cars"]:
        cars_of.setdefault(c["sprite"], []).append(c["car"])
    if only:
        groups = {s: r for s, r in groups.items() if any(c in only for c in cars_of.get(s, []))}

    sprites = sorted(groups)
    masks = {s: sprite_masks(img, groups[s]) for s in sprites}
    sizes = [(groups[s][0]["w"], groups[s][0]["h"]) for s in sprites]
    pos, (aw, ah) = pack(sizes)
    sheet = np.zeros((ah, aw, 4), dtype=np.uint8)
    entries = []
    for s, (x, y) in zip(sprites, pos):
        base, opaque, vary, common, alpha_bad = masks[s]
        h, w = base.shape[:2]
        block = np.zeros((h, w, 4), dtype=np.uint8)
        block[..., 0] = np.where(vary, 255, 0)
        block[..., 1] = np.where(common, 255, 0)
        block[..., 3] = np.where(opaque, 255, 0)
        sheet[y:y + h, x:x + w] = block
        rects = groups[s]
        entries.append({
            "sprite": s, "name": names.get(s, ""), "cars": cars_of.get(s, []),
            "sheet": [x, y, w, h], "size": [w, h],
            "variants": len(rects) - 1,
            "remaps": [r["remap"] for r in rects if r["remap"] != 0],
            "opaquePx": int(opaque.sum()), "lacquerPx": int(vary.sum()), "commonPx": int(common.sum()),
            "lacquerShare": round(float(vary.sum()) / max(1, int(opaque.sum())), 4),
            "alphaMismatchPx": alpha_bad,
            "lowerBound": len(rects) < 3,
            "colours": lacquer_colours(img, rects, vary),
        })

    os.makedirs(out_dir, exist_ok=True)
    meta = {"atlas": "car_livery_common.rgba", "width": aw, "height": ah,
            "channels": "R=lacquer G=common A=opaque", "sprites": entries}
    json.dump(meta, open(os.path.join(out_dir, "car_livery_common.json"), "w", encoding="utf-8"), indent=1)
    if write_atlas:
        write_rgba(os.path.join(out_dir, "car_livery_common.rgba"), sheet)
    write_png(os.path.join(out_dir, "car_livery_common.png"), review_sheet(entries, sheet))
    if specs_dir:
        rows = spec_check(entries, specs_dir)
        open(os.path.join(out_dir, "car_livery_specs.md"), "w", encoding="utf-8").write(spec_report(rows))
    return meta


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--atlas", required=True, help="folder with atlas_pojazdy_lakiery.json/.png")
    ap.add_argument("--out", required=True)
    ap.add_argument("--specs", default=None, help="assets/specs/cars (cross-check)")
    ap.add_argument("--only", default=None, help="car indices, comma separated")
    ap.add_argument("--no-atlas", action="store_true", help="skip the .rgba atlas")
    a = ap.parse_args(argv)
    only = set(int(v) for v in a.only.split(",")) if a.only else None
    meta = build(a.atlas, a.out, a.specs, only, not a.no_atlas)
    print("sprites %d, sheet %dx%d" % (len(meta["sprites"]), meta["width"], meta["height"]))
    for e in meta["sprites"]:
        print("  %-20s lacq %5d  common %5d  %2.0f%%  variants %2d%s" % (
            e["name"], e["lacquerPx"], e["commonPx"], 100 * e["lacquerShare"], e["variants"],
            "  (lower bound)" if e["lowerBound"] else ""))
    return meta


if __name__ == "__main__":
    main()
