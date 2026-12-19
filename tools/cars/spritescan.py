"""Splits a top-down car sprite into its parts: paint, glass, roof, tyres, lamps, chrome.

The sprites are the only ground truth for the cars' shapes, so the model builder needs more than an outline: it needs to
know where the cabin is, where the glass sits inside it, where the wheels are, and how tall the body reads at every
point. None of that is labelled in the data, so this module recovers it from the pixels:

1. **Colour clustering** (k-means over the opaque pixels, in plain RGB) separates the palette into a few areas. The
   biggest saturated cluster is the paint, the darkest is the dark parts (tyres, glass, shut lines), the brightest is
   the chrome and the lamps. A black car and a yellow car go through the same code: the labels are relative.
2. **Wheels** are the dark blobs that touch the sprite's left or right edge and sit away from the centre line.
3. **Glass** is measured along the sprite's centre line: the **roof** is the long bright stretch there, and the
   windscreen and the rear window are the bands of *another hue* right in front of and behind it (the distance of
   each row's chromaticity to the body's own paint — a dark bonnet is the same paint in shade, a window is not).
   A convertible is one dark glass canopy and is reported as such. Where the art gives nothing, the game's car
   table places the cabin instead.
4. **Lamps** are the bright blobs at the front (top) and the rear (bottom) of the sprite.
5. **Height** comes from the distance to the silhouette's edge (a car's body is a dome: higher in the middle) plus
   the sprite's own brightness as detail, so a bonnet scoop, a turret or a flat bed shows up in the relief. The glass
   is sunk a little, which is what makes the windscreen read as a windscreen and not as a stripe.

Everything is returned in the sprite's own pixels, plus masks a debug image can be drawn from, so the segmentation can
be looked at instead of trusted. `python3 tools/cars/spritescan.py --cars ... --atlases ... --out ...` writes, for each
car, the sprite next to its parts and a `parts.json` with the measurements.
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import argparse
import json
import math
import os
import sys
from collections import deque

import numpy as np
from PIL import Image, ImageDraw

PAINT, DARK, BRIGHT, OTHER = 0, 1, 2, 3
ROLE_COLOURS = [(0.80, 0.25, 0.20), (0.10, 0.10, 0.12), (0.95, 0.90, 0.45), (0.35, 0.45, 0.75)]


def rgb_of(art):
    rgba = np.asarray(art.convert("RGBA"), dtype=np.float32) / 255.0
    return rgba[..., :3], rgba[..., 3] >= 0.5


def luminance(rgb):
    return 0.299 * rgb[..., 0] + 0.587 * rgb[..., 1] + 0.114 * rgb[..., 2]


def saturation(rgb):
    hi = rgb.max(axis=2)
    lo = rgb.min(axis=2)
    return (hi - lo) / np.maximum(hi, 1e-6)


def _chromaticity(rgb):
    total = np.maximum(rgb.sum(axis=2, keepdims=True), 1e-4)
    return rgb / total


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
    model specs (cars.py) and the per-pixel analyser (spritemap.py)."""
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
    chroma = _chromaticity(rgb)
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


def kmeans(points, k, iterations=25, seed=7):
    """Plain Lloyd's algorithm with k-means++ seeding: the sprites are small, and this needs no dependency."""
    rng = np.random.default_rng(seed)
    n = len(points)
    if n == 0:
        return np.zeros((0, 3), np.float32), np.zeros(0, np.int32)
    k = min(k, n)
    centres = [points[rng.integers(n)]]
    for _ in range(k - 1):
        d = np.min(((points[:, None, :] - np.array(centres)[None, :, :]) ** 2).sum(axis=2), axis=1)
        total = d.sum()
        centres.append(points[rng.choice(n, p=(d / total) if total > 0 else None)])
    centres = np.array(centres, dtype=np.float32)
    labels = np.zeros(n, np.int32)
    for _ in range(iterations):
        distances = ((points[:, None, :] - centres[None, :, :]) ** 2).sum(axis=2)
        labels = distances.argmin(axis=1)
        for i in range(len(centres)):
            group = points[labels == i]
            if len(group):
                centres[i] = group.mean(axis=0)
    return centres, labels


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


def distance_inside(mask):
    """Distance in pixels from each inside pixel to the nearest outside pixel (the silhouette's edge)."""
    height, width = mask.shape
    dist = np.full(mask.shape, 1e9, np.float32)
    queue = deque()
    for y in range(height):
        for x in range(width):
            if not mask[y, x]:
                continue
            edge = False
            for ny, nx in ((y - 1, x), (y + 1, x), (y, x - 1), (y, x + 1)):
                if ny < 0 or ny >= height or nx < 0 or nx >= width or not mask[ny, nx]:
                    edge = True
                    break
            if edge:
                dist[y, x] = 0.0
                queue.append((y, x))
    while queue:
        cy, cx = queue.popleft()
        for ny, nx in ((cy - 1, cx), (cy + 1, cx), (cy, cx - 1), (cy, cx + 1)):
            if 0 <= ny < height and 0 <= nx < width and mask[ny, nx] and dist[ny, nx] > dist[cy, cx] + 1.0:
                dist[ny, nx] = dist[cy, cx] + 1.0
                queue.append((ny, nx))
    return np.where(mask, dist, 0.0)


def box_blur(values, radius=1):
    out = np.array(values, dtype=np.float32, copy=True)
    for _ in range(radius):
        out = (np.roll(out, 1, axis=0) + out * 2.0 + np.roll(out, -1, axis=0)) / 4.0
        if out.ndim > 1:
            out = (np.roll(out, 1, axis=1) + out * 2.0 + np.roll(out, -1, axis=1)) / 4.0
    return out


def row_runs(values, y0, y1):
    """The runs of True in `values[y0..y1]` as inclusive (first, last) row pairs."""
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


def smooth_rows(values, y0, y1, radius=1):
    """A 3-tap box blur along the rows, leaving the ends and the NaN gaps alone."""
    out = np.array(values, dtype=np.float32, copy=True)
    for y in range(y0 + radius, y1 - radius + 1):
        window = values[y - radius:y + radius + 1]
        if not np.isnan(window).any():
            out[y] = float(window.mean())
    return out


def outline_loops(mask):
    """The silhouette's boundary as closed polylines, in pixel coordinates: the flank of a car is one continuous wall,
    and a wall built per grid cell leaves a comb of gaps between the cells of a staircase edge."""
    height, width = mask.shape
    segments = {}
    for y in range(height):
        for x in range(width):
            if not mask[y, x]:
                continue
            # Each side of an inside pixel whose neighbour is outside is one boundary segment, kept in an order that
            # keeps the inside on the left, so the loops come out consistently wound.
            if y == 0 or not mask[y - 1, x]:
                segments.setdefault((x, y), []).append((x + 1, y))
            if x + 1 >= width or not mask[y, x + 1]:
                segments.setdefault((x + 1, y), []).append((x + 1, y + 1))
            if y + 1 >= height or not mask[y + 1, x]:
                segments.setdefault((x + 1, y + 1), []).append((x, y + 1))
            if x == 0 or not mask[y, x - 1]:
                segments.setdefault((x, y + 1), []).append((x, y))
    loops = []
    used = 0
    for start in list(segments):
        while segments.get(start):
            loop = [start]
            current = start
            guard = 0
            while segments.get(current) and guard < 100000:
                guard += 1
                nxt = segments[current].pop(0)
                loop.append(nxt)
                current = nxt
                if current == start:
                    break
            if len(loop) > 3:
                loops.append(loop)
            used += 1
            if used > 4096:
                break
    return loops


def chaikin(points, passes=2):
    """Rounded polyline: the raw edge is a staircase of single pixels, and a car's flank is not."""
    out = list(points)
    for _ in range(passes):
        rounded = []
        for i in range(len(out) - 1):
            x0, y0 = out[i]
            x1, y1 = out[i + 1]
            rounded.append((0.75 * x0 + 0.25 * x1, 0.75 * y0 + 0.25 * y1))
            rounded.append((0.25 * x0 + 0.75 * x1, 0.25 * y0 + 0.75 * y1))
        rounded.append(rounded[0])
        out = rounded
    return out


class SpriteParts:
    """One sprite, taken apart. Everything is in the sprite's pixel grid (the returned arrays are portrait: the car's
    length runs down the image)."""

    def __init__(self, art, info=None, scale=1.0, trust_art=False):
        # How much bigger the art is than the 64-pixel sprite: the constants that count pixels (how close to the
        # edge a tyre has to be, how big an enclosed hole is) grow with it. The upscaled art is 4x.
        self.scale = float(scale)
        """`info` is the car's own table entry (car_info). Its window offsets are what says where the cabin is: a
        top-down sprite shades a windscreen and a bonnet the same way, so the pixels alone put the cabin in the wrong
        place on half the cars. The sprite still decides the outline, the wheels, the lamps and the relief."""
        rgb, mask = rgb_of(art)
        if not mask.any():
            raise ValueError("empty sprite")
        if mask.shape[1] > mask.shape[0]:
            # Portrait on purpose: row 0 is the front of the car, so the rest of the code has one orientation. (No
            # car sprite is landscape — all 83 are drawn upright — this is only a guard for an odd sheet.)
            rgb = np.rot90(rgb, 3)
            mask = np.rot90(mask, 3)
        # The game draws a sprite quad with uv (0, 0) at the car's left-rear corner (Draw::DrawFigure: vertex 0 is
        # (-half_w, -half_h) with u = v = 0), so the art's first row is the *rear* of the car and its last row the
        # front — the front lamps' pixels sit in the lower rows, the tail lights in the upper ones. The art is turned
        # over once here, so that row 0 is the front everywhere below and in the spec the model is built from.
        rgb = rgb[::-1]
        mask = mask[::-1]
        self.rgb = np.ascontiguousarray(rgb)
        self.mask = np.ascontiguousarray(mask)
        self.height, self.width = self.mask.shape
        self.info = info
        # For a car whose body shape is declared (tools/cars/vehicle_types.py: BODY_SHAPES): the art is the shape, and the
        # table's window offsets only fill in what the sprite does not show (see _reconcile_cabin).
        self.trust_art = bool(trust_art)
        self._segment()

    def _segment(self):
        lum = luminance(self.rgb)
        sat = saturation(self.rgb)
        centres, labels = kmeans(self.rgb[self.mask], 5)
        self.cluster = np.full(self.mask.shape, -1, np.int32)
        self.cluster[self.mask] = labels
        counts = np.bincount(labels, minlength=len(centres)).astype(np.float32)
        share = counts / max(1.0, counts.sum())
        centre_lum = np.array([float(luminance(c[None, None, :])[0, 0]) for c in centres], np.float32)
        median_lum = float(np.median(lum[self.mask]))

        # The roles are relative to the sprite's own median brightness, so a black car and a white one are split the
        # same way: much darker than the body is the dark parts (tyres, glass, shut lines), much brighter is chrome
        # and lamps, and everything between is paint. A cluster must hold a real area to be named.
        self.dark_mask = np.zeros(self.mask.shape, bool)
        self.bright_mask = np.zeros(self.mask.shape, bool)
        self.paint_mask = np.zeros(self.mask.shape, bool)
        for i in range(len(centres)):
            if share[i] < 0.02:
                continue
            if centre_lum[i] < median_lum * 0.62:
                self.dark_mask |= self.cluster == i
            elif centre_lum[i] > median_lum * 1.45:
                self.bright_mask |= self.cluster == i
            else:
                self.paint_mask |= self.cluster == i
        if not self.paint_mask.any():
            self.paint_mask = np.argmax(counts) == self.cluster
        self.paint_mask &= self.mask
        self.dark_mask &= self.mask
        self.bright_mask &= self.mask
        self.paint_lum = float(np.median(lum[self.paint_mask])) if self.paint_mask.any() else median_lum
        if self.scale > 1.0:
            # On a smoothed upscaled sprite the k-means clusters split the gradients rather than the parts: the tyre
            # fades into the shadow under the car and the lamp highlight stops being a cluster of its own, so the
            # wheels and the lamps go missing. The roles go straight off the luminance against the paint's own,
            # which does not care how smooth the edges are.
            self.dark_mask = (lum < self.paint_lum * 0.72) & self.mask
            self.bright_mask = (lum > self.paint_lum * 1.35) & self.mask & ~self.dark_mask
        self.role = np.full(self.mask.shape, OTHER, np.int32)
        self.role[self.paint_mask] = PAINT
        self.role[self.dark_mask] = DARK
        self.role[self.bright_mask] = BRIGHT

        # The art's edge is dithered: a majority filter over the silhouette removes the speckle that would otherwise
        # become spikes on the model, and small enclosed holes (a highlight the palette dropped) are filled in.
        smooth = box_blur(self.mask.astype(np.float32), 1) >= 0.5
        holes = ~smooth
        labels, count = components(holes)
        for i in range(1, count + 1):
            ys_i, xs_i = np.nonzero(labels == i)
            if 0 < len(ys_i) <= 24 * self.scale * self.scale and ys_i.min() > 0 and xs_i.min() > 0:
                smooth[ys_i, xs_i] = True
        self.body_mask = smooth & self.mask | (self.mask & smooth)
        self.body_mask = smooth
        self._find_wheels()
        self._find_glass()
        self._find_lamps()
        self._build_height()

    def _expected_axle_rows(self):
        """The rows the game's wheel offsets place the axles on, in sprite pixels; [] without a table entry."""
        if not self.info or not self.info.get("h"):
            return []
        scale_rows = self.height / float(self.info["h"])
        rows = []
        for key in ("front_wheel", "rear_wheel"):
            if key in self.info:
                rows.append(self.height * 0.5 - self.info[key] * scale_rows)
        return rows

    def _find_wheels(self):
        """Dark blobs that touch the sprite's left or right edge and sit off the centre line: the tyres.

        A dark flank shadow or side skirt runs the length of the car and touches the same edge; the old test took
        that whole strip for a wheel (on the B-Type a 57-pixel-tall blob became a "tyre" and its box swallowed the
        roof). A tyre seen from above is a short blob: it is bounded in both directions and, when the car table has
        axle offsets, sits around one of them."""
        dark = self.dark_mask & self.mask
        labels, count = components(dark)
        ys, xs = np.nonzero(self.mask)
        x0, x1 = xs.min(), xs.max()
        y0, y1 = ys.min(), ys.max()
        centre = (x0 + x1) * 0.5
        half = max(1.0, (x1 - x0) * 0.5)
        body_w = max(1.0, float(x1 - x0 + 1))
        body_h = max(1.0, float(y1 - y0 + 1))
        axle_rows = self._expected_axle_rows()
        wheels = []
        tyre = np.zeros(self.mask.shape, bool)
        lum = luminance(self.rgb)
        soft_dark = (lum < self.paint_lum * 0.88) & self.mask & ~self.bright_mask

        def fits_wheel(bx0, bx1, by0, by1):
            rx = (bx1 - bx0 + 1) * 0.5
            ry = (by1 - by0 + 1) * 0.5
            # Size and aspect of a wheel, not of a flank: each side is bounded, a tyre is not wider than it is
            # long from above, and the game's art is small.
            if rx > body_w * 0.155 or ry > body_h * 0.115 or ry < rx * 0.55:
                return False
            if axle_rows:
                cy = (by0 + by1) * 0.5
                if min(abs(cy - row) for row in axle_rows) > body_h * 0.13:
                    return False
            return True

        for i in range(1, count + 1):
            ys_i, xs_i = np.nonzero(labels == i)
            if len(ys_i) < 0.002 * self.mask.sum():
                continue
            bx0, bx1 = xs_i.min(), xs_i.max()
            by0, by1 = ys_i.min(), ys_i.max()
            reach = int(round(2 * self.scale))
            touches_side = bx0 <= x0 + reach or bx1 >= x1 - reach
            off_centre = abs(((bx0 + bx1) * 0.5) - centre) > half * 0.45
            if touches_side and off_centre and fits_wheel(bx0, bx1, by0, by1):
                wheels.append({
                    "x": float((bx0 + bx1) * 0.5),
                    "y": float((by0 + by1) * 0.5),
                    "rx": float((bx1 - bx0 + 1) * 0.5),
                    "ry": float((by1 - by0 + 1) * 0.5),
                    "area": int(len(ys_i)),
                })
                tyre |= labels == i

        # A sprite whose dark side trim is fused with the wheel gives no bounded blob. The table still knows the
        # axle rows, so take the dark pixels in a small window around each expected axle and edge as that wheel,
        # rather than leaving the model without tyres.
        if axle_rows and len(wheels) < len(axle_rows) * 2:
            reach = int(round(2 * self.scale))
            win_half = max(2.0, body_h * 0.065)
            win_w = max(3.0, body_w * 0.22)
            for row in axle_rows:
                for side in (-1.0, 1.0):
                    if any(abs(w["y"] - row) <= body_h * 0.11 and (w["x"] - centre) * side > 0 for w in wheels):
                        continue
                    wy0 = max(y0, int(round(row - win_half)))
                    wy1 = min(y1, int(round(row + win_half)))
                    if side < 0:
                        wx0, wx1 = x0, min(x1, int(round(x0 + win_w)))
                    else:
                        wx0, wx1 = max(x0, int(round(x1 - win_w))), x1
                    win = np.zeros(self.mask.shape, bool)
                    win[wy0:wy1 + 1, wx0:wx1 + 1] = True
                    local = (dark | soft_dark) & win
                    if not local.any():
                        continue
                    lcomps, ln = components(local)
                    best = None
                    best_area = 0
                    for ci in range(1, ln + 1):
                        comp = lcomps == ci
                        cy_i, cx_i = np.nonzero(comp)
                        if not len(cy_i):
                            continue
                        touches = (cx_i.min() <= x0 + reach) if side < 0 else (cx_i.max() >= x1 - reach)
                        if touches and len(cy_i) > best_area:
                            best = (comp, cx_i, cy_i)
                            best_area = len(cy_i)
                    if best is None:
                        continue
                    comp, lx, ly = best
                    bx0, bx1 = int(lx.min()), int(lx.max())
                    by0, by1 = int(ly.min()), int(ly.max())
                    wheels.append({
                        "x": float((bx0 + bx1) * 0.5), "y": float((by0 + by1) * 0.5),
                        "rx": float((bx1 - bx0 + 1) * 0.5), "ry": float((by1 - by0 + 1) * 0.5),
                        "area": int(comp.sum()),
                    })
                    tyre |= comp
        # One wheel per axle and side: the bounded blob and the window fallback can both find the same wheel,
        # and a large dark blob can spawn a second candidate beside it. Keep the candidate closest to the table's
        # axle (or the four largest when the table has no axles).
        if axle_rows:
            kept = []
            for row in axle_rows:
                for side in (-1.0, 1.0):
                    cands = [w for w in wheels
                             if abs(w["y"] - row) <= body_h * 0.14 and (w["x"] - centre) * side > 0]
                    if cands:
                        kept.append(min(cands, key=lambda w: (abs(w["y"] - row), -w["area"])))
            if kept:
                wheels = kept
        if len(wheels) > 4:
            wheels = sorted(wheels, key=lambda w: -w["area"])[:4]
        wheels.sort(key=lambda w: w["y"])
        self.wheels = wheels
        # Rebuild the tyre mask from the final wheels only: a rejected fallback/overlapping candidate must not
        # leave paint labelled as rubber.
        tyre = np.zeros(self.mask.shape, bool)
        for w in wheels:
            wx0 = int(round(w["x"] - w["rx"]))
            wx1 = int(round(w["x"] + w["rx"]))
            wy0 = int(round(w["y"] - w["ry"]))
            wy1 = int(round(w["y"] + w["ry"]))
            box = np.zeros(self.mask.shape, bool)
            box[max(0, wy0):min(self.height, wy1 + 1), max(0, wx0):min(self.width, wx1 + 1)] = True
            tyre |= box & (dark | soft_dark)
        self.tyre_mask = tyre

    def _split_post(self, rows, x0, x1):
        """The pillar down the middle of a split windscreen: where it stands and how wide it is.

        Classic cars are drawn with a paint-coloured strip down the middle of the windscreen. Two readings, both of
        the same rows: glass at the flanks and none on the centre line (the post is a hole in the glass mask), or a
        centre column brighter than the glass either side of it (the Romero's gold V, the cop car's pale post). The
        width comes from the columns that fail the glass test / pass the brightness test inside the middle quarter of
        the screen, as a fraction of the body's width there (`w`), and `x` is the post's own centre offset from the
        screen's centre in half-widths (a car whose post is off-centre gets it off-centre)."""
        out = {"present": False, "x": 0.0, "w": 0.0}
        if not rows or self.glass_mask is None or self.glass_mask.size == 0:
            return out
        r0, r1 = int(rows[0]), int(rows[1])
        if r1 < r0 or r1 >= self.height:
            return out
        body = self.mask[r0:r1 + 1] & ~self.tyre_mask[r0:r1 + 1]
        glass = self.glass_mask[r0:r1 + 1]
        if body.sum() < 4:
            return out
        centre = (x0 + x1) * 0.5
        half = max(1.0, (x1 - x0) * 0.5)
        cols = np.arange(self.width)[None, :]
        middle = np.abs(cols - centre) <= max(1.5, half * 0.10)
        flanks = (np.abs(cols - centre) > half * 0.18) & (np.abs(cols - centre) <= half * 0.65)
        near = body & middle
        far = body & flanks
        if near.sum() < 2 or far.sum() < 2:
            return out
        centre_glass = float((glass & near).sum()) / float(near.sum())
        flank_glass = float((glass & far).sum()) / float(far.sum())
        span = max(1.0, float(x1 - x0))
        if flank_glass >= 0.35 and flank_glass - centre_glass >= 0.25:
            # The hole: per column of the middle quarter, the share of the band's rows with no glass in it.
            lo = int(round(centre - half * 0.25))
            hi = int(round(centre + half * 0.25))
            counts = []
            for col in range(max(0, lo), min(self.width, hi + 1)):
                rows_with_body = body[:, col]
                if rows_with_body.sum() < 2:
                    continue
                empty = float((~glass[:, col] & rows_with_body).sum()) / float(rows_with_body.sum())
                counts.append((col, empty))
            if counts:
                post_cols = [col for col, empty in counts if empty >= 0.6]
                if post_cols:
                    out = {"present": True, "x": round(((min(post_cols) + max(post_cols)) * 0.5 - centre) / half, 3),
                           "w": round(float(len(post_cols)) / span, 3)}
                    return out
            return {"present": True, "x": 0.0, "w": 0.0}
        # The art also draws the pillar as a lighter strip: the centre column of the band is brighter than the glass
        # either side of it (the Romero's gold V, the cop car's pale post). Above a tenth of the range is a post, not
        # the glare a windscreen's own highlight leaves — that one sits in the middle of the band's rows, not in the
        # centre column.
        lum = luminance(self.rgb[r0:r1 + 1])
        centre_lum = float(lum[near].mean()) if near.any() else 0.0
        flank_lum = float(lum[far].mean()) if far.any() else 0.0
        if not (flank_lum > 0.02 and centre_lum - flank_lum >= 0.12):
            return out
        lo = int(round(centre - half * 0.25))
        hi = int(round(centre + half * 0.25))
        threshold = flank_lum + 0.55 * (centre_lum - flank_lum)
        bright_cols = []
        for col in range(max(0, lo), min(self.width, hi + 1)):
            rows_with_body = body[:, col]
            if rows_with_body.sum() < 2:
                continue
            if float(lum[:, col][rows_with_body].mean()) >= threshold:
                bright_cols.append(col)
        if bright_cols:
            out = {"present": True, "x": round(((min(bright_cols) + max(bright_cols)) * 0.5 - centre) / half, 3),
                   "w": round(float(len(bright_cols)) / span, 3)}
        else:
            out = {"present": True, "x": 0.0, "w": 0.0}
        return out

    def _windscreen_split(self, rows, x0, x1):
        """Two panes with a pillar between them (see _split_post)."""
        return bool(self._split_post(rows, x0, x1).get("present"))

    def _glass_band(self, rows, x0, x1):
        """How wide a screen band is and how round its corners are, read off the glass mask itself.

        `half` is the widest the glass gets in the band, as a fraction of the body's own half width on that row (a
        wide screen measures 0.8, a screen framed by thick pillars 0.55). `corner_front` / `corner_rear` are the
        share of the band's length over which the glass narrows away from that width at each end — the rounded
        corners the sprite draws. A band with square ends measures 0 at both."""
        out = {"half": 0.0, "corner_front": 0.0, "corner_rear": 0.0}
        if not rows or self.glass_mask is None or self.glass_mask.size == 0:
            return out
        r0, r1 = int(rows[0]), int(rows[1])
        r0, r1 = max(0, r0), min(self.height - 1, r1)
        if r1 < r0:
            return out
        body = self.mask & ~self.tyre_mask
        centre = (x0 + x1) * 0.5
        widths = []
        for y in range(r0, r1 + 1):
            xs = np.nonzero(self.glass_mask[y])[0]
            bx = np.nonzero(body[y])[0]
            if not len(xs) or not len(bx):
                widths.append(0.0)
                continue
            body_half = max(1.0, (bx.max() - bx.min() + 1) * 0.5)
            glass_half = float(max(abs(xs.min() - centre), abs(xs.max() - centre)) + 1.0)
            widths.append(min(1.05, glass_half / body_half))
        if not widths:
            return out
        wide = max(widths)
        # Nearly no glass in the band means the band is not the art's (a band placed from the game's table for a
        # vehicle whose sprite shows no screen): reporting 0.1 of the body's width as the pane made the model build a
        # windscreen a hand's width wide instead of falling back on the generic rule.
        if wide < 0.30:
            return out
        threshold = wide * 0.90
        n = len(widths)
        front = next((i for i, w in enumerate(widths) if w >= threshold), 0)
        rear = next((i for i, w in enumerate(reversed(widths)) if w >= threshold), 0)
        out = {"half": round(wide, 3), "corner_front": round(front / float(n), 3),
               "corner_rear": round(rear / float(n), 3)}
        return out

    def _table_cabin_rows(self):
        """The cabin as the game's own car table puts it, in sprite rows: front and rear window offsets along the
        body. None when the entry has no usable offsets."""
        if not self.info:
            return None
        width_px = self.info.get("w", 0) * 1.0
        length_px = self.info.get("h", 0) * 1.0
        if length_px <= 0:
            return None
        front = self.info.get("front_window")
        rear = self.info.get("rear_window")
        if front is None or rear is None:
            return None
        # The table's offsets are pixels from the car's centre, positive towards the front; sprite row 0 is the front.
        row_front = (length_px * 0.5 - front) / length_px * self.height
        row_rear = (length_px * 0.5 - rear) / length_px * self.height
        y0, y1 = sorted((row_front, row_rear))
        y0 = max(0.0, min(self.height - 1.0, y0))
        y1 = max(y0 + 1.0, min(self.height - 1.0, y1))
        if y1 - y0 < self.height * 0.08:
            return None
        return int(round(y0)), int(round(y1))

    def _centre_profile(self):
        """The sprite read along its centre line: per row the mean luminance and the mean chromaticity (the colour
        with its brightness divided out) inside the middle third of the body. This is the axis a cabin is read along:
        the roof, the windscreen and the rear window are bands of rows there."""
        body = self.mask & ~self.tyre_mask
        ys, xs = np.nonzero(body)
        if not len(ys):
            return None
        x0, x1 = int(xs.min()), int(xs.max())
        y0, y1 = int(ys.min()), int(ys.max())
        centre = (x0 + x1) * 0.5
        half = max(1.0, (x1 - x0) * 0.5)
        lo = int(round(centre - half * 0.34))
        hi = int(round(centre + half * 0.34))
        lum = luminance(self.rgb)
        L = np.full(self.height, np.nan, np.float32)
        C = np.full((self.height, 3), np.nan, np.float32)
        for y in range(y0, y1 + 1):
            sel = body[y, lo:hi + 1]
            if sel.sum() < 2:
                continue
            seg = self.rgb[y, lo:hi + 1][sel]
            L[y] = float(lum[y, lo:hi + 1][sel].mean())
            mean = seg.mean(axis=0)
            C[y] = mean / max(1e-4, float(mean[0] * 0.299 + mean[1] * 0.587 + mean[2] * 0.114))
        return y0, y1, L, C

    def _measured_windows(self):
        """The cabin as the art draws it: the roof is the long bright stretch along the centre line, the windscreen is
        the band of *another colour* in front of it, the rear window the same band behind it.

        The sprites paint the glass in the palette's window colours (cool blue-violet, light at the highlight, dark in
        the shade) while the bonnet, the roof and the boot are all the body's paint, only at different brightnesses.
        So the glass is measured by hue, not by darkness: the chromaticity distance of each row to the body's own
        paint. That separates a windscreen from a dark bonnet (which is the same paint, just in shade). A car painted
        in a cool colour throughout (a pale van) or with a dark roof fails the test and gets None, and the caller falls
        back on the game's car table, which at least knows in which half of the body the cabin sits."""
        profile = self._centre_profile()
        if profile is None:
            return None
        y0, y1, L, C = profile
        n = y1 - y0 + 1
        if n < 24:
            return None
        S = smooth_rows(L, y0, y1, 1)
        ref = float(np.nanpercentile(S[y0:y1 + 1], 88))
        if not np.isfinite(ref) or ref <= 0.05:
            return None
        # The roof: the longest bright run, inside the body rather than at one end.
        # The body's own paint: the chromaticity of the bright rows.
        paint_rows = np.zeros(self.height, bool)
        paint_rows[y0:y1 + 1] = S[y0:y1 + 1] >= 0.75 * ref
        paint_rows &= np.isfinite(C[:, 0])
        if not paint_rows.any():
            return None
        paint = np.median(C[paint_rows], axis=0)
        distance = np.full(self.height, np.nan, np.float32)
        for y in range(y0, y1 + 1):
            if np.isfinite(C[y, 0]):
                distance[y] = float(np.linalg.norm(C[y] - paint))
        distance = smooth_rows(distance, y0, y1, 1)
        # The roof: the longest bright run, inside the body rather than at an end.
        roof_runs = [(a, b) for a, b in row_runs(np.isfinite(S) & (S >= 0.80 * ref), y0, y1)
                     if b - a + 1 >= max(6, 0.16 * n)]
        roof = None
        if roof_runs:
            candidate = max(roof_runs, key=lambda r: r[1] - r[0])
            if 0.12 * n <= (candidate[0] + candidate[1]) * 0.5 - y0 <= 0.88 * n and \
                    candidate[0] - y0 >= 0.08 * n and y1 - candidate[1] >= 0.08 * n:
                roof = candidate
        if roof is None:
            # No bright roof: a convertible or a roadster is drawn as one dark glass canopy. The whole cool run is
            # the cabin then, and its two ends are the raked windscreen and the rear window. The run is read on the
            # chromaticity alone: the glare down the middle of a canopy is less dark than the 0.60*ref cap (it is a
            # reflection on glass, still cool) and that cap cut the canopy in two, leaving the model's cabin half
            # as long as the sprite's (the Beamer's ran 50..67 % of the body instead of 48..83 %, the Minx's and
            # the Arachnid's alike).
            runs = [(a, b) for a, b in row_runs(np.isfinite(distance) & (distance > 0.20), y0, y1)
                    if b - a + 1 >= max(6, 0.18 * n)]
            if not runs:
                return None
            canopy = max(runs, key=lambda r: r[1] - r[0])
            if canopy[0] - y0 < 0.08 * n or y1 - canopy[1] < 0.08 * n:
                return None
            span = canopy[1] - canopy[0]
            return {"roof": (int(canopy[0] + 0.25 * span), int(canopy[1] - 0.25 * span)),
                    "windscreen": (int(canopy[0]), int(canopy[0] + 0.25 * span)),
                    "rear_window": (int(canopy[1] - 0.25 * span), int(canopy[1])),
                    "canopy": True}
        peak = float(np.nanmax(distance[y0:y1 + 1])) if np.isfinite(distance[y0:y1 + 1]).any() else 0.0
        if peak < 0.12:
            return {"roof": (int(roof[0]), int(roof[1])), "windscreen": None, "rear_window": None, "canopy": False}
        candidate = np.isfinite(distance) & (distance > max(0.16, 0.55 * peak)) & np.isfinite(S) & (S < 0.90 * ref)
        runs = [(a, b) for a, b in row_runs(candidate, y0, y1) if b - a + 1 >= max(2, int(0.012 * n))]
        # A highlight down the middle of a windscreen can split its band in two: join runs one row apart.
        joined = []
        for run in runs:
            if joined and run[0] - joined[-1][1] <= 2:
                joined[-1] = (joined[-1][0], run[1])
            else:
                joined.append(run)
        gap = max(2, int(round(0.06 * n)))
        longest = max(3.0, 0.30 * n)
        before = [r for r in joined if r[1] <= roof[0] and roof[0] - r[1] <= gap
                  and r[1] - r[0] + 1 <= longest and r[0] - y0 >= 0.02 * n]
        after = [r for r in joined if r[0] >= roof[1] and r[0] - roof[1] <= gap
                 and r[1] - r[0] + 1 <= longest]
        windscreen = max(before, key=lambda r: r[1]) if before else None
        if windscreen is None:
            # A windscreen the art paints dark but neutral (no hue shift against the paint) is invisible to the
            # chromaticity test above: fall back on the row's own darkness, in the same gap before the roof. The
            # band still has to look like a screen (a share of the body's length a windscreen can be — the measured
            # ones run 2-16 %, a dark run of 23 % is a bonnet shadow) and to agree with the game's table offset,
            # which is the only other thing that says where the cabin is. That rejects the bonnet shadows the
            # darkness alone would take (Shark 11-34 %, Pickup 14-27 % against table 32-35 % and 25-28 %).
            dark = np.isfinite(S) & (S < 0.60 * ref)
            dark_runs = [(a, b) for a, b in row_runs(dark, y0, y1) if 0.02 * n <= b - a + 1 <= 0.16 * n]
            dark_before = [r for r in dark_runs
                           if r[1] <= roof[0] and roof[0] - r[1] <= gap and r[0] - y0 >= 0.02 * n]
            if dark_before:
                pick = max(dark_before, key=lambda r: r[1])
                table = self._table_cabin_rows()
                if table is None or abs((pick[0] + pick[1]) * 0.5 - table[0]) <= 0.045 * n:
                    windscreen = pick
        rear = min(after, key=lambda r: r[0]) if after else None
        # The roof runs from one window to the other: the bright run stops where the glass starts, and the couple of
        # shaded rows between them are the roof's edge, not a gap in the layout.
        roof_lo = windscreen[1] + 1 if windscreen else roof[0]
        roof_hi = rear[0] - 1 if rear else roof[1]
        if roof_hi - roof_lo + 1 >= max(4, int(0.08 * n)):
            roof = (roof_lo, roof_hi)
        return {"roof": (int(roof[0]), int(roof[1])),
                "windscreen": (int(windscreen[0]), int(windscreen[1])) if windscreen else None,
                "rear_window": (int(rear[0]), int(rear[1])) if rear else None,
                "canopy": False}

    def _reconcile_cabin(self, measured, table_rows, y0, y1):
        """Joins the art's bands with the game's own car table: the table knows where the side windows sit along the
        body (they are the offsets the game itself smashes a window at), the art knows what the glass looks like.
        Where the art is confident the two agree to a row or two; where the art is fooled — a taxi sign over the roof,
        a checker stripe down the bonnet splitting the bright run in two, a van's whole body being one bright box —
        the table says where the cabin is and the art only refines the screens at its two ends."""
        if table_rows is None:
            return measured
        if measured is None:
            measured = {"roof": None, "windscreen": None, "rear_window": None, "canopy": False}
        t0, t1 = table_rows
        span = float(t1 - t0)
        length = float(max(1, y1 - y0))
        if span < 0.12 * length:
            return measured
        if measured.get("canopy") and measured.get("roof"):
            # A convertible is drawn as one glass canopy: it is the cabin, so it has to cover the table's cabin
            # rather than sit beside it.
            c0, c1 = measured["roof"]
            overlap = min(c1, t1) - max(c0, t0)
            return measured if overlap >= 0.6 * max(1.0, c1 - c0) else None
        # The table's front_window/rear_window are the side-window offsets the game uses to smash a window, not the
        # screen rows the artist drew: on a long-hooded coupe/saloon the windscreen can sit several rows behind the
        # table offset while the art is right (B-Type: art 41..46, table row 34; Furore GT 53..54 vs 41). The old
        # 3 % window rejected those, replaced the art's screens with table bands and put the roof over the painted
        # windscreen. A 10 % window still rejects a band the art found in the wrong end of the car (a taxi sign or
        # chrome stripe, e.g. Taxi Xpress 76..77 vs 34) but keeps the art's own screens where they are plausible.
        tol = 0.10 * length
        depth = max(2.0, 0.055 * span)
        ws = measured.get("windscreen")
        rw = measured.get("rear_window")
        if self.trust_art and measured.get("roof"):
            # A declared body shape: the art is the shape. Where the game's car table puts the side windows is not
            # where the screens are drawn — on the A-Type the table's offset sits sixteen rows (12 % of the body)
            # ahead of the windscreen the sprite draws, which put the whole windscreen on the bonnet and left a roof
            # half the car long. So the measured screens are kept even when they disagree with the table, and the
            # table only supplies the band the art did not give (a rear window the sprite does not paint).
            ws_measured = bool(ws)
            rw_measured = bool(rw)
        else:
            ws_measured = bool(ws and ws[0] - tol <= t0 <= ws[1] + tol)
            rw_measured = bool(rw and rw[0] - tol <= t1 <= rw[1] + tol)
        windscreen = ws if ws_measured else (int(t0), int(t0 + depth))
        rear_window = rw if rw_measured else (int(t1 - depth), int(t1))
        roof_lo = windscreen[1] + 1
        roof_hi = rear_window[0] - 1
        if roof_hi - roof_lo + 1 < 0.35 * span:
            roof_lo = int(t0 + 0.08 * span)
            roof_hi = int(t1 - 0.09 * span)
            windscreen = (int(t0), roof_lo - 1)
            rear_window = (roof_hi + 1, int(t1))
            ws_measured = rw_measured = False
        return {"roof": (roof_lo, roof_hi), "windscreen": windscreen, "rear_window": rear_window,
                "canopy": False, "synthetic": ([] if ws_measured else ["windscreen"]) +
                ([] if rw_measured else ["rear_window"])}

    def _find_glass(self):
        """The windows of the sprite, plus the two measurements taken on the glass that was found: the split
        windscreen's post (`windscreen_post`) and the width / corner rounding of each screen band (`glass_band`)."""
        self._find_glass_rows()
        if not self.cabin:
            return
        x0, x1 = self.cabin.get("x0", 0), self.cabin.get("x1", 0)
        ws = self.cabin.get("windscreen")
        rw = self.cabin.get("rear_window")
        self.cabin["windscreen_post"] = self._split_post(ws, x0, x1)
        self.cabin["windscreen_split"] = bool(self.cabin["windscreen_post"].get("present"))
        synth = set(self.cabin.get("synthetic") or [])
        self.cabin["glass_band"] = {
            "windscreen": self._glass_band(ws, x0, x1) if "windscreen" not in synth
            else {"half": 0.0, "corner_front": 0.0, "corner_rear": 0.0},
            "rear_window": self._glass_band(rw, x0, x1) if "rear_window" not in synth
            else {"half": 0.0, "corner_front": 0.0, "corner_rear": 0.0}}

    def _find_glass_rows(self):
        """The windows of the sprite: the measured bands when the art yields them, the game's car table otherwise.

        `self.cabin` carries what the model builder needs: the row bands of the windscreen, the roof and the rear
        window (None where the art has none, which is normal for a van, whose glass is a vertical screen at the very
        front and barely shows from above)."""
        self.glass_mask = np.zeros(self.mask.shape, bool)
        self.roof_mask = np.zeros(self.mask.shape, bool)
        self.cabin = None
        body = self.mask & ~self.tyre_mask
        ys, xs = np.nonzero(body)
        if not len(ys):
            return
        x0, x1 = int(xs.min()), int(xs.max())
        y0, y1 = int(ys.min()), int(ys.max())
        width = max(1, x1 - x0 + 1)
        centre_x = (x0 + x1) * 0.5
        columns = np.arange(self.width)[None, :]
        band_body = (np.abs(columns - centre_x) <= width * 0.34) & body
        measured = self._measured_windows()
        measured = self._reconcile_cabin(measured, self._table_cabin_rows(), y0, y1)
        # The pixel classifier shared with the renderer: paint keeps the paint's saturation, so dark neutral glass
        # is not mistaken for paint and the glass bands below stop being rectangles filled across the whole body.
        layers = paint_layers(self.rgb, self.mask & self.body_mask, distance_inside(self.mask) <= 1.01)
        glass_like = layers["glass_like"] & body
        if measured is not None:
            # A measured windscreen the classifier finds no glass in is not a screen (the dark-band fallback in
            # _measured_windows can land on a bonnet's shadow): put the game table's band back for it. The rest of
            # the cabin — the roof the art gave, the rear window — stays as measured.
            ws = measured.get("windscreen")
            if ws and not measured.get("canopy") and "windscreen" not in (measured.get("synthetic") or []):
                band_rows = np.zeros(self.height, bool)
                band_rows[ws[0]:ws[1] + 1] = True
                mask_try = band_rows[:, None] & band_body & glass_like
                if int((mask_try.sum(axis=0) >= 2).sum()) < 5:
                    table_rows = self._table_cabin_rows()
                    if table_rows is not None:
                        t0, t1 = table_rows
                        depth = max(2.0, 0.055 * float(t1 - t0))
                        measured = dict(measured)
                        measured["windscreen"] = (int(t0), int(min(t1 - 1, t0 + depth)))
                        measured["synthetic"] = list(measured.get("synthetic") or []) + ["windscreen"]
            rows = np.zeros(self.height, bool)
            for key in ("windscreen", "rear_window"):
                span = measured[key]
                if span:
                    rows[span[0]:span[1] + 1] = True
            roof_rows = np.zeros(self.height, bool)
            roof_rows[measured["roof"][0]:measured["roof"][1] + 1] = True
            if measured.get("canopy"):
                rows |= roof_rows
                # A canopy car's roof is glass: keep the whole roof pane (its bright reflection included), but only
                # where the silhouette actually is.
                glass_like = glass_like | (roof_rows[:, None] & band_body & ~layers["paint_like"])
            self.glass_mask = rows[:, None] & band_body & glass_like
            self.roof_mask = roof_rows[:, None] & band_body & ~self.glass_mask
            self.cabin = {"y0": measured["roof"][0], "y1": measured["roof"][1], "x0": x0, "x1": x1,
                          "y_first": y0, "y_last": y1, "source": "measured",
                          "roof": measured["roof"], "windscreen": measured["windscreen"],
                          "rear_window": measured["rear_window"], "canopy": bool(measured.get("canopy")),
                          "windscreen_split": self._windscreen_split(measured["windscreen"], x0, x1),
                          # Which bands the art gave and which the table had to place (see _reconcile_cabin): a
                          # synthetic rear window is not evidence that the car has glass at the back.
                          "synthetic": list(measured.get("synthetic") or [])}
            return
        table_rows = self._table_cabin_rows()
        if table_rows is not None:
            cabin_y0, cabin_y1 = table_rows
            cabin_rows = np.zeros(self.mask.shape, bool)
            cabin_rows[cabin_y0:cabin_y1] = True
            self.glass_mask = cabin_rows & band_body & glass_like
            lum = luminance(self.rgb)
            row_lum = [float(np.median(lum[y][cabin_rows[y] & band_body[y]]))
                       if (cabin_rows[y] & band_body[y]).any() else 0.0
                       for y in range(self.height)]
            middle = np.median([v for v in row_lum[cabin_y0:cabin_y1] if v > 0.0] or [0.0])
            roof_rows = np.array([row_lum[y] >= middle for y in range(self.height)])[:, None]
            self.roof_mask = cabin_rows & band_body & roof_rows & ~self.glass_mask
            self.cabin = {"y0": int(cabin_y0), "y1": int(cabin_y1), "x0": x0, "x1": x1,
                          "y_first": y0, "y_last": y1, "source": "car_info",
                          "roof": None, "windscreen": None, "rear_window": None, "canopy": False,
                          "windscreen_split": False}
            return
        inside_dark = self.dark_mask & band_body
        share = inside_dark.sum(axis=1) / np.maximum(1, band_body.sum(axis=1))
        share = box_blur(share.astype(np.float32), 1)
        peak_share = float(share.max()) if share.size else 0.0
        if peak_share <= 0.0:
            return
        on = share >= max(0.10, peak_share * 0.45)
        groups = [g for g in row_runs(on, y0, y1) if g[1] - g[0] + 1 >= max(2, (y1 - y0) * 0.02)]
        length = max(1, y1 - y0 + 1)
        if len(groups) < 2:
            if not groups:
                return
            groups = groups + [(groups[0][1], min(y1, int(groups[0][1] + length * 0.30)))]
        windscreen, rear_window = groups[0], groups[-1]
        cabin_y0, cabin_y1 = windscreen[1], rear_window[0]
        if cabin_y1 - cabin_y0 < length * 0.05:
            cabin_y1 = min(y1, int(cabin_y0 + length * 0.10))
        window_rows = np.zeros(self.mask.shape, bool)
        window_rows[windscreen[0]:windscreen[1]] = True
        window_rows[rear_window[0]:rear_window[1]] = True
        self.glass_mask = window_rows & band_body & glass_like
        roof = np.zeros(self.mask.shape, bool)
        roof[cabin_y0:cabin_y1] = True
        self.roof_mask = roof & band_body & ~window_rows
        self.cabin = {"y0": int(cabin_y0), "y1": int(cabin_y1), "x0": x0, "x1": x1,
                      "y_first": y0, "y_last": y1, "source": "share",
                      "roof": None,
                      "windscreen": (int(windscreen[0]), int(windscreen[1])),
                      "rear_window": (int(rear_window[0]), int(rear_window[1])),
                      "windscreen_split": self._windscreen_split(windscreen, x0, x1)}

    def _find_lamps(self):
        """Bright blobs at the very front and the very rear: the lamps (head lights on top, tail lights below)."""
        ys, xs = np.nonzero(self.mask)
        y0, y1 = int(ys.min()), int(ys.max())
        length = max(1, y1 - y0 + 1)
        bright = self.bright_mask & self.mask & ~self.tyre_mask
        if self.scale > 1.0:
            # A lamp highlight that the upscaler smoothed is dimmer than a chrome strip, and its outline is no longer
            # a flat rectangle: the threshold comes down and the shape test is relaxed, or the lamps vanish.
            lum = luminance(self.rgb)
            bright = (lum > self.paint_lum * 1.20) & self.mask & ~self.tyre_mask
        labels, count = components(bright)
        minimum = max(4 * self.scale * self.scale, 0.0015 * self.mask.sum())
        front, rear = [], []
        for i in range(1, count + 1):
            ys_i, xs_i = np.nonzero(labels == i)
            if len(ys_i) < minimum:
                continue
            blob = {"label": i, "x": float(xs_i.mean()), "y": float(ys_i.mean()),
                    "w": float(xs_i.max() - xs_i.min() + 1), "h": float(ys_i.max() - ys_i.min() + 1),
                    "area": int(len(ys_i))}
            tall = 0.28 if self.scale > 1.0 else 0.20
            narrow = 0.35 if self.scale > 1.0 else 0.6
            if self.scale > 1.0 and blob["h"] > length * tall and len(ys_i) > 0:
                # A bright region that is too tall on the smoothed art is usually several things fused together (the
                # lamp, the chrome beside it, a highlight on the bonnet). Split it along its own row profile and take
                # the peaks: each band is then tested on its own, the way the small art test them directly.
                rows = np.zeros(self.mask.shape[0], np.float32)
                for yy in ys_i:
                    rows[yy] += 1.0
                lo, hi = int(ys_i.min()), int(ys_i.max())
                for yy in range(lo, hi + 1):
                    if rows[yy] > 0 and (yy == lo or rows[yy] >= rows[yy - 1]) and (yy == hi or rows[yy] >= rows[yy + 1]):
                        band_lo = max(lo, yy - max(1, int(0.02 * length)))
                        band_hi = min(hi, yy + max(1, int(0.02 * length)))
                        sel = (ys_i >= band_lo) & (ys_i <= band_hi)
                        if not sel.any():
                            continue
                        bw = float(xs_i[sel].max() - xs_i[sel].min() + 1)
                        bh = float(ys_i[sel].max() - ys_i[sel].min() + 1)
                        if bh > length * tall or bw < bh * narrow:
                            continue
                        y_mean = float(ys_i[sel].mean())
                        if y_mean <= y0 + length * 0.14:
                            front.append({"label": i, "x": float(xs_i[sel].mean()), "y": y_mean, "w": bw, "h": bh,
                                          "area": int(sel.sum())})
                        elif y_mean >= y1 - length * 0.14:
                            rear.append({"label": i, "x": float(xs_i[sel].mean()), "y": y_mean, "w": bw, "h": bh,
                                         "area": int(sel.sum())})
                continue
            if blob["h"] > length * tall or blob["w"] < blob["h"] * narrow:
                continue
            if blob["y"] <= y0 + length * 0.14:
                front.append(blob)
            elif blob["y"] >= y1 - length * 0.14:
                rear.append(blob)
        front.sort(key=lambda b: -b["area"])
        rear.sort(key=lambda b: -b["area"])
        self.lamp_front = front[:2]
        self.lamp_rear = rear[:2]
        lamp_mask = np.zeros(self.mask.shape, bool)
        for blob in self.lamp_front + self.lamp_rear:
            lamp_mask |= labels == blob["label"]
        self.lamp_mask = lamp_mask

    def _build_height(self):
        """The body's relief. A car seen from above is a rounded body: the height rises from the sill towards the
        middle (distance to the silhouette's edge), the sprite's own brightness adds the surface detail on top of it
        (a bonnet scoop, a turret, the ribs of a flat bed), and the glass sits a little lower, which is what reads as a
        window and not as a painted stripe.

        The dome alone is deliberately the base shape: the sprites are top-down only, so a guessed "cabin plateau" put
        the greenhouse in the wrong place on half the cars (a flat bed, a van, a limousine). The dome plus the art's
        own shading is the honest reading of one view."""
        dist = distance_inside(self.mask)
        peak = dist.max()
        crown = 0.55 + 0.45 * (dist / peak) ** 0.5 if peak > 0 else np.zeros_like(dist)
        lum = luminance(self.rgb)
        paint_pixels = lum[self.paint_mask]
        if len(paint_pixels):
            median = float(np.median(paint_pixels))
            high = float(np.percentile(paint_pixels, 92))
            span = max(0.06, high - median)
            detail = np.clip((lum - median) / span, -1.0, 1.0) * 0.12
        else:
            detail = np.zeros_like(crown)
        # The detail fades out towards the silhouette's edge: the flank has to stay even, or every boundary cell turns
        # into a differently tall fin.
        detail = detail * np.clip(dist / 4.0, 0.0, 1.0)
        height = np.clip(crown + detail, 0.42, 1.15)
        height[self.glass_mask] = np.maximum(0.42, height[self.glass_mask] - 0.06)
        # The art is dithered, and a per-pixel relief turns every dither dot into a spike: smooth it before it becomes
        # geometry. Two passes keep a scoop or a turret and lose the noise.
        height = box_blur(np.where(self.mask, height, 0.0).astype(np.float32), 2)
        self.height_field = np.nan_to_num(np.maximum(height, 0.42), nan=0.42)
        self.peak_height = float(self.height_field.max())

    def debug_image(self, scale=4):
        """The sprite next to its parts: paint, dark, bright, glass, roof, tyres and lamps, each in its own colour."""
        height, width = self.mask.shape
        panels = []
        sprite = Image.fromarray((np.clip(self.rgb, 0, 1) * 255).astype(np.uint8))
        sprite.putalpha(Image.fromarray((self.mask * 255).astype(np.uint8)))
        panels.append(("sprite", sprite))
        roles = np.zeros((height, width, 3), np.float32)
        for role, colour in enumerate(ROLE_COLOURS):
            roles[self.role == role] = colour
        panels.append(("roles", Image.fromarray((roles * 255).astype(np.uint8))))
        parts = np.zeros((height, width, 3), np.float32) + 0.08
        parts[self.mask] = (0.25, 0.25, 0.28)
        parts[self.paint_mask & self.mask] = (0.75, 0.20, 0.16)
        parts[self.glass_mask] = (0.15, 0.35, 0.85)
        parts[self.roof_mask] = (0.95, 0.85, 0.30)
        parts[self.tyre_mask] = (0.02, 0.02, 0.02)
        parts[self.lamp_mask] = (1.0, 1.0, 0.95)
        panels.append(("parts", Image.fromarray((parts * 255).astype(np.uint8))))
        relief = np.zeros((height, width, 3), np.float32)
        relief[...] = (self.height_field[..., None] * np.array([0.9, 0.9, 0.95]))
        relief[~self.mask] = 0.05
        panels.append(("relief", Image.fromarray((np.clip(relief, 0, 1) * 255).astype(np.uint8))))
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

    def roof_beacon(self):
        """Where along the roof the sprite paints an emergency light bar: the middle row of the saturated red/blue
        band inside the roof's own rows, as a share of the roof's length from its front (0 = at the windscreen,
        1 = at the rear window). None when the roof carries no such colour — a taxi's lit sign, the hot-dog bun and
        a plain roof all read None.

        The art is read in the orientation SpriteParts works in (row 0 the front of the car), so a rising share
        moves towards the tail. The builder puts the model's light bar at this share instead of a fixed fifth of
        the roof: the Cop Car's sprite paints its bar well behind the middle of the roof, so the modelled bar used
        to stand at the windscreen while the sprite's own paint sat at the back."""
        if not self.cabin or not self.cabin.get("roof"):
            return None
        r0, r1 = self.cabin["roof"]
        r1 = min(int(r1), self.height - 1)
        if r1 - r0 < 4:
            return None
        band = self.rgb[r0:r1 + 1]
        mask = self.mask[r0:r1 + 1]
        r, g, b = band[..., 0], band[..., 1], band[..., 2]
        hi = np.maximum(np.maximum(r, g), b)
        lo = np.minimum(np.minimum(r, g), b)
        sat = (hi - lo) / np.maximum(hi, 1e-4)
        red = mask & (sat > 0.55) & (r > 0.45) & (r > g * 1.5) & (r > b * 1.5)
        blue = mask & (sat > 0.55) & (b > 0.40) & (b > r * 1.4) & (b > g * 1.05)
        lit = red | blue
        need = max(4, int(round(8 * self.scale)))
        rows_lit = lit.any(axis=1)
        runs = [(a, b2) for a, b2 in row_runs(rows_lit, 0, len(rows_lit) - 1)
                if int(lit[a:b2 + 1].sum()) >= need]
        if not runs:
            return None
        best = max(runs, key=lambda run: int(lit[run[0]:run[1] + 1].sum()))
        centre = (best[0] + best[1]) * 0.5
        return {"row": round(float(r0 + centre), 2), "share": round(centre / max(1.0, float(r1 - r0)), 3),
                "area": int(lit[best[0]:best[1] + 1].sum())}

    def windscreen_bow(self):
        """How far the windscreen's front edge sits back at its outer columns than at the centre, in the sprite's own
        pixels, with the half width it was measured at (same pixels). A top-down sprite is a picture of the car from
        above, so a screen that curves round into the pillars draws its front edge as a bow: the middle of the glass
        starts further towards the bonnet than the corners do. A flat, straight screen measures 0."""
        if not self.cabin or not self.cabin.get("windscreen"):
            return None
        rows = self.cabin["windscreen"]
        band = self.glass_mask[rows[0]:rows[1] + 1]
        # Columns with a single glass pixel are the dither at the screen's corners, not the screen: they would put
        # the outer edge wherever the noise happens to be.
        cols = [int(c) for c in np.nonzero(band.any(axis=0))[0] if band[:, c].sum() >= 2]
        if len(cols) < 5:
            return None
        front = {}
        for col in cols:
            hits = np.nonzero(band[:, col])[0]
            front[col] = int(hits.min())
        centre = front[min(cols, key=lambda col: abs(col - (cols[0] + cols[-1]) * 0.5))]
        outer = [front[c] for c in cols[:2] + cols[-2:]]
        scale = float(self.info["w"]) / float(self.width) if self.info and self.width else 1.0
        return {"px": round((sum(outer) / len(outer) - centre) * scale, 2),
                "half_px": round((cols[-1] - cols[0]) * 0.5 * scale, 2)}

    def measurements(self):
        return {
            "size_px": [int(self.width), int(self.height)],
            "cabin": self.cabin,
            "wheels": [{k: round(v, 2) for k, v in w.items()} for w in self.wheels],
            "lamp_front": [{k: round(v, 2) for k, v in b.items()} for b in self.lamp_front],
            "lamp_rear": [{k: round(v, 2) for k, v in b.items()} for b in self.lamp_rear],
            "windscreen_bow": self.windscreen_bow(),
            "roof_beacon": self.roof_beacon(),
            "glass_pixels": int(self.glass_mask.sum()),
            "roof_pixels": int(self.roof_mask.sum()),
            "tyre_pixels": int(self.tyre_mask.sum()),
            "peak_height": round(self.peak_height, 3),
        }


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
            print("%d: no sprite %d" % (number, info["sprite"]))
            continue
        art, _w, _h = atlas.art_box(sprite)
        try:
            parts = SpriteParts(art, info)
        except Exception as error:
            print("%d: %s" % (number, error))
            continue
        parts.debug_image(args.scale).save(os.path.join(args.out, "parts_%03d.png" % number))
        report[number] = parts.measurements()
        print("%3d sprite %2d  %dx%d  cabin %s  wheels %d  glass %5d  roof %5d  lamps %d/%d" % (
            number, info["sprite"], info["w"], info["h"],
            ("%d..%d" % (parts.cabin["y0"], parts.cabin["y1"])) if parts.cabin else "none",
            len(parts.wheels), int(parts.glass_mask.sum()), int(parts.roof_mask.sum()),
            len(parts.lamp_front), len(parts.lamp_rear)))
    with open(os.path.join(args.out, "parts.json"), "w", encoding="utf-8") as handle:
        json.dump(report, handle, indent=1)
    print("%d sprites analysed" % len(report))


if __name__ == "__main__":
    main()
