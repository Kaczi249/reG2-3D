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

Turn 379 adds the per-pixel soft model used by the part map: `material_posterior(parts)` scores every pixel for the
eight materials (`MATERIAL_NAMES`) from its colour against the paint model, local contrast, texture and position, then
lets its eight neighbours vote in four bilateral mean-field iterations (weighted by colour similarity) — so a pixel's
weight for a material reflects both what it looks like and what its neighbourhood agrees it is. `key_components(keys)`
groups equal-key pixels into connected regions (material x panel zone) for `carparts.analyse`.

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


# ---- the per-pixel soft material classifier (turn 379) ----

MATERIAL_NAMES = ("paint", "glass", "chrome", "trim", "dark", "lamp_white", "lamp_warm", "lamp_cool")
M_PAINT, M_GLASS, M_CHROME, M_TRIM, M_DARK, M_LAMP_WHITE, M_LAMP_WARM, M_LAMP_COOL = range(8)


def _ramp(value, lo, hi):
    return np.clip((value - lo) / max(hi - lo, 1e-6), 0.0, 1.0)


def _window(value, lo, hi, soft_lo, soft_hi):
    return _ramp(value, lo - soft_lo, lo) * (1.0 - _ramp(value, hi, hi + soft_hi))


def _shift(values, dy, dx):
    """`values` moved by (dy, dx) with zero fill (no wrap-around like np.roll)."""
    out = np.zeros_like(values)
    height, width = values.shape[:2]
    ys0, ys1 = max(0, dy), min(height, height + dy)
    xs0, xs1 = max(0, dx), min(width, width + dx)
    yd0, yd1 = max(0, -dy), min(height, height - dy)
    xd0, xd1 = max(0, -dx), min(width, width - dx)
    if ys1 > ys0 and xs1 > xs0:
        out[ys0:ys1, xs0:xs1] = values[yd0:yd1, xd0:xd1]
    return out


def _masked_blur(values, mask, radius=1):
    """A 3x3 box blur over opaque pixels only (the transparent outside must not pull the edges down)."""
    area = np.where(mask, values, 0.0).astype(np.float32)
    weight = mask.astype(np.float32)
    for _ in range(radius):
        out = np.zeros_like(area)
        wout = np.zeros_like(weight)
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                out += _shift(area, dy, dx)
                wout += _shift(weight, dy, dx)
        area = np.where(mask, out / np.maximum(wout, 1e-6), 0.0)
        weight = mask.astype(np.float32)
    return area


def key_components(keys):
    """Connected components of equal non-zero integer keys (four-neighbour): (labels, count), 0 = background.

    One flood fill over the foreground pixels where `spritescan.components` walks a boolean mask; the region
    grouper uses it to split a sprite into the connected pieces of a material and a panel zone at once."""
    height, width = keys.shape
    labels = np.zeros(keys.shape, np.int32)
    count = 0
    for y in range(height):
        row = keys[y]
        for x in range(width):
            key = row[x]
            if key == 0 or labels[y, x]:
                continue
            count += 1
            labels[y, x] = count
            queue = deque([(y, x)])
            while queue:
                cy, cx = queue.popleft()
                for ny, nx in ((cy - 1, cx), (cy + 1, cx), (cy, cx - 1), (cy, cx + 1)):
                    if 0 <= ny < height and 0 <= nx < width and keys[ny, nx] == key and not labels[ny, nx]:
                        labels[ny, nx] = count
                        queue.append((ny, nx))
    return labels, count


def material_posterior(parts, iterations=4, beta=2.2, sigma_colour=0.16):
    """Per-pixel weights of the eight materials, with neighbour context and a bilateral mean-field relaxation.

    Every opaque pixel gets a score for each material (`MATERIAL_NAMES`) from its own colour against the paint
    model (`Palette`): luminance relative to the paint, relative saturation, chromaticity distance, local contrast
    (`lum - local_min`), local texture/smoothness and the position along the body. The scores are the raw pixel
    unary terms; the neighbourhood then decides which one fits better:

      the eight nearest neighbours of a pixel vote for their classes, weighted by colour similarity
      (`exp(-|rgb_p - rgb_q|^2 / 2 sigma^2)`) and a spatial kernel, and `beta` times that neighbour share is added
      to the pixel's log scores. Four mean-field iterations pull a dithered speckle into the material around it
      while a genuine colour edge (a white lamp on brown paint, glass beside a chrome strip) stays sharp because
      the bilateral weight across the edge is small.

    Geometry enters as soft priors: a windscreen/roof/rear-window row prior (the measured cabin, falling off over
    7.5 % of the body length) makes dark neutral glass inside the cabin win over dark trim/tyre, and a soft end
    zone (17 % of the length each) lets bright white/warm components there be lamps rather than chrome or paint.
    `lamp_cool` is the blue/cyan emergency light bar (`b - r`, saturated, lit on its own contrast).

    Returns {"names", "probs" (H, W, 8 float32 posterior), "data" (the unary posterior before the relaxation),
    "labels" (argmax of probs), "confidence" (max prob), "margin" (top1 - top2), "features" (contrast, smooth)}."""
    pal = parts.palette
    mask = parts.mask & parts.body_mask
    outline = np.zeros_like(mask) if getattr(pal, "outline", None) is None else (pal.outline & mask)
    rgb = np.clip(parts.rgb, 0.0, 1.0).astype(np.float32)
    lum = pal.lum
    sat = pal.sat
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    paint_lum = max(0.05, float(pal.paint_lum))
    base_sat = max(0.08, float(pal.paint_sat))
    cdist = pal.chroma_dist
    rel = pal.ratio
    nsat = sat / base_sat
    contrast = pal.contrast
    height, width = mask.shape
    ys, _xs = np.nonzero(mask)
    if not len(ys):
        empty = np.zeros((height, width, len(MATERIAL_NAMES)), np.float32)
        return {"names": MATERIAL_NAMES, "probs": empty, "data": empty,
                "labels": np.zeros((height, width), np.int32), "confidence": np.zeros((height, width), np.float32),
                "margin": np.zeros((height, width), np.float32), "features": {}}
    y0, y1 = int(ys.min()), int(ys.max())
    length = y1 - y0 + 1
    rows = np.arange(height)[:, None]
    end_band = max(3, int(round(0.17 * length)))
    end_zone = ((rows < y0 + end_band) | (rows > y1 - end_band)).astype(np.float32) * np.ones((height, width), np.float32)

    # Cabin row prior: 1 inside the measured windscreen / roof / rear-window rows, falling off softly outside.
    cabin = parts.cabin or {}
    cab_rows = np.zeros(height, bool)
    for key in ("windscreen", "rear_window", "roof"):
        span = cabin.get(key)
        if span:
            cab_rows[max(0, span[0]):min(height, span[1] + 1)] = True
    if cab_rows.any():
        cabin_rows = np.nonzero(cab_rows)[0]
        dist = np.min(np.abs(np.arange(height)[:, None] - cabin_rows[None, :]), axis=1).astype(np.float32)
        soft = np.exp(-(dist / (0.075 * length)) ** 2)
        cabin_prior = np.maximum(soft, 0.25)[:, None] * np.ones((height, width), np.float32)
    else:
        cabin_prior = np.full((height, width), 0.55, np.float32)
    # a glass reflection is a windscreen/rear-window phenomenon; a neutral bright panel on the roof (a racing
    # stripe, a fire truck's silver locker, a bus roof) is not glass however flat and bright it is
    screen_rows = np.zeros(height, bool)
    for key in ("windscreen", "rear_window"):
        span = cabin.get(key)
        if span:
            screen_rows[max(0, span[0]):min(height, span[1] + 1)] = True
    if screen_rows.any():
        screen_index = np.nonzero(screen_rows)[0]
        dist_s = np.min(np.abs(np.arange(height)[:, None] - screen_index[None, :]), axis=1).astype(np.float32)
        screen_prior = np.maximum(np.exp(-(dist_s / (0.055 * length)) ** 2), 0.10)[:, None] * \
            np.ones((height, width), np.float32)
    else:
        screen_prior = cabin_prior
    # Glass lives in the screen rows and down the roof band's flanks (the side windows); the roof band's middle
    # is the roof itself — on a bus, train or fire truck that band is huge and full of lockers/ladder, not glass.
    # A canopy car is the exception: its whole roof band is one glass pane.
    x_first = int(_xs.min())
    x_last = int(_xs.max())
    centre_x = (x_first + x_last) * 0.5
    row_half = np.ones(height, np.float32)
    for y in range(y0, y1 + 1):
        rx = np.nonzero(mask[y])[0]
        if len(rx):
            row_half[y] = max(1.0, (int(rx.max()) - int(rx.min()) + 2) * 0.5)
    abs_x = np.abs((np.arange(width)[None, :] - centre_x) / row_half[:, None])
    roof_rows_vec = np.zeros(height, bool)
    roof_span = cabin.get("roof")
    if roof_span:
        roof_rows_vec[max(0, roof_span[0]):min(height, roof_span[1] + 1)] = True
    flank = _ramp(abs_x, 0.45, 0.62) * (1.0 - _ramp(abs_x, 0.80, 0.95))
    flank_prior = (roof_rows_vec[:, None] * flank).astype(np.float32)
    glass_prior = np.maximum(screen_prior, flank_prior)
    if cabin.get("canopy"):
        glass_prior = np.maximum(glass_prior, cabin_prior)

    # Texture: a smooth panel (glass, a painted roof) vs a ribbed bed or a dithered edge.
    lm = _masked_blur(lum, mask, 1)
    lv = _masked_blur(lum * lum, mask, 1) - lm * lm
    lstd = np.sqrt(np.maximum(lv, 0.0))
    gx = _shift(lum, 0, 1) - _shift(lum, 0, -1)
    gy = _shift(lum, 1, 0) - _shift(lum, -1, 0)
    grad = np.sqrt(gx * gx + gy * gy)
    smooth = np.exp(-(lstd / 0.12) ** 2) * np.exp(-(grad / 0.22) ** 2)

    # paint: a neutral paint (white / silver, base saturation below 0.30) is told by chroma alone — its shade can
    # be a blue-grey dramatically more saturated than the lit paint.
    sp = np.exp(-(cdist / 0.11) ** 2)
    sp *= _window(rel, 0.42, 2.60, 0.12, 0.8)
    sp *= 1.0 if base_sat < 0.30 else _ramp(nsat, 0.45, 0.75)
    sp *= _ramp(lum, 0.04, 0.10)

    # glass: neutral and dark (relative to the paint), or cooler than the paint (a blue reflection), or a bright
    # neutral reflection inside the cabin rows.
    neutral_g = 1.0 - 0.85 * _ramp(nsat, 0.68, 1.02)
    base_b = float(pal.paint_base[2] / max(float(pal.paint_base.sum()), 1e-4))
    base_r = float(pal.paint_base[0] / max(float(pal.paint_base.sum()), 1e-4))
    cool = _ramp((b - r) - max(0.0, base_b - base_r), 0.0, 0.08)
    dark_gl = neutral_g * _window(rel, 0.12, 0.95, 0.08, 0.30) * glass_prior
    cool_gl = (cool * (1.0 - 0.9 * _ramp(sat, 0.30, 0.45))
               * _window(rel, 0.15, 2.70, 0.08, 0.50) * (0.35 + 0.65 * screen_prior))
    bright_gl = neutral_g * _window(rel, 0.50, 2.50, 0.20, 0.70) * screen_prior * 0.85
    # on a saturated paint the hue says what is not the paint: a shade of the paint itself is not glass
    not_paint_hue = 1.0 if base_sat < 0.30 else (1.0 - 0.85 * np.exp(-(cdist / 0.12) ** 2))
    gl = np.clip(np.maximum(np.maximum(dark_gl, cool_gl), bright_gl) * (1.0 - 0.65 * sp) * not_paint_hue,
                 0.0, 1.0)
    gl *= 0.25 + 0.75 * smooth
    gl *= 1.0 + 0.7 * glass_prior * neutral_g

    # chrome / trim / dark
    ch = np.exp(-(sat / 0.20) ** 2)
    ch *= _ramp(rel, 1.05, 1.55)
    ch *= 1.0 - 0.85 * sp
    ch *= _ramp(lum, 0.42, 0.62)
    ch *= 1.0 - 0.35 * glass_prior

    tr = np.exp(-(sat / 0.28) ** 2)
    tr *= _window(rel, 0.25, 1.15, 0.15, 0.4)
    tr *= 1.0 - 0.85 * sp
    tr *= 1.0 - 0.45 * glass_prior

    dk = 1.0 - _ramp(rel, 0.45, 0.72)
    dk = np.maximum(dk, 1.0 - _ramp(lum, 0.07, 0.14))
    dk *= 1.0 - 0.5 * _ramp(sp, 0.3, 0.8)
    dk *= 1.0 - 0.45 * glass_prior * neutral_g

    # lamps: a white/cream lens (neutral and bright), a warm amber/red lens, and the cool blue emergency bar
    lw = _ramp(lum, 0.55, 0.78) * (1.0 - _ramp(sat, 0.20, 0.35)) * _ramp(contrast, 0.12, 0.34)
    lw *= (1.0 - 0.95 * sp) * (0.15 + 0.85 * end_zone)
    warm_base = _ramp(sat, 0.28, 0.45) * _ramp(r - b, 0.10, 0.22)
    lww = warm_base * _ramp(lum, 0.40, 0.60) * _ramp(contrast, 0.08, 0.28)
    lww *= (1.0 - 0.95 * sp) * (0.15 + 0.85 * end_zone)
    lc = _ramp(b - r, 0.16, 0.32) * _ramp(sat, 0.32, 0.50) * _ramp(lum, 0.25, 0.45)
    lc *= _ramp(contrast, 0.08, 0.25) * (1.0 - 0.85 * sp) * (0.4 + 0.6 * end_zone)

    # the silhouette outline ring is trim/dark, never glass or a lamp
    edge = outline.astype(np.float32)
    gl *= 1.0 - 0.95 * edge
    lw *= 1.0 - 0.95 * edge
    lww *= 1.0 - 0.95 * edge
    lc *= 1.0 - 0.95 * edge

    scores = np.stack([np.clip(s, 0.0, 1.0) for s in (sp, gl, ch, tr, dk, lw, lww, lc)], axis=-1).astype(np.float32)
    scores[~mask] = 0.0
    total = scores.sum(-1, keepdims=True)
    data = np.where(total > 1e-5, scores / np.maximum(total, 1e-5), 1.0 / len(MATERIAL_NAMES)).astype(np.float32)
    data[~mask] = 0.0

    # Bilateral mean-field relaxation: neighbours vote for their class with a weight from their colour similarity.
    offsets = []
    for dy in range(-2, 3):
        for dx in range(-2, 3):
            if dy == 0 and dx == 0:
                continue
            offsets.append((dy, dx, float(np.exp(-(dy * dy + dx * dx) / (2.0 * 1.15 ** 2)))))
    probs = data
    log_data = np.log(np.maximum(data, 1e-4))
    mask_f = mask.astype(np.float32)
    for _ in range(iterations):
        numerator = np.zeros_like(probs)
        denominator = np.zeros(mask.shape, np.float32)
        for dy, dx, spatial in offsets:
            shifted_p = _shift(probs, dy, dx)
            shifted_rgb = _shift(rgb, dy, dx)
            shifted_mask = _shift(mask_f, dy, dx)
            diff = ((rgb - shifted_rgb) ** 2).sum(-1)
            weight = spatial * np.exp(-diff / (2.0 * sigma_colour ** 2)) * shifted_mask
            numerator += weight[..., None] * shifted_p
            denominator += weight
        share = numerator / np.maximum(denominator, 1e-6)[..., None]
        logits = log_data + beta * share
        logits -= logits.max(-1, keepdims=True)
        probs = np.exp(logits)
        probs /= np.maximum(probs.sum(-1, keepdims=True), 1e-6)
        probs[~mask] = 0.0

    labels = probs.argmax(-1).astype(np.int32)
    labels[~mask] = -1
    sorted_p = np.sort(probs, axis=-1)
    confidence = sorted_p[..., -1]
    margin = sorted_p[..., -1] - sorted_p[..., -2]
    return {"names": MATERIAL_NAMES, "probs": probs, "data": data, "labels": labels,
            "confidence": confidence, "margin": margin, "features": {"smooth": smooth, "contrast": contrast}}
