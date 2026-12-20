"""The rebuilt sprite analysis: a palette model of one sprite plus component-based recognisers for its parts.

The first scan (`SpriteParts`, `spritescan.py`) measures the body: the outline, the sections along the length, the
rim band and the cabin rows, and it does that on row profiles: one statistic per row of the art, compared against the
game's car table. That is sound for the body's plan and its length, and it is what the model builder lofts through —
but it is the wrong tool for the small parts, and the parts read off it were distorted:

* the pixel roles came from k-means clusters in plain RGB against the sprite's median luminance, so a white lamp on
  a car with a big cream roof was "paint" (cluster brightness relative to the whole sprite) and two lamps painted
  touching each other or a chrome strip became one 56-pixel wide "lamp" bar;
* a bonnet gloss, a crease highlight or the chrome end of a bumper was named a lamp as readily as a real one;
* parts were row bands (a row range across the whole body) rather than the shapes the artist drew.

This module reads the sprite the way the parts actually appear:

1. **Palette model** (`Palette`): the paint's own colour (chroma, saturation, luminance — the shared `paint_base`
   estimate), then every pixel classified *relative to that paint*: `paint`, `glass`, `chrome`, `warm` (yellow /
   amber / red lamps), `dark` and `trim`. On top of the colours a **local contrast** map (`lum - local_min` over a
   small window) says whether a pixel is a *lit element*: a lamp stands out from the darker paint around it by a
   large contrast, a bright roof panel does not (its neighbourhood is just as bright).
2. **Parts are connected components** of a mask, not row bands: `find_lamps` takes the lit white/warm elements in
   the two end zones, splits a fused blob at the valley between its lobes, filters by size, shape and position, and
   measures each one (centre, width, height, area, fill, colour, shape). A chrome bumper strip is rejected by its
   width and aspect; a hood gloss by its position, or because it is not compact.
3. `lamp_mask` returned by `find_lamps` holds exactly the kept lamp pixels, so the per-pixel part map
   (`carparts.analyse`) can label them without re-guessing which bright blob is a lamp.

All arrays are in the orientation `SpriteParts` works in: row 0 is the front of the car.
"""

import numpy as np
from collections import deque
from numpy.lib.stride_tricks import sliding_window_view


# ---- shared pixel helpers (also re-exported by spritescan.py) ----

def luminance(rgb):
    return 0.299 * rgb[..., 0] + 0.587 * rgb[..., 1] + 0.114 * rgb[..., 2]


def saturation(rgb):
    hi = rgb.max(axis=2)
    lo = rgb.min(axis=2)
    return (hi - lo) / np.maximum(hi, 1e-6)


def chromaticity(rgb):
    total = np.maximum(rgb.sum(axis=2, keepdims=True), 1e-4)
    return rgb / total


def box_blur(values, radius=1):
    out = np.array(values, dtype=np.float32, copy=True)
    for _ in range(radius):
        out = (np.roll(out, 1, axis=0) + out * 2.0 + np.roll(out, -1, axis=0)) / 4.0
        if out.ndim > 1:
            out = (np.roll(out, 1, axis=1) + out * 2.0 + np.roll(out, -1, axis=1)) / 4.0
    return out


def local_min(values, size=9):
    """The darkest pixel in a `size` x `size` window around each pixel (edges replicated)."""
    if size <= 1:
        return np.array(values, dtype=np.float32, copy=True)
    pad = size // 2
    padded = np.pad(np.asarray(values, dtype=np.float32), pad, mode="edge")
    return sliding_window_view(padded, (size, size)).min(axis=(2, 3)).astype(np.float32)


def components(mask):
    """Connected components of a bool mask, four-neighbour; returns (labels, count) with 0 as the background."""
    height, width = mask.shape
    labels = np.zeros(mask.shape, np.int32)
    count = 0
    for y in range(height):
        for x in range(width):
            if not mask[y, x] or labels[y, x]:
                continue
            count += 1
            queue = deque([(y, x)])
            labels[y, x] = count
            while queue:
                cy, cx = queue.popleft()
                for ny, nx in ((cy - 1, cx), (cy + 1, cx), (cy, cx - 1), (cy, cx + 1)):
                    if 0 <= ny < height and 0 <= nx < width and mask[ny, nx] and not labels[ny, nx]:
                        labels[ny, nx] = count
                        queue.append((ny, nx))
    return labels, count


def row_runs(values, y0=None, y1=None):
    """The runs of True in `values[y0..y1]` as inclusive (first, last) row pairs."""
    if y0 is None:
        y0 = 0
    if y1 is None:
        y1 = len(values) - 1
    runs = []
    start = None
    for y in range(y0, y1 + 2):
        here = y <= y1 and bool(values[y])
        if here and start is None:
            start = y
        elif not here and start is not None:
            runs.append((start, y - 1))
            start = None
    return runs


def _kmeans_quantile(points, k=5, iterations=12):
    """Deterministic k-means seeded at luminance quantiles (the same seeding the runtime C++ analyzer uses)."""
    lum = luminance(points[:, None, :])[:, 0]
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


def paint_base(rgb, mask):
    """The body paint without the baked light: k-means separates bright highlights and dark glass/tyres from the
    paint cluster; its chromaticity median is the colour the model should wear. One implementation shared by the
    model specs (cars.py) and the per-pixel analyser (carparts.py)."""
    points = rgb[mask].astype(np.float32)
    if len(points) < 16:
        return np.array([0.7, 0.7, 0.7], np.float32), 0.7
    centres, labels = _kmeans_quantile(points, 5)
    counts = np.bincount(labels, minlength=len(centres)).astype(np.float32)
    share = counts / max(1.0, counts.sum())
    lum = luminance(rgb)
    median_lum = float(np.median(lum[mask])) if mask.any() else 0.7
    centre_lum = np.array([float(luminance(c[None, None, :])[0, 0]) for c in centres], np.float32)
    paint_sel = np.zeros(len(labels), bool)
    for i in range(len(centres)):
        if share[i] < 0.02:
            continue
        if not (centre_lum[i] < median_lum * 0.62 or centre_lum[i] > median_lum * 1.45):
            paint_sel |= labels == i
    if not paint_sel.any():
        paint_sel = labels == counts.argmax()
    colour = np.median(points[paint_sel], axis=0).astype(np.float32)
    chroma = points / np.maximum(points.sum(axis=1, keepdims=True), 1e-4)
    base = colour / max(1e-4, float(colour.sum()))
    dist = np.linalg.norm(chroma - base[None, :], axis=1)
    refined = dist < 0.10
    if refined.sum() >= 8:
        colour = np.median(points[refined], axis=0).astype(np.float32)
    return colour, float(luminance(colour[None, None, :])[0, 0])


def paint_layers(rgb, mask, outline=None):
    """Per-pixel classification of a sprite (same rules as the runtime analyser in models3d_draw.cpp).

    Returns the sampled paint base, the per-pixel `paint_like` mask and the `glass_like` mask. The old classifier
    used chromaticity and brightness alone: dark neutral glass next to a dark paint came out as paint, and the glass
    bands were then painted as rectangles. A paint pixel keeps at least 60 % of the paint's own saturation (shaded
    and lit paint scales all three channels), so neutral glass/trim cannot pass as paint whatever its brightness;
    everything low-saturation that is not paint and not chrome is glass."""
    rgb = np.clip(rgb, 0.0, 1.0).astype(np.float32)
    base, base_lum = paint_base(rgb, mask)
    if outline is None:
        outline = np.zeros_like(mask)
    lum = luminance(rgb)
    sat = saturation(rgb)
    base_sat = float((base.max() - base.min()) / max(float(base.max()), 1e-4))
    chroma = rgb / np.maximum(rgb.sum(axis=2, keepdims=True), 1e-4)
    base_chroma = base / max(1e-4, float(base.sum()))
    chroma_dist = np.linalg.norm(chroma - base_chroma[None, None, :], axis=2)
    ratio = lum / max(base_lum, 0.08)
    paint_like = (
        mask
        & ~outline
        & (chroma_dist < 0.13)
        & (ratio > 0.42)
        & (ratio < 2.05)
        & (lum > 0.06)
        & (sat >= base_sat * 0.60)
    )
    glass_like = (
        mask
        & ~outline
        & ~paint_like
        & (lum < base_lum * 1.60)
        & (sat < base_sat * 0.65)
    )
    return {"paint_base": base, "paint_lum": base_lum, "paint_like": paint_like, "glass_like": glass_like,
            "outline": outline, "chroma_dist": chroma_dist, "ratio": ratio, "sat": sat}


# ---- the palette model ----

class Palette:
    """What the sprite's pixels are: the paint model plus one mask per material.

    The roles are relative to the body paint (`paint_base`), not to the whole sprite's brightness:
      paint   matches the paint's chromaticity, keeps 60 % of its saturation, brightness 0.42..2.05x the paint's;
      glass   neutral (below the paint's saturation) and darker than the paint, or cool-tinted (blue > red);
      chrome  neutral and bright — brighter than the paint with little saturation;
      warm    saturated yellow / amber / red that is not the paint: lamps, indicators, tail lights;
      dark    much darker than the paint: tyres, shut lines, shadows, black trim;
      trim    neutral mid-tone: bumper bars, grilles, bare metal.

    `contrast` is luminance minus the darkest pixel in a `window` x `window` neighbourhood: a lamp lit on darker
    paint scores 0.25-0.6, a lit roof panel (whose surroundings are lit too) scores ~0. Lamps are recognised by
    colour *and* contrast, which is what stops the roof or the bonnet gloss from being taken for one."""

    def __init__(self, rgb, mask, outline=None, window=9):
        self.rgb = np.clip(rgb, 0.0, 1.0).astype(np.float32)
        self.mask = mask
        self.outline = np.zeros_like(mask) if outline is None else outline
        self.lum = luminance(self.rgb)
        self.sat = saturation(self.rgb)
        r, g, b = self.rgb[..., 0], self.rgb[..., 1], self.rgb[..., 2]
        layers = paint_layers(self.rgb, mask, self.outline)
        self.paint_base = layers["paint_base"]
        self.paint_lum = max(0.05, float(layers["paint_lum"]))
        base_sat = float((self.paint_base.max() - self.paint_base.min()) / max(float(self.paint_base.max()), 1e-4))
        self.paint_sat = base_sat
        self.chroma_dist = layers["chroma_dist"]
        self.ratio = layers["ratio"]
        self.paint = layers["paint_like"]
        self.glass_like = layers["glass_like"]
        body = mask & ~self.outline
        neutral = self.sat < max(0.30, base_sat * 0.62)
        self.chrome = body & ~self.paint & neutral & (self.lum > max(0.58, self.paint_lum * 1.12))
        self.warm = (body & ~self.paint & (self.sat >= 0.34) & (r - b >= 0.16) & (r >= g - 0.04)
                     & (self.lum >= 0.42))
        self.dark = body & ~self.chrome & ~self.paint & (self.lum < self.paint_lum * 0.62)
        self.glass = (body & ~self.paint & ~self.chrome & (self.sat < max(0.30, base_sat * 0.72))
                      & (((self.lum < self.paint_lum * 1.25) & (self.lum < 0.66))
                         | ((b > r + 0.015) & (self.lum < 0.74))))
        self.trim = body & ~self.paint & ~self.chrome & ~self.glass & ~self.warm & (self.sat < 0.42)
        self.contrast = np.clip(self.lum - local_min(np.where(mask, self.lum, 1.0), window), 0.0, 1.0)


# ---- lamp recognition ----

def split_columns(comp):
    """Split one connected component at the valleys of its column profile: two lamps the artist painted touching
    each other (the U-Jerk's inner and outer headlamp, a tail-light pair) read as one blob until the dip between
    their lobes is used as the cut."""
    cols = comp.sum(axis=0)
    nz = np.nonzero(cols)[0]
    if len(nz) == 0:
        return []
    lo, hi = int(nz[0]), int(nz[-1])
    prof = cols[lo:hi + 1].astype(np.float32)
    cuts = [0]
    for i in range(1, len(prof) - 1):
        left, right = float(prof[:i].max()), float(prof[i + 1:].max())
        if prof[i] <= 0.66 * min(left, right) and prof[i] <= prof[i - 1] and prof[i] <= prof[i + 1]:
            if i - cuts[-1] >= 2:
                cuts.append(i)
    cuts.append(len(prof))
    out = []
    for a, c in zip(cuts[:-1], cuts[1:]):
        sub = np.zeros_like(comp)
        sub[:, lo + a:lo + c] = comp[:, lo + a:lo + c]
        if sub.any():
            out.append(sub)
    return out


def _lamp_kind(rgb, pixels):
    """'white', 'amber' or 'red' from the blob's mean colour: a tail lamp is red-dominant (little green), a
    yellow/amber headlamp keeps green, anything neutral is a white/cream lens."""
    mean = rgb[pixels].mean(axis=0)
    r, g, b = float(mean[0]), float(mean[1]), float(mean[2])
    if r - b > 0.20 and g < 0.62 * max(r, 1e-3):
        return "red"
    if r - b > 0.08 and g > b:
        return "amber"
    return "white"


def find_lamps(palette, mask, tyres=None, outline=None, scale=1.0):
    """The lamps of one sprite: lit white/cream or warm yellow/amber/red blobs in the two end zones.

    Returns {"front": [...], "rear": [...], "mask": bool array}. Each blob carries its centre, size, area, fill,
    shape ("round" / "rect" / "bar"), colour kind and which end it belongs to. A blob is kept when it is lit
    against its surroundings (`Palette.contrast`) and compact: no wider than 42 % of the body (a bumper strip is
    wider), no taller than 16 % of the length, not a thin highlight line (aspect above 3.0), and large enough to be
    a lamp rather than a dither speck (at least 0.08 % of the body's area). Fused blobs are cut at their column
    valleys first."""
    lum = palette.lum
    sat = palette.sat
    rgb = palette.rgb
    if tyres is None:
        tyres = np.zeros_like(mask)
    if outline is None:
        outline = np.zeros_like(mask)
    ys, xs = np.nonzero(mask)
    empty = {"front": [], "rear": [], "mask": np.zeros_like(mask)}
    if not len(ys):
        return empty
    y0, y1 = int(ys.min()), int(ys.max())
    x0, x1 = int(xs.min()), int(xs.max())
    length = y1 - y0 + 1
    body_w = x1 - x0 + 1
    body_px = max(1, int(mask.sum()))
    band = max(3, int(round(0.17 * length)))
    end = np.zeros_like(mask)
    end[y0:min(y1 + 1, y0 + band), :] = True
    end[max(y0, y1 - band + 1):y1 + 1, :] = True
    neutral_lit = (lum >= 0.58) & (palette.contrast >= 0.18) & (sat <= 0.40)
    warm_lit = palette.warm & (lum >= 0.50) & (lum >= palette.paint_lum * 1.20)
    cand = mask & ~tyres & ~outline & end & (neutral_lit | warm_lit)
    labels, count = components(cand)
    min_area = max(4.0 * scale * scale, 0.0008 * body_px)
    max_area = 0.030 * body_px
    blobs = []
    for i in range(1, count + 1):
        for sub in split_columns(labels == i):
            ys_i, xs_i = np.nonzero(sub)
            area = int(len(ys_i))
            if area < min_area or area > max_area:
                continue
            bx0, bx1, by0, by1 = int(xs_i.min()), int(xs_i.max()), int(ys_i.min()), int(ys_i.max())
            cw, ch = bx1 - bx0 + 1, by1 - by0 + 1
            fill = area / float(cw * ch)
            if ch > 0.16 * length or cw > 0.42 * body_w:
                continue
            if cw > 3.0 * ch:
                continue
            if fill < 0.30:
                continue
            cx = float(xs_i.mean())
            cy = float(ys_i.mean())
            if fill >= 0.68 and 0.70 <= cw / float(ch) <= 1.40:
                shape = "round"
            elif cw >= 2.2 * ch:
                shape = "bar"
            else:
                shape = "rect"
            blobs.append({
                "sub": sub, "front": bool(cy < y0 + length * 0.5),
                "x": cx, "y": cy, "w": float(cw), "h": float(ch), "area": area,
                "shape": shape, "fill": round(fill, 3), "colour": _lamp_kind(rgb, sub),
            })
    centre_x = (x0 + x1) * 0.5
    lamp_mask = np.zeros_like(mask)
    result = {"front": [], "rear": []}
    for front in (True, False):
        end_blobs = sorted([b for b in blobs if b["front"] == front], key=lambda b: -b["area"])
        if not end_blobs:
            continue
        strongest = end_blobs[0]["area"]
        kept = []
        for side in (-1, 0, 1):
            if side == 0:
                side_blobs = [b for b in end_blobs if abs(b["x"] - centre_x) <= body_w * 0.10]
            else:
                side_blobs = [b for b in end_blobs if (b["x"] - centre_x) * side > body_w * 0.10]
            kept.extend([b for b in side_blobs[:2] if b["area"] >= 0.30 * strongest])
        kept.sort(key=lambda b: -b["area"])
        for blob in kept[:4]:
            lamp_mask |= blob["sub"]
            rec = {k: round(v, 3) if isinstance(v, float) else v
                   for k, v in blob.items() if k != "sub"}
            result["front" if front else "rear"].append(rec)
    result["mask"] = lamp_mask
    return result
