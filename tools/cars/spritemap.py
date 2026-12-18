"""Pixel-level map of a car sprite: paint, livery/detail, glass, lamps and trim.

The top-down sprite is the only picture of a car, but it is drawn already lit: the same paint is
brighter on the roof and darker in the shade, and chrome, glass and lamps are baked into the same
pixels.  This tool separates those layers so the renderer can put one sampled paint colour on the
model and let the shader do the lighting and the reflections, while every drawn detail (stripes,
vents, shut lines, glass, lamps) stays in its own pixel.

`SpriteParts` (tools/cars/spritescan.py) already gives the coarse regions (glass, roof, lamps, tyres,
paint).  On top of those masks this pass walks the sprite pixel by pixel:

* it estimates the body paint from the largest chromaticity cluster in the body interior,
* it marks a pixel as paint when its chromaticity matches the paint and its brightness is a
  plausible shaded/brightened variant of it (the baked reflections),
* local high-pass luminance keeps the small paint details (a vent, a panel line) that the
  low-frequency baked light would otherwise flatten,
* non-paint pixels are left unchanged: livery, chrome, glass, lamps and tyres keep their art.

Python 3 with Pillow and numpy; run:

    python3 tools/cars/spritemap.py --atlases "GTA2 DATA/addons/atlases" \
        --cars assets/specs/cars/cars.json --out /tmp/carmaps --only 70,12,37
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import argparse
import json
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

import carparts
import spritescan
import vehicle_types


def _chromaticity(rgb):
    total = np.maximum(rgb.sum(axis=2, keepdims=True), 1e-4)
    return rgb / total


def _median_rgb(rgb, mask):
    pixels = rgb[mask]
    if len(pixels) == 0:
        return np.array([0.7, 0.7, 0.7], np.float32)
    return np.median(pixels, axis=0).astype(np.float32)


def _kmeans_quantile(points, k=5, iterations=12):
    """Deterministic k-means seeded at luminance quantiles (the runtime C++ analyzer uses the same seeding)."""
    lum = spritescan.luminance(points[:, None, :])[:, 0]
    order = np.argsort(lum)
    centres = np.array([points[order[(len(order) * (2 * i + 1)) // (2 * k)]] for i in range(k)], np.float32)
    labels = np.zeros(len(points), np.int32)
    for _ in range(iterations):
        distances = ((points[:, None, :] - centres[None, :, :]) ** 2).sum(axis=2)
        labels = distances.argmin(axis=1)
        for i in range(k):
            group = points[labels == i]
            if len(group):
                centres[i] = group.mean(axis=0)
    return centres, labels


def _paint_base(rgb, mask):
    return spritescan.paint_base(rgb, mask)


def _masked_blur(values, mask, radius=2):
    """A 3x3/5x5 box blur over opaque pixels only (the transparent outside must not pull the edges down)."""
    area = np.where(mask, values, 0.0).astype(np.float32)
    weight = mask.astype(np.float32)
    for _ in range(radius):
        out = np.zeros_like(area)
        wout = np.zeros_like(weight)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                out += np.roll(np.roll(area, dy, axis=0), dx, axis=1)
                wout += np.roll(np.roll(weight, dy, axis=0), dx, axis=1)
        area = out
        weight = np.maximum(wout, 1e-6)
        area = np.where(mask, area / weight, 0.0)
        weight = mask.astype(np.float32)
    return area


def _edge_distance(mask):
    """1 for the outermost opaque ring, 0 inside: the silhouette outline is trim, not paint."""
    inside = spritescan.distance_inside(mask)
    return inside <= 1.01


def analyze(parts):
    """Return the pixel-level layers for a `SpriteParts` instance (same rules as the runtime C++ analyzer)."""
    rgb = np.clip(parts.rgb, 0.0, 1.0).astype(np.float32)
    mask = parts.mask & parts.body_mask
    outline = _edge_distance(parts.mask)
    # The shared per-pixel classifier: paint keeps its saturation (so neutral glass/trim is never overwritten as
    # paint) and the same picture drives the runtime class mask, the model sections and this audit.
    layers = spritescan.paint_layers(rgb, mask, outline)
    paint_base, paint_lum = layers["paint_base"], layers["paint_lum"]
    paint_like = layers["paint_like"]
    glass_like = layers["glass_like"]
    lum = spritescan.luminance(rgb)

    # Local high-pass: keep vents/lines/dither detail, remove the broad baked light gradient.
    blur = _masked_blur(lum, mask, 2)
    detail = np.clip(1.0 + (lum - blur) / max(paint_lum, 0.16) * 0.85, 0.58, 1.42)
    normalized = rgb.copy()
    for c in range(3):
        normalized[..., c] = np.where(paint_like, paint_base[c] * detail, rgb[..., c])

    # The material map: R = paint, G = bright/chrome/lamp, B = glass/dark, A = opaque mask. It is the audit layer
    # for the per-pixel classification; the renderer currently uses the normalised colour layer directly.
    mat = np.zeros((*rgb.shape[:2], 4), np.float32)
    mat[..., 0] = paint_like.astype(np.float32)
    mat[..., 1] = (parts.bright_mask | parts.lamp_mask).astype(np.float32)
    mat[..., 2] = (parts.dark_mask | parts.glass_mask | parts.tyre_mask).astype(np.float32)
    mat[..., 3] = mask.astype(np.float32)

    # Classes for the audit image: paint (red), paint detail (yellow), livery/other (green), glass (blue),
    # dark/trim (black), bright/chrome/lamp (white).
    classes = np.zeros((*rgb.shape[:2], 3), np.float32) + 0.08
    classes[mask] = (0.34, 0.62, 0.36)
    classes[paint_like] = (0.78, 0.24, 0.18)
    classes[paint_like & (np.abs(lum - blur) > 0.06)] = (0.95, 0.78, 0.25)
    classes[(parts.glass_mask | glass_like) & mask] = (0.16, 0.36, 0.86)
    classes[(parts.dark_mask | parts.tyre_mask) & mask] = (0.08, 0.08, 0.10)
    classes[(parts.bright_mask | parts.lamp_mask) & mask] = (0.95, 0.94, 0.88)

    # The per-pixel part labels (bonnet, roof, boot, doors, bumpers, lamps, details) in the same audit: this is
    # what tools/cars/cars.py writes into the spec and build_car.py builds the model's details from.
    parts_result = carparts.analyse(parts, with_labels=True)
    part_labels = parts_result.pop("labels")
    return {
        "paint_base": paint_base,
        "paint_lum": paint_lum,
        "paint_like": paint_like,
        "detail": detail,
        "normalized": normalized,
        "material": mat,
        "classes": classes,
        "mask": mask,
        "part_labels": part_labels,
        "part_counts": parts_result.get("classes", {}),
    }


def debug_image(parts, result, scale=4):
    rgb = np.clip(parts.rgb, 0.0, 1.0) * 255.0
    sprite = Image.fromarray(rgb.astype(np.uint8))
    sprite.putalpha(Image.fromarray((parts.mask * 255).astype(np.uint8)))
    norm = np.clip(result["normalized"], 0.0, 1.0) * 255.0
    norm_img = Image.fromarray(norm.astype(np.uint8))
    norm_img.putalpha(Image.fromarray((parts.mask * 255).astype(np.uint8)))
    cls = Image.fromarray((result["classes"] * 255).astype(np.uint8))
    mat = Image.fromarray((np.clip(result["material"], 0, 1) * 255).astype(np.uint8))
    detail = np.clip(result["detail"], 0.0, 1.6) / 1.6
    detail_img = Image.fromarray(np.repeat((detail * 255.0)[..., None], 3, axis=2).astype(np.uint8))
    parts_rgb = np.zeros((*parts.mask.shape, 3), np.float32) + 0.08
    labels = result["part_labels"]
    for value, colour in carparts.COLOURS.items():
        parts_rgb[labels == value] = colour
    parts_rgb[~parts.mask] = 0.03
    parts_img = Image.fromarray((np.clip(parts_rgb, 0, 1) * 255).astype(np.uint8))
    panels = [("sprite", sprite), ("classes", cls), ("parts", parts_img), ("normalized", norm_img),
              ("detail", detail_img), ("material", mat.convert("RGB"))]
    height, width = parts.mask.shape
    out = Image.new("RGB", (len(panels) * (width * scale + 6), height * scale + 16), (22, 22, 26))
    draw = ImageDraw.Draw(out)
    for i, (name, image) in enumerate(panels):
        big = image.resize((width * scale, height * scale), Image.NEAREST)
        x = i * (width * scale + 6)
        if big.mode == "RGBA":
            out.paste(big, (x, 14), big)
        else:
            out.paste(big, (x, 14))
        draw.text((x + 1, 2), name, fill=(240, 240, 240))
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--atlases", required=True)
    parser.add_argument("--cars", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--only", default="")
    parser.add_argument("--scale", type=int, default=4)
    args = parser.parse_args()
    os.makedirs(args.out, exist_ok=True)
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import atlas

    table = {int(car["car"]): car for car in json.load(open(args.cars, encoding="utf-8"))["cars"]}
    sprites = atlas.load_atlas(args.atlases)
    wanted = {int(v) for v in args.only.split(",") if v.strip()} if args.only else None
    report = {}
    for number in sorted(table):
        if wanted is not None and number not in wanted:
            continue
        info = table[number]
        sprite = sprites.get(info["sprite"])
        if sprite is None:
            continue
        art, _w, _h = atlas.art_box(sprite)
        parts = spritescan.SpriteParts(art, info, trust_art=bool(vehicle_types.body_shape(number)))
        result = analyze(parts)
        debug_image(parts, result, args.scale).save(os.path.join(args.out, "map_%03d.png" % number))
        paint = [round(float(v), 3) for v in result["paint_base"]]
        report[number] = {
            "paint": paint,
            "paint_lum": round(result["paint_lum"], 3),
            "paint_pixels": int(result["paint_like"].sum()),
            "body_pixels": int(result["mask"].sum()),
            "parts": result["part_counts"],
        }
        print("%3d sprite %2d paint %s  paint px %d/%d" % (
            number, info["sprite"], paint, int(result["paint_like"].sum()), int(result["mask"].sum())))
    with open(os.path.join(args.out, "maps.json"), "w", encoding="utf-8") as handle:
        json.dump(report, handle, indent=1)
    print("%d maps in %s" % (len(report), args.out))


if __name__ == "__main__":
    main()
