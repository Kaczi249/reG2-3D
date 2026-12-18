"""The rim of a car sprite: the band of pixels just inside the silhouette, which is the visible *side* of the car.

A top-down sprite is not a flat plan: the artist drew the body as seen from almost straight above, so the last few
pixels along the outline are the shoulder/side of the body — its shading, the door cut, the bumpers at the ends. The
renderer can put that band on the flanks of the 3D model instead of smearing the roof (the whole half width) down
the side: that is what `side_strip()` unwraps here and what the renderer rebuilds at load (`models3d_draw.cpp`,
`RimTexture`).

The band's depth is not constant: it is wide where the body has a shoulder (mid-car) and thin where the bonnet or
the boot reaches the outline. So it is measured per row and stored; a strip of fixed width (`columns`) is resampled
from the measured depth, and that resampling is exactly what the renderer does on the GPU side.

    python3 tools/cars/spriterim.py --atlases ... --cars assets/specs/cars/cars.json --out dumped/rim --only 50

`rim(parts)` measures; `side_strip(parts)` returns the unwrapped band as an image (columns x rows); `strip_image()`
is the one the study saves.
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
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import atlas  # noqa: E402
import spritescan  # noqa: E402

# How many columns a preview strip has by default. The renderer does not use a constant: its strip is as wide as the
# band the sprite was measured to have (`band_px`, clamped to BAND_MIN..BAND_MAX), and this is the same rule.
STRIP_COLUMNS = 16
BAND_MIN = 2
BAND_MAX = 24


def band_size(depths):
    """The band's width in pixels: the median of the measured depths, clamped to BAND_MIN..BAND_MAX. A few odd rows
    must not set the strip's width for the whole sprite (the renderer's BandSize)."""
    values = sorted(int(v) for v in depths if v > 0)
    if not values:
        return 0
    return max(BAND_MIN, min(BAND_MAX, values[len(values) // 2]))


def rim_depths(parts):
    """For every body row the depth of the rim band from the left and the right silhouette edge, in pixels.

    The band ends where the row becomes as bright as the top (the roof/bonnet surface): walking inward from the
    edge, the first pixel that reaches 8/10 of the row's own bright level is the top surface. The bright level is a
    high percentile of the row (the roof is the brightest part), and a row that is dark all the way across (a night
    sprite, a black car, the truck's radiator) has no contrast to walk against: there the band is taken as a
    fixed share of the row's half width, which is what the cars average out to."""
    lum = spritescan.luminance(parts.rgb)
    mask = parts.body_mask
    height = mask.shape[0]
    left = np.zeros(height, int)
    right = np.zeros(height, int)
    for y in range(height):
        xs = np.nonzero(mask[y])[0]
        if len(xs) < 6:
            continue
        x0, x1 = int(xs.min()), int(xs.max())
        row = lum[y, x0:x1 + 1]
        top = float(np.percentile(row, 85))
        span = len(row)
        if top < 0.16:
            fixed = int(round(span * 0.15))
            left[y] = right[y] = fixed
            continue
        limit = max(2, int(span * 0.45))
        k = 0
        while k < limit and row[k] < 0.8 * top:
            k += 1
        j = 0
        while j < limit and row[span - 1 - j] < 0.8 * top:
            j += 1
        left[y] = max(1, k)
        right[y] = max(1, j)
    return _smooth_depths(_clamp_depths(left)), _smooth_depths(_clamp_depths(right))


def _clamp_depths(depths, window=11, factor=2):
    """A depth that jumps away from its neighbours is the measure slipping (a seam, a highlight, a corner where the
    row is short): it is clamped to `factor` times the local median, so only the pixels worth stretching make it into
    the band. The renderer's ClampDepth does the same."""
    out = depths.copy()
    half = window // 2
    for y in range(len(depths)):
        if depths[y] <= 0:
            continue
        near = [depths[j] for j in range(max(0, y - half), min(len(depths), y + half + 1)) if depths[j] > 0]
        if not near:
            continue
        limit = max(BAND_MIN, int(sorted(near)[len(near) // 2]) * factor)
        out[y] = min(max(1, int(out[y])), limit)
    return out


def _smooth_depths(depths, window=5):
    """The depth averaged along the length. The per-row threshold is noisy — a seam, a highlight or the dither of
    the art moves it by a pixel or two from row to row — and a jump in the depth is a visible step in the flank
    texture, so the band the model samples is a smoothed one (the renderer's BuildRimStrip does the same)."""
    out = depths.copy()
    half = window // 2
    for y in range(len(depths)):
        if depths[y] <= 0:
            continue
        near = [depths[j] for j in range(max(0, y - half), min(len(depths), y + half + 1)) if depths[j] > 0]
        out[y] = int(round(sum(near) / float(len(near))))
    return out


def rim(parts):
    """The rim measurement of one sprite: per-row depth, its median and the median share of the half width."""
    left, right = rim_depths(parts)
    mask = parts.body_mask
    rows = []
    for y in range(mask.shape[0]):
        xs = np.nonzero(mask[y])[0]
        if len(xs) < 6:
            continue
        rows.append((y, int(xs.min()), int(xs.max()), int(left[y]), int(right[y])))
    if not rows:
        return None
    depths = [max(a, b) for _y, _x0, _x1, a, b in rows]
    halves = [(x1 - x0 + 1) * 0.5 for _y, x0, x1, _a, _b in rows]
    median_depth = float(np.median(depths))
    median_half = float(np.median(halves))
    # The ends are the same measure taken down the columns: the band just inside the first row of the art (the rear)
    # and just inside its last row (the front). Transposing the arrays lets the row measure do it.
    class _Columns:
        pass
    columns = _Columns()
    columns.rgb = np.ascontiguousarray(parts.rgb.transpose(1, 0, 2))
    columns.body_mask = np.ascontiguousarray(parts.body_mask.T)
    rear_depths, front_depths = rim_depths(columns)
    return {
        "depth_px": round(median_depth, 2),
        "half_px": round(median_half, 2),
        "ratio": round(median_depth / max(1.0, median_half), 3),
        "band_px": band_size(depths),
        "end_rear_px": band_size(rear_depths),
        "end_front_px": band_size(front_depths),
        "rows": rows,
    }


def side_strip(parts, measured, columns=STRIP_COLUMNS, side="left"):
    """The rim band unwrapped into an image: `columns` wide (0 = the outermost pixel, columns-1 = where the top
    starts) and one row per sprite row. This is what the flank of the model samples."""
    mask = parts.body_mask
    rgba = np.clip(parts.rgb * 255.0, 0, 255).astype(np.uint8)
    height = mask.shape[0]
    strip = np.zeros((height, columns, 3), np.uint8)
    for y, x0, x1, dl, dr in measured["rows"]:
        depth = dl if side == "left" else dr
        for k in range(columns):
            t = k / float(columns - 1)
            if side == "left":
                x = int(round(x0 + t * max(0, depth - 1)))
            else:
                x = int(round(x1 - t * max(0, depth - 1)))
            strip[y, k] = rgba[y, min(x1, max(x0, x))]
    return strip


def strip_image(parts, measured, scale=4):
    """Both sides of the rim side by side, as a picture to look at: bottom of the picture = the outer edge."""
    left = side_strip(parts, measured, side="left")
    right = side_strip(parts, measured, side="right")
    h, w, _ = left.shape
    strip = np.zeros((h, w * 2 + 2, 3), np.uint8)
    strip[:, :w] = left
    strip[:, w + 2:] = right
    # Bottom-up: the outer edge of the body at the bottom of the image (where a flank's sill sits).
    img = Image.fromarray(strip[::-1]).resize(((w * 2 + 2) * scale, h * scale), Image.NEAREST)
    return img


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--atlases", required=True)
    parser.add_argument("--cars", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--only", default="")
    args = parser.parse_args()
    os.makedirs(args.out, exist_ok=True)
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
        parts = spritescan.SpriteParts(art, info)
        measured = rim(parts)
        if measured is None:
            continue
        strip_image(parts, measured).save(os.path.join(args.out, "rim_%03d.png" % number))
        report[number] = {k: v for k, v in measured.items() if k != "rows"}
        print("%3d rim %5.1f px of half %5.1f px (%.2f)" % (number, measured["depth_px"], measured["half_px"],
                                                              measured["ratio"]))
    with open(os.path.join(args.out, "rim.json"), "w", encoding="utf-8") as handle:
        json.dump(report, handle, indent=1)
    print("%d sprites -> %s" % (len(report), args.out))


if __name__ == "__main__":
    sys.exit(main())
