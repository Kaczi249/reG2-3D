"""Splits a top-down car sprite into its parts: paint, glass, roof, tyres, lamps, chrome — and measures the sections,
the rim band and the door spans of the same sprite.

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
be looked at instead of trusted.

`SpriteParts` is the coarse measurement; built on it, in this same module, are:

* **sections** (`sections(parts)`) — the sprite as an ordered stack of sections along its length: the bonnet, the
  windscreen, the roof, the rear window and the boot (a van has a nose, a roof and a tail, a bus is one long box), each
  with its own extent and width profile — how wide it is at its ends and in the middle, how much it tapers, how round
  the section's ends are — instead of one station per row of art (which copies the dither into the silhouette).
* **rim** (`rim(parts)`, `side_strip`, `strip_image`) — the band of pixels just inside the silhouette, the visible
  *side* of the car: shoulder shading, the door cut, the bumpers at the ends. The depth is measured per row from the
  left and right edge (walking inwards to where the row reaches 8/10 of its bright level), clamped against its
  neighbours and smoothed, then unwrapped into a strip the renderer puts on the model's flanks (`models3d_draw.cpp`,
  `RimTexture`).
* **doors** (`doors` command, `measure_door`, `door_side_from_table`) — where a car's doors are and what they hang on,
  measured from the game's own door-opening frames. The game opens a door as a delta patch over the body sprite
  (`Car_Door::AnimateOpening`, `atlas_car_open.*` written by `REG2_3D_DUMPATLAS`): pixels changed inside the silhouette
  are the doorway (its row range gives `z0`/`z1`), pixels changed outside are the leaf, so the end of the opening
  nearest the leaf is the **hinge** (`hinge_z`); a panel lying flat out from the flank is a lift door (`lift`). The
  game's table (`car_info.num_doors`, `door_info {rx, ry}`) says how many doors a model has and where a pedestrian
  enters; `rx` wraps by one cell, so `rx` = 64 is a door in the rear face and `rx` = 84 the side of a 40-pixel bus.

Commands:

    python3 tools/cars/spritescan.py --atlases ... --cars tools/specs/cars/cars.json --out dumped/parts
    python3 tools/cars/spritescan.py sections --atlases ... --cars ... --only 50 [--json sections.json]
    python3 tools/cars/spritescan.py rim --atlases ... --cars ... --out dumped/rim [--only 50]
    python3 tools/cars/spritescan.py doors --dump /tmp/atlas --out tools/specs/cars/doors.json
    python3 tools/cars/spritescan.py doors --spec tools/specs/cars          # print the table only

The study that runs `sections` and `rim` over the whole roster is `tools/cars/sprite_study.py`.

Turn 377: the pixel roles and the part recognisers were rebuilt in `spriteanalysis.py` (the paint-model `Palette` and
the component lamp recogniser `find_lamps`); `SpriteParts.palette` is built beside the coarse k-means roles (still used
by the wheel finder), and `SpriteParts.lamp_front`/`lamp_rear`/`lamp_mask` come from `find_lamps`. This module
re-exports the shared helpers (`paint_base`, `paint_layers`, `components`, `luminance`, ...) from there.
"""


import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import argparse
import json
import math
import os
import struct
import sys
from collections import deque

import numpy as np
from PIL import Image, ImageDraw

import atlas
import spriteanalysis
import vehicle_types
# The pixel-level analysis lives in spriteanalysis.py (rebuilt): the paint model, the per-pixel roles and the
# component-based part recognisers (lamps). Re-exported here because this module is the sprite tool's entry point
# and the older callers read them off `spritescan`.
from spriteanalysis import (Palette, box_blur, components, find_lamps, luminance, paint_base, paint_layers,
                            row_runs, saturation)


# ---- SpriteParts: the coarse masks and measurements of one sprite ----
PAINT, DARK, BRIGHT, OTHER = 0, 1, 2, 3
ROLE_COLOURS = [(0.80, 0.25, 0.20), (0.10, 0.10, 0.12), (0.95, 0.90, 0.45), (0.35, 0.45, 0.75)]


def rgb_of(art):
    rgba = np.asarray(art.convert("RGBA"), dtype=np.float32) / 255.0
    return rgba[..., :3], rgba[..., 3] >= 0.5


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

    def __init__(self, art, info=None, scale=1.0, trust_art=False, kind="", shape="", style="", door_rows=None,
                 cabin_rows=None):
        # How much bigger the art is than the 64-pixel sprite: the constants that count pixels (how close to the
        # edge a tyre has to be, how big an enclosed hole is) grow with it. The upscaled art is 4x.
        self.scale = float(scale)
        # The vehicle kind and named body shape (tools/cars/vehicle_types.py): only the passenger bodies read their
        # rear window off the glass classifier when the centre line missed it (a van's dark tail rows are its rear
        # doors, not glass; a teardrop canopy's are the boot of the dome). See `_rear_band_from_glass`.
        self.kind = kind or ""
        self.shape = shape or ""
        self.style = style or ""
        """`info` is the car's own table entry (car_info). Its window offsets are what says where the cabin is: a
        top-down sprite shades a windscreen and a bonnet the same way, so the pixels alone put the cabin in the wrong
        place on half the cars. The sprite still decides the outline, the wheels, the lamps and the relief."""
        rgb, mask = rgb_of(art)
        if not mask.any():
            raise ValueError("empty sprite")
        # The sprite's own antialiased coverage (turn 860, R4): the silhouette's half width read off the edge ramp
        # instead of the binary mask, which can only step a whole art pixel (4 mm of the half width) at a time.
        alpha = np.asarray(art.convert("RGBA"), dtype=np.float32)[..., 3] / 255.0
        if mask.shape[1] > mask.shape[0]:
            # Portrait on purpose: row 0 is the front of the car, so the rest of the code has one orientation. (No
            # car sprite is landscape — all 83 are drawn upright — this is only a guard for an odd sheet.)
            rgb = np.rot90(rgb, 3)
            mask = np.rot90(mask, 3)
            alpha = np.rot90(alpha, 3)
        # The game draws a sprite quad with uv (0, 0) at the car's left-rear corner (Draw::DrawFigure: vertex 0 is
        # (-half_w, -half_h) with u = v = 0), so the art's first row is the *rear* of the car and its last row the
        # front — the front lamps' pixels sit in the lower rows, the tail lights in the upper ones. The art is turned
        # over once here, so that row 0 is the front everywhere below and in the spec the model is built from.
        rgb = rgb[::-1]
        mask = mask[::-1]
        alpha = alpha[::-1]
        self.rgb = np.ascontiguousarray(rgb)
        self.mask = np.ascontiguousarray(mask)
        self.alpha = np.ascontiguousarray(alpha)
        self.height, self.width = self.mask.shape
        self.info = info
        # For a car whose body shape is declared (tools/cars/vehicle_types.py: BODY_SHAPES): the art is the shape, and the
        # table's window offsets only fill in what the sprite does not show (see _reconcile_cabin).
        self.trust_art = bool(trust_art)
        # The side doorways as the opening art measures them (`spritescan.py doors`, doors.json): the front-most and
        # rear-most doorway edge in art rows. A doorway is physical — the sprite's own open-door frames — so where
        # the game's car table puts the cabin band off the doorways the band is re-read off the art's own profile
        # (see `_band_from_profile`).
        self.door_rows = door_rows
        # The cabin band rows of this sprite as another car on the same sprite read them (cars.py): a sprite is one
        # drawing, so the rows of the windscreen, the roof and the rear window cannot differ between the cars that
        # draw it — only the table's window offsets do, and on a car drawn at another scale (the hot dog dummies) they
        # land the band on the middle of the picture instead of the cab.
        self.cabin_rows = cabin_rows
        self._segment()

    def _segment(self):
        lum = luminance(self.rgb)
        sat = saturation(self.rgb)
        # The coarse roles (wheels, relief): the seeded k-means split against the sprite's own median brightness —
        # much darker than the body is the dark parts (tyres, glass, shut lines), much brighter is chrome and lamps,
        # the rest is paint. `kmeans` seeds k-means++ with a fixed seed (7), so the split is deterministic; the
        # palette's own quantile-seeded clustering gives the same kinds of centres but merges the tyres into the
        # flank shadow on about 23 of the 83 sprites (the Taxi, Jefferson, Fire Truck lose their wheel blobs), so
        # the coarser split stays on this clustering.
        centres, labels = kmeans(self.rgb[self.mask], 5)
        self.cluster = np.full(self.mask.shape, -1, np.int32)
        self.cluster[self.mask] = labels
        counts = np.bincount(labels, minlength=len(centres)).astype(np.float32)
        share = counts / max(1.0, counts.sum())
        centre_lum = np.array([float(luminance(c[None, None, :])[0, 0]) for c in centres], np.float32)
        median_lum = float(np.median(lum[self.mask]))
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
            # On a smoothed upscaled sprite the clusters split the gradients rather than the parts: the tyre fades
            # into the shadow under the car and the lamp highlight stops being a cluster of its own, so the wheels
            # and the lamps go missing. The roles go straight off the luminance against the paint's own, which does
            # not care how smooth the edges are.
            self.dark_mask = (lum < self.paint_lum * 0.72) & self.mask
            self.bright_mask = (lum > self.paint_lum * 1.35) & self.mask & ~self.dark_mask
        self.role = np.full(self.mask.shape, OTHER, np.int32)
        self.role[self.paint_mask] = PAINT
        self.role[self.dark_mask] = DARK
        self.role[self.bright_mask] = BRIGHT

        # The rebuilt palette model, on the sprite's own edge ring: what the paint is and which pixels are paint,
        # glass, chrome, warm lamp colour, dark or neutral trim, plus the local-contrast map the parts use.
        outline = distance_inside(self.mask) <= 1.01
        self.palette = Palette(self.rgb, self.mask, outline)

        # The art's edge is dithered: a majority filter over the silhouette removes the speckle that would otherwise
        # become spikes on the model, and small enclosed holes (a highlight the palette dropped) are filled in.
        # Only holes enclosed by the silhouette are filled: the filter's own outer edge must never widen the body
        # beyond the alpha mask (the old body_mask = smooth spilled the body over transparent corner pixels).
        smooth = box_blur(self.mask.astype(np.float32), 1) >= 0.5
        holes = ~smooth
        labels, count = components(holes)
        enclosed = np.zeros(self.mask.shape, bool)
        for i in range(1, count + 1):
            ys_i, xs_i = np.nonzero(labels == i)
            if (0 < len(ys_i) <= 24 * self.scale * self.scale and ys_i.min() > 0 and xs_i.min() > 0
                    and ys_i.max() < self.height - 1 and xs_i.max() < self.width - 1):
                smooth[ys_i, xs_i] = True
                enclosed[ys_i, xs_i] = True
        self.body_mask = self.mask | (smooth & enclosed)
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
        # The art also draws the pillar as a narrow bright strip down the middle of the band (the B-Type's pale
        # post, the Dementia's, the Jagular's). A windscreen's own highlight is a broad hill — the reflection fades
        # over the whole pane — so the strip is read as a *sharp narrow* peak: the brightest column of the middle
        # quarter, near the centre line, standing at least SPLIT_POST_CONTRAST over the columns three to five pixels
        # either side, with a half-contrast width of at most SPLIT_POST_MAX_PX. The old reading (the centre column a
        # tenth of the range brighter than the flanks) fired on the highlight of half the fleet and split screens the
        # art never divided (turn 544: 36 split screens, 7 of them in the art).
        lum = luminance(self.rgb[r0:r1 + 1])
        profile = {}
        lo = int(round(centre - half * 0.25))
        hi = int(round(centre + half * 0.25))
        for col in range(max(0, lo), min(self.width - 1, hi) + 1):
            rows_with_body = body[:, col]
            if rows_with_body.sum() < 2:
                continue
            profile[col] = float(lum[:, col][rows_with_body].mean())
        if len(profile) < 7:
            return out
        peak_col = max(profile, key=lambda c: profile[c])
        if abs(peak_col - centre) > max(1.5, half * 0.12):
            return out
        sides = [v for c, v in profile.items() if 3 <= abs(c - peak_col) <= 5]
        if not sides:
            return out
        shoulder = float(np.mean(sides))
        peak = profile[peak_col]
        # The contrast and the width of the strip (turn 762): 0.25 / 7.5 % of the body rejected the classic saloons
        # whose post is a wider, paler strip than a chrome bar — the Wellard 0.20, the Aniston BD4 0.18, the Sports
        # Limousine 0.17, all a symmetric hump centred on the screen over a flat glass either side (0.26 vs 0.54,
        # 0.27 vs 0.54, 0.40 vs 0.66), while no single-pane screen in the fleet reads above 0.11 (the Stinger's
        # 0.11 is its bonnet reflection, off centre at -1.5 px). 0.16 and a 9 % strip sit in that gap.
        if not (shoulder > 0.02 and peak - shoulder >= 0.16):
            return out
        level = shoulder + 0.5 * (peak - shoulder)
        run = [c for c, v in profile.items() if v >= level and abs(c - peak_col) <= 6]
        if not run or (max(run) - min(run) + 1) > max(6, int(round(span * 0.09))):
            return out
        return {"present": True, "x": round((peak_col - centre) / half, 3),
                "w": round(float(len(run)) / span, 3)}

    def _split_post_curve(self, rows, x0, x1):
        """The pillar of a split windscreen read row by row along the glass band itself.

        Long-bodied classic cars draw the windscreen as two panes around a narrow centre post (the Dementia
        Limousine, Pickup, Truck Cab SX, Karma Bus). Their glass is too dark for the classifier to measure the band,
        so the rows come from the game's car table (`synthetic`) and `_split_post`'s band average cannot be trusted
        there. This reading walks the band's rows instead: in each row it finds the glass on both sides of the centre
        line and measures the gap between them. A post is a narrow gap (at most 14 % of the body's width) that keeps
        its columns from row to row over at least three fifths of the rows with glass on both sides, and is either
        free of glass (a body/chrome pillar) or at least 0.07 brighter than the glass beside it. The glass has to
        cover the flanks (18 % of the flank's body pixels) so a chrome bonnet strip with paint either side is not
        read as a screen, and the gap may not run on into the bonnet and roof as the same painted stripe (see
        `_stripe_runs_on`)."""
        out = {"present": False, "x": 0.0, "w": 0.0}
        if not rows or self.glass_mask is None or self.glass_mask.size == 0:
            return out
        r0, r1 = int(rows[0]), int(rows[1])
        if r1 < r0 or r1 >= self.height:
            return out
        body = self.mask & ~self.tyre_mask
        glass = self.glass_mask
        lum = luminance(self.rgb)
        centre = (x0 + x1) * 0.5
        half = max(1.0, (x1 - x0) * 0.5)
        span = max(1.0, float(x1 - x0))
        cmid = int(round(centre))
        cols = np.arange(self.width)[None, :]
        flank = (np.abs(cols - centre) > half * 0.15) & (np.abs(cols - centre) <= half * 0.50)
        flank_body = body[r0:r1 + 1] & flank
        if float((glass[r0:r1 + 1] & flank_body).sum()) / max(1.0, float(flank_body.sum())) < 0.18:
            return out
        max_gap = max(4, int(round(span * 0.14)))
        xa, xb = max(0, int(centre - half * 0.62)), min(self.width - 1, int(centre + half * 0.62))
        rows_found = []
        for y in range(r0, r1 + 1):
            if not body[y, cmid]:
                continue
            left = [c for c in range(cmid - 1, xa - 1, -1) if body[y, c] and glass[y, c]]
            right = [c for c in range(cmid + 1, xb + 1) if body[y, c] and glass[y, c]]
            if not left or not right:
                continue
            gl, gr = left[0], right[0]
            gapw = gr - gl - 1
            if gapw < 1 or gapw > max_gap or gl - 1 < xa or gr + 1 > xb:
                continue
            seg = [c for c in range(gl + 1, gr) if body[y, c]]
            if not seg:
                continue
            hole = sum(1 for c in seg if not glass[y, c]) / float(len(seg))
            sides = [lum[y, c] for c in range(max(xa, gl - 3), gl + 1) if body[y, c]]
            sides += [lum[y, c] for c in range(gr, min(xb, gr + 3) + 1) if body[y, c]]
            ridge = float(max(lum[y, c] for c in seg) - np.mean(sides)) if sides else -1.0
            rows_found.append((y, hole >= 0.5 or ridge >= 0.07, gapw, gl, gr))
        if len(rows_found) < 2:
            return out
        runs, cur = [], []
        for row in rows_found:
            if row[1]:
                cur.append(row)
            else:
                if cur:
                    runs.append(cur)
                cur = []
        if cur:
            runs.append(cur)
        best = None
        for run in runs:
            if len(run) < 2:
                continue
            widths = [row[2] for row in run]
            if max(widths) - min(widths) > max(2, int(round(0.35 * max(widths)))):
                continue
            centres = [0.5 * (row[3] + row[4]) for row in run]
            if max(centres) - min(centres) > 2.0:
                continue
            if best is None or len(run) > len(best):
                best = run
        if best is None or len(best) < max(2, int(np.ceil(0.6 * len(rows_found)))):
            return out
        if self._stripe_runs_on(best, r0, r1, body):
            return out
        gap_centre = float(np.mean([0.5 * (row[3] + row[4]) for row in best]))
        width = float(np.mean([row[2] for row in best])) / span
        return {"present": True, "x": round((gap_centre - centre) / half, 3), "w": round(width, 3)}

    def _stripe_runs_on(self, run, r0, r1, body):
        """True when the centre gap is a painted stripe that runs on past the windscreen into bonnet and roof: the
        same colour as the gap fills the gap's columns in rows above the band and in rows below it, and stands out
        from the body either side there (the Rumbler's white stripes, the Cop Car's livery)."""
        sig = [self.rgb[row[0], c] for row in run for c in range(row[3] + 1, row[4]) if body[row[0], c]]
        if not sig:
            return False
        sig = np.mean(sig, axis=0)
        c0 = int(np.floor(min(row[3] for row in run))) + 1
        c1 = int(np.ceil(max(row[4] for row in run)))
        signs = []
        for direction in (-1, 1):
            hit = total = 0
            for step in range(2, 9):
                y = (r0 - step) if direction < 0 else (r1 + step)
                if not 0 <= y < self.height:
                    continue
                total += 1
                for c in range(c0, c1):
                    if not (0 <= c < self.width and body[y, c]):
                        continue
                    sides = [self.rgb[y, cc] for cc in (c - 3, c + 3)
                             if 0 <= cc < self.width and body[y, cc]]
                    if not sides:
                        continue
                    diff = float(np.linalg.norm(self.rgb[y, c] - sig))
                    against = float(np.mean([np.linalg.norm(self.rgb[y, c] - side) for side in sides]))
                    if diff < 0.30 and against > 0.08:
                        hit += 1
                        break
            signs.append(hit / max(1, total))
        return signs[0] >= 0.6 and signs[1] >= 0.6

    def _windscreen_split(self, rows, x0, x1):
        """Two panes with a pillar between them (see _split_post)."""
        return bool(self._split_post(rows, x0, x1).get("present"))

    def _band_glass_share(self, rows, x0, x1):
        """The share of a band's body pixels the classifier calls glass: 0 on a band placed over paint (a bonnet
        the game table called a windscreen), a third or more on a real screen whose rows happened to come from the
        table (see `_find_glass`)."""
        if not rows or self.glass_mask is None or self.glass_mask.size == 0:
            return 0.0
        r0, r1 = max(0, int(rows[0])), min(self.height - 1, int(rows[1]))
        if r1 < r0:
            return 0.0
        body = self.mask[r0:r1 + 1] & ~self.tyre_mask[r0:r1 + 1]
        total = float(body.sum())
        if total <= 0.0:
            return 0.0
        return float((self.glass_mask[r0:r1 + 1] & body).sum()) / total

    def _rear_split(self, rows, x0, x1):
        """The pillar between the two panes of a split rear window (the Romero's V, the Benson's, the A-Type's, the
        Trance-Am's): a run of columns in the middle half of the band where the glass mask is empty in (nearly) every
        row, with glass on the columns either side of it.

        The windscreen's `_split_post` reads the flanks against the centre line and falls back on a brighter centre
        column — a highlight. On a rear window that fallback fired on uniform glass (the Aniston's plain brown pane
        measured a post 13 % of the body wide) and a rear window's real post narrows the art's panes into a V whose
        width is not the windscreen's case: the pillar is a hole in the mask, so it is measured as one."""
        out = {"present": False, "x": 0.0, "w": 0.0}
        if not rows or self.glass_mask is None or self.glass_mask.size == 0:
            return out
        r0, r1 = int(rows[0]), int(rows[1])
        if r1 < r0 or r1 >= self.height:
            return out
        nrows = r1 - r0 + 1
        body = self.mask[r0:r1 + 1] & ~self.tyre_mask[r0:r1 + 1]
        glass = self.glass_mask[r0:r1 + 1]
        if body.sum() < 4 or nrows < 3:
            return out
        centre = (x0 + x1) * 0.5
        half = max(1.0, (x1 - x0) * 0.5)
        span = max(1.0, float(x1 - x0))
        lo = int(round(centre - half * 0.5))
        hi = int(round(centre + half * 0.5))
        cols = []
        for col in range(max(0, lo), min(self.width, hi + 1)):
            rows_with_body = body[:, col]
            if int(rows_with_body.sum()) < max(2, int(round(0.5 * nrows))):
                continue
            empty = float((~glass[:, col] & rows_with_body).sum()) / float(rows_with_body.sum())
            cols.append((col, empty))
        groups = []
        for col, empty in cols:
            if empty >= 0.6:
                if groups and col - groups[-1][-1][0] <= 2:
                    groups[-1].append((col, empty))
                else:
                    groups.append([(col, empty)])
        for group in groups:
            c0, c1 = group[0][0], group[-1][0]
            width = c1 - c0 + 1
            if width > 0.45 * span:
                continue
            left = [e for c, e in cols if c == c0 - 1]
            right = [e for c, e in cols if c == c1 + 1]
            if not left or not right or left[0] > 0.4 or right[0] > 0.4:
                continue
            return {"present": True, "x": round(((c0 + c1) * 0.5 - centre) / half, 3),
                    "w": round(float(width) / span, 3)}
        return out

    def _glass_band(self, rows, x0, x1, rear=False):
        """How wide a screen band is, how it tapers along its own length and how round its corners are, read off
        the glass mask itself.

        `half` is the widest the glass gets in the band, as a fraction of the body's own half width on that row (a
        wide screen measures 0.8, a screen framed by thick pillars 0.55). `half_front` / `half_rear` are the widths
        the band starts and ends at: the straight taper of the pane in plan — a split rear window's V narrows to the
        tail, a windscreen widens to the roof — fitted (Theil-Sen) through the rows that carry glass, so a row whose
        glass ran into a highlight cannot tilt it. `corner_front` / `corner_rear` are the share of the band's length
        over which the glass still narrows away from that taper at each end (the rounded corners the sprite draws):
        measured against the taper, so a pane that tapers its whole length is not rounded twice. `apex` is the row
        where that narrowing reaches zero past the band (a V-shaped rear window closing on the tail), 0 when the
        screen does not close inside the sprite."""
        out = {"half": 0.0, "corner_front": 0.0, "corner_rear": 0.0, "half_front": 0.0, "half_rear": 0.0,
               "apex": 0.0, "glass_rows": [0, 0], "arc": [], "coherent": False}
        if not rows or self.glass_mask is None or self.glass_mask.size == 0:
            return out
        r0, r1 = int(rows[0]), int(rows[1])
        r0, r1 = max(0, r0), min(self.height - 1, r1)
        if r1 < r0:
            return out
        # The sprite's own outline is the plan the stations are measured from: a row where the tyre covers the flank
        # is still that wide, so the glass is read against the silhouette and not the tyre-less body (the tyre made
        # the body look 18 % narrower over the wheels and the pane 18 % wider than the art draws it).
        body = self.body_mask
        centre = (x0 + x1) * 0.5
        n = r1 - r0 + 1
        # The pane is the big blob of glass in the band: the chrome streak down a C pillar, a glint on the
        # windscreen and the stray dark pixel are small blobs of their own, and they are what made the old
        # outermost-glass-pixel reading measure a 0.86 wide screen on a car whose sprite draws 0.45.
        band = self.glass_mask[r0:r1 + 1]
        labels, count = components(band)
        keep = np.zeros_like(band)
        if count:
            areas = np.bincount(labels.ravel(), minlength=count + 1)
            biggest = int(areas[1:].max())
            for index in range(1, count + 1):
                if int(areas[index]) >= max(4, 0.10 * biggest):
                    keep |= labels == index
        widths = []
        for y in range(r0, r1 + 1):
            bx = np.nonzero(body[y])[0]
            runs = [run for run in _glass_runs(keep[y - r0]) if run[1] - run[0] + 1 >= 2]
            if not runs or not len(bx):
                widths.append(None)
                continue
            lo, hi = min(run[0] for run in runs), max(run[1] for run in runs)
            body_half = max(1.0, (bx.max() - bx.min() + 1) * 0.5)
            glass_half = float(max(hi - centre, centre - lo) + 0.5)
            widths.append(min(1.05, glass_half / body_half))
        valid = [(i, w) for i, w in enumerate(widths) if w is not None]
        if not valid:
            return out
        wide = max(w for _i, w in valid)
        # Nearly no glass in the band means the band is not the art's (a band placed from the game's table for a
        # vehicle whose sprite shows no screen): reporting 0.1 of the body's width as the pane made the model build a
        # windscreen a hand's width wide instead of falling back on the generic rule.
        if wide < 0.30:
            return out
        out = {"half": round(wide, 3), "corner_front": 0.0, "corner_rear": 0.0, "half_front": round(wide, 3),
               "half_rear": round(wide, 3), "apex": 0.0,
               # The rows the glass itself covers in the band: the band can start rows before the pane (a truck cab's
               # band opens on the cowl and the glass is only its rear half), so the builder places the rake on the
               # pane's own rows.
               "glass_rows": [int(r0 + valid[0][0]), int(r0 + valid[-1][0])],
               # Is the band a pane at all: one row's width cannot jump by half the pane's own width to the next
               # (the Bank Van's screen is painted as a white reflection, so the mask caught only scattered dither
               # and reported a 0.5 half width against the art's ~0.7 — turn 898).
               "coherent": bool(len(valid) < 2 or max(abs(b - a) for (_i, a), (_j, b) in zip(valid, valid[1:]))
                                <= 0.45 * wide),
               # The pane's plan as the sprite draws it (turn 898): the widths along the band as shares of the pane's
               # own last row, six samples from the cowl to the roof. The builder's windscreen arc reads this
               # instead of a straight taper — most screens are a dome, wide at the roof and narrowing fast at the
               # cowl, and a line through the rows cannot tell that from a trapezoid (the T-Rex read 0.98 flat
               # where the sprite draws 0.47 -> 0.69).
               "arc": []}
        if n >= 4 and len(valid) >= max(3, 0.7 * n):
            prof = np.interp(np.arange(n), [i for i, _ in valid], [min(wide, w) for _i, w in valid])
            if n >= 5:
                padded = np.concatenate(([prof[0]], prof, [prof[-1]]))
                prof = (padded[:-2] + padded[1:-1] + padded[2:]) / 3.0
            # A screen only widens towards the roof: the mask's own dips inside the band (a glint, the wiper line)
            # are dither, and a ring that narrowed again halfway up read as a notch in the pillars (the T-Rex's
            # arc 1.0 -> 0.87 -> 1.0 cut the door glass, turn 898).
            # The roof end of a band is its widest end: the windscreen's is its last row (rows run from the nose
            # back), the rear screen's its first. The rear band is read from its tail end towards the roof, so it
            # gets the same domed plan the windscreen has — the arc used to be measured for windscreens only (it
            # required the last row to be the wide one), which is why `rear_band` carried no profile at all and the
            # builder laid the rear pane as a straight trapezoid (turn 944).
            if rear and prof[0] > prof[-1] * 1.08:
                prof = prof[::-1]
            prof = np.maximum.accumulate(prof)
            if (prof[-1] > 0.05 and prof[0] <= 0.92 * prof[-1]
                    and float(np.abs(np.diff(prof)).max()) <= 0.30 * wide):
                arc = np.interp(np.linspace(0.0, n - 1.0, 6), np.arange(n), prof) / float(prof[-1])
                out["arc"] = [round(float(min(1.0, max(0.05, v))), 3) for v in arc]
        # The taper is fitted only where the band is mostly glass: a band whose glass covers half its rows is a
        # mis-detected band (a train coach's speckled screen), and a line through it is a triangle out of nothing.
        if n >= 5 and len(valid) >= 4 and len(valid) >= 0.6 * n:
            slope, intercept = _theil_sen(valid)
            out["half_front"] = round(max(0.30 * wide, min(wide, intercept)), 3)
            out["half_rear"] = round(max(0.30 * wide, min(wide, intercept + slope * (n - 1))), 3)
            # A screen drawn as a V does not stop where the band's rows do: the classifier still finds the thin tips
            # of the panes a few rows further down (the Romero's run on to row 114 from a band that ends at 108),
            # and the tail behind the tip is only the boot. Walk the classifier's own glass mask down from the band
            # — the last row that still carries glass on both sides of the centre is the apex the sprite's rear
            # narrows to, which is what the builder needs to taper the cabin into a cone instead of cutting it off
            # flat at the last glass row.
            if out["half_rear"] < 0.85 * out["half_front"] and getattr(self, "glass_like", None) is not None:
                tip = 0.0
                for y in range(r1 + 1, self.height - 1):
                    row = self.glass_like[y]
                    if row[:int(centre)].any() and row[int(centre) + 1:].any():
                        tip = float(y)
                    else:
                        break
                if tip > 0.0:
                    out["apex"] = round(min(float(self.height - 1), tip + 1.0), 1)

        def taper(i):
            t = i / float(max(1, n - 1))
            return out["half_front"] + (out["half_rear"] - out["half_front"]) * t

        ok = [i for i, w in valid if w >= 0.90 * taper(i)]
        if ok:
            out["corner_front"] = round(min(ok) / float(n), 3)
            out["corner_rear"] = round((n - 1 - max(ok)) / float(n), 3)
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
        # Turn 981 (review 2, D1-5.1) proposed taking the paint's chromaticity from the palette's paint model and
        # the brightness reference from the paint rows only. Measured and reverted: the palette model moved the
        # detected screen on the taxis off the art's band onto the roof sign (Taxi Xpress 42..46 -> 75..80, Taxi
        # 32..35 -> 63..67), the hot-dog dummies (28..35 -> 59..62) and Wreck 0 (94..98 -> 72..78), and the paint
        # rows' 88th percentile lost the screens whose roof is lit brighter than their bonnet (Jefferson 55..67 ->
        # 64..66) — 32 windscreens and 43 rear windows changed across the fleet, several for the worse.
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
            # Disjoint bands (review 2, S3): the screen ends the row before the roof starts, the roof ends the
            # row before the rear screen starts — the old ranges shared their boundary rows.
            ws_end = int(canopy[0] + 0.25 * span)
            rw_start = int(canopy[1] - 0.25 * span)
            return {"roof": (ws_end + 1, max(ws_end + 1, rw_start - 1)),
                    "windscreen": (int(canopy[0]), ws_end),
                    "rear_window": (rw_start, int(canopy[1])),
                    "canopy": True}
        peak = float(np.nanmax(distance[y0:y1 + 1])) if np.isfinite(distance[y0:y1 + 1]).any() else 0.0
        if peak < 0.12:
            return {"roof": (int(roof[0]), int(roof[1])), "windscreen": None, "rear_window": None, "canopy": False}
        candidate = np.isfinite(distance) & (distance > max(0.16, 0.55 * peak)) & np.isfinite(S) & \
            (S < 0.90 * ref)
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
        if windscreen is not None and windscreen[1] - windscreen[0] + 1 < 3:
            # A band two rows deep next to the roof is not a screen: it is the edge of something drawn on the roof
            # (the Taxi Xpress's roof sign leaves the rows 76..77 just before the roof's bright run, while the
            # art's windscreen is the band 42..46 under the roof's checker stripe) — the search goes on to the next
            # solid band before it instead of making the whole roof start at the sliver. The band it finds still
            # has to be one the game's table can place at the front of the cabin (the same 10 % the reconciler
            # allows the art): the Furore GT's next band back is the bonnet's chrome stripe (rows 13..27 against
            # the table's row 41), which is not a screen and is left alone.
            earlier = [r for r in joined if r[1] < windscreen[0] and r[1] - r[0] + 1 >= 3
                       and r[1] - r[0] + 1 <= longest and r[0] - y0 >= 0.02 * n]
            if earlier:
                pick = max(earlier, key=lambda r: r[1])
                table = self._table_cabin_rows()
                if table is None or pick[0] - 0.10 * n <= table[0] <= pick[1] + 0.10 * n:
                    windscreen = pick
            if windscreen[1] - windscreen[0] + 1 < 3:
                # The sliver can also be the dark edge of a screen painted in neutral dark glass, where the
                # chromaticity test only catches its darkest few rows: the Furore GT's screen runs rows 43..55 and
                # only 53..54 stand out from the paint's hue. Grow the sliver over the rows that stay dark
                # (S < 0.60 ref, the dark-glass threshold the fallback below uses) and keep the grown band when the
                # game's table can still place it at the front of the cabin.
                dark = np.isfinite(S) & (S < 0.60 * ref)
                lo, hi = windscreen
                while lo - 1 >= y0 and dark[lo - 1] and windscreen[1] - (lo - 1) + 1 < longest:
                    lo -= 1
                while hi + 1 <= y1 and dark[hi + 1] and (hi + 1) - windscreen[0] + 1 < longest:
                    hi += 1
                table = self._table_cabin_rows()
                grown = (lo, hi)
                if (hi - lo + 1) > (windscreen[1] - windscreen[0] + 1) and \
                        (table is None or grown[0] - 0.10 * n <= table[0] <= grown[1] + 0.10 * n):
                    windscreen = grown
        windscreen_dark = False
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
                    windscreen_dark = True
        rear = min(after, key=lambda r: r[0]) if after else None
        if rear is None and windscreen_dark:
            # A rear screen painted in the same neutral dark glass the windscreen fallback just found is blind to
            # the chromaticity test too (the Cop Car draws its two dark panes around a pale pillar at sprite rows
            # 108..110 and reads 0.03-0.08 off the paint's hue, under the 0.16 threshold). Only a windscreen the
            # dark fallback vouched for lets this branch run: other sprites have dark tail rows near the table's
            # rear offset that are not glass (the Wellard's tail, the Fire Truck's, the G4 Bank Van's). The band is
            # the dark rows right behind the roof at the same 2-16 % length, and its centre must sit within 0.03 n
            # of the game's table offset — tighter than the windscreen's 0.045 n, which the Wellard's tail rows
            # 5.5 rows from the table would have passed.
            dark2 = np.isfinite(S) & (S < 0.68 * ref)
            runs2 = [(a, b) for a, b in row_runs(dark2, y0, y1) if 0.02 * n <= b - a + 1 <= 0.16 * n]
            # The bright run the roof came from can be cut short before the band (the Cop Car's roof ends at row 69
            # in this reading — the red/blue light bar breaks the run), so the band is anchored on the game's table
            # offset rather than on `roof[1]`; it only has to lie behind the bright run.
            behind = [r for r in runs2 if r[0] > roof[1] and y1 - r[1] >= 0.02 * n]
            table = self._table_cabin_rows()
            if behind and table is not None:
                pick = min(behind, key=lambda r: abs((r[0] + r[1]) * 0.5 - table[1]))
                if abs((pick[0] + pick[1]) * 0.5 - table[1]) <= 0.03 * n:
                    rear = pick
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

    def _waist_cabin_start(self, y0, front_door):
        """Where the body starts to narrow into its waist ahead of the front doorway (review 2, S3): the last row
        before the door where the silhouette is at least 1.5 px narrower than the row before it (the Wellard row
        47); the door edge less 6 % of the body when the art draws no waist."""
        start = None
        prev = None
        for y in range(y0, int(front_door) + 1):
            xs = np.nonzero(self.mask[y])[0]
            width = float(xs.max() - xs.min() + 1) if len(xs) else 0.0
            if prev is not None and width <= prev - 1.5:
                start = y
            prev = width
        if start is None:
            return front_door - 0.06 * max(1, self.height - 1 - y0)
        return float(start)

    def _reconcile_cabin(self, measured, table_rows, y0, y1):
        """Joins the art's bands with the game's own car table: the table knows where the side windows sit along the
        body (they are the offsets the game itself smashes a window at), the art knows what the glass looks like.
        Where the art is confident the two agree to a row or two; where the art is fooled — a taxi sign over the roof,
        a checker stripe down the bonnet splitting the bright run in two, a van's whole body being one bright box —
        the table says where the cabin is and the art only refines the screens at its two ends."""
        if table_rows is None:
            return measured
        # Turn 981 (review 2, S3): the table's window offsets are where the game smashes a side window, not a
        # cabin — a wagon, a trailer or a tank has none to place (only a locomotive's or a coach's cab screen),
        # a lorry's cab ends with its door, and a table entry that puts the windscreen behind the front doorway
        # (the Wellard's front_window -8) or in the rear half of the car is a broken number.
        if self.kind in ("train", "trailer", "tank") and \
                not (self.kind == "train" and self.style in ("loco", "coach")):
            return measured if (measured and measured.get("roof")) else None
        if measured is None:
            measured = {"roof": None, "windscreen": None, "rear_window": None, "canopy": False}
        t0, t1 = table_rows
        length = float(max(1, y1 - y0))
        art_rows = float(max(1, y1 - y0 + 1))
        if self.kind in ("truck", "tow", "pickup") and self.door_rows:
            t1 = min(t1, int(round(max(self.door_rows) + 0.04 * art_rows)))
        if self.kind in ("car", "sports", "compact", "limo") and self.door_rows and t0 > 0:
            front_door = float(min(self.door_rows))
            if t0 > front_door + 0.02 * art_rows or t0 > 0.52 * art_rows:
                t0 = int(round(self._waist_cabin_start(y0, front_door)))
        span = float(t1 - t0)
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
        # A van's, a bus's or an APC's rear zone is the end of the roof, not a slanted sedan screen (S3): only a
        # measured rear window is kept for them.
        van_like = self.kind in ("van", "bus", "apc")
        if rw_measured:
            rear_window = rw
        elif van_like:
            rear_window = None
        else:
            rear_window = (int(t1 - depth), int(t1))
        roof_lo = windscreen[1] + 1
        roof_hi = rear_window[0] - 1 if rear_window else int(t1)
        if roof_hi - roof_lo + 1 < 0.35 * span:
            roof_lo = int(t0 + 0.08 * span)
            roof_hi = int(t1 - 0.09 * span)
            windscreen = (int(t0), roof_lo - 1)
            rear_window = None if van_like else (roof_hi + 1, int(t1))
            ws_measured = False
            rw_measured = bool(rear_window is None)
        synth = ([] if ws_measured else ["windscreen"]) + ([] if rw_measured else ["rear_window"])
        if rear_window is None:
            synth = [key for key in synth if key != "rear_window"]
        return {"roof": (roof_lo, roof_hi), "windscreen": windscreen, "rear_window": rear_window,
                "canopy": False, "synthetic": synth}

    def _band_from_profile(self, band):
        """The cabin rows read off the sprite's own centre-line brightness where the game's car table put the band
        somewhere else than the doorways sit: the windscreen is the dark dip just ahead of the front doorway, the
        roof the bright stretch behind it, the rear window the next dip behind the roof with its rear edge where
        the profile climbs back to the tail's own brightness. The doorways are the only part of that chain that is
        not eyeballed: they come from the sprite's own opening frames (`self.door_rows`), so the measurement only
        runs where a table-placed band clearly stands off them (`_band_off_doors`) and is rejected unless the band
        it reads still holds the doorways — a re-reading of the art, not a licence to move the cabin anywhere."""
        if not self._band_off_doors(band):
            return None
        profile = self._centre_profile()
        if profile is None:
            return None
        py0, py1, L, C = profile
        n = py1 - py0 + 1
        S = smooth_rows(L, py0, py1, 1)
        front, rear = self.door_rows
        # The windscreen's dip: the darkest row just ahead of the front doorway (the fold of the glass between the
        # bonnet and the roof). A car whose table band is right never gets here; the window is kept narrow so a
        # bonnet's own shading further up cannot be picked instead.
        lo = int(max(py0, front - 0.14 * n))
        hi = int(min(py1, front + 0.03 * n))
        if hi - lo < 3:
            return None
        seg = S[lo:hi + 1]
        if not np.isfinite(seg).any():
            return None
        dip = lo + int(np.nanargmin(seg))
        behind = S[int(min(py1, dip + 0.06 * n)):int(min(py1, dip + 0.35 * n)) + 1]
        plateau = float(np.nanpercentile(behind, 80)) if np.isfinite(behind).any() else 0.0
        if plateau <= 0.05 or not np.isfinite(S[dip]) or S[dip] > 0.72 * plateau:
            return None
        # The dark-glass threshold against the roof's own brightness, and the roof it is measured against: the
        # windscreen's rear edge, the first row behind the dip that reaches the roof.
        dark = 0.72 * plateau
        ws_front = dip
        while ws_front - 1 >= py0 and np.isfinite(S[ws_front - 1]) and S[ws_front - 1] >= S[ws_front] - 0.02:
            ws_front -= 1
        ws_rear = dip
        while ws_rear + 1 <= py1 and np.isfinite(S[ws_rear + 1]) and S[ws_rear + 1] < dark:
            ws_rear += 1
        # The rear window: the first stretch behind the roof that falls under the same threshold, and its rear
        # edge where the profile comes back up to the tail's own brightness (the panel behind the screen).
        y = ws_rear + max(2, int(0.08 * n))
        while y <= py1 and not (np.isfinite(S[y]) and S[y] < dark):
            y += 1
        if y > py1:
            return None
        rw_front = rw_back = y
        while rw_back + 1 <= py1 and np.isfinite(S[rw_back + 1]) and S[rw_back + 1] < dark:
            rw_back += 1
        tail = S[rw_back:int(min(py1, rw_back + 0.08 * n)) + 1]
        lit = 0.75 * float(np.nanmax(tail)) if np.isfinite(tail).any() else 0.0
        rw_end = rw_back
        while rw_end + 1 <= py1 and np.isfinite(S[rw_end + 1]) and S[rw_end + 1] < lit:
            rw_end += 1
        if rw_front - ws_rear - 1 < 0.10 * n:
            return None
        # The doorway has to sit inside the band it read, with the rake margins the measured bands run
        # (tools/spritescan: the measured windscreen base runs 0..16 % of the body ahead of the front doorway, the
        # rear window base 0..30 % behind the rear doorway); otherwise the reading is not this car's cabin.
        art_h = float(self.height)
        if not (-0.04 * art_h <= front - ws_front <= 0.16 * art_h):
            return None
        if not (0.0 <= rw_end - rear <= 0.30 * art_h):
            return None
        return {"windscreen": (int(ws_front), int(ws_rear)), "roof": (int(ws_rear + 1), int(rw_front - 1)),
                "rear_window": (int(rw_front), int(rw_end))}

    def _band_off_doors(self, band):
        """Whether the band the game's table placed stands clearly off the measured doorways: both screens are
        synthetic (the art gave none of the rows) and a doorway is missing from the band — its front edge ahead of
        the band's windscreen, or its rear edge behind the band's rear window. The thresholds are the measured
        fleet's own: the windscreen base sits at worst 3.5 % of the body behind a front doorway (the Beamer), and
        the rear window base at least 7 % behind a rear one (tools/spritescan: the measured bands of the 83)."""
        if not self.door_rows:
            return False
        synthetic = set(band.get("synthetic") or [])
        if not {"windscreen", "rear_window"} <= synthetic:
            return False
        ws = band.get("windscreen")
        rw = band.get("rear_window")
        if not ws or not rw:
            return False
        front, rear = self.door_rows
        n = float(max(1, self.height))
        return (front - ws[0]) < -0.035 * n or (rw[1] - rear) < 0.05 * n

    def _find_glass(self):
        """The windows of the sprite, plus the two measurements taken on the glass that was found: the split
        windscreen's post (`windscreen_post`) and the width / corner rounding of each screen band (`glass_band`)."""
        self._find_glass_rows()
        if not self.cabin:
            return
        x0, x1 = self.cabin.get("x0", 0), self.cabin.get("x1", 0)
        ws = self.cabin.get("windscreen")
        rw = self.cabin.get("rear_window")
        synth = set(self.cabin.get("synthetic") or [])
        # A band the art did not draw (the game's car table placed it — `synthetic`) is no evidence of a pillar: the
        # rows are wherever the table says a screen is, on a van's, a bus's or a truck's flat roof, and the "brighter
        # centre" reading then split the roof (turn 544: 22 of the 36 split screens were synthetic bands).
        # A band the art drew is measured by `_split_post`; a table-placed band cannot vouch for a pillar with
        # the band average, but a row-by-row gap in real glass can (the Dementia Limousine, Pickup, Truck Cab SX,
        # Karma Bus: their dark panes made the classifier fall back to the table rows).
        if ws and "windscreen" not in synth:
            self.cabin["windscreen_post"] = self._split_post(ws, x0, x1)
        elif ws:
            post = self._split_post_curve(ws, x0, x1)
            if not post.get("present") and self._band_glass_share(ws, x0, x1) >= 0.18:
                # A table-placed band that really is on glass (a third of the band's body pixels the classifier
                # calls glass — the Bus 0.34, the Panto 0.46, against the Stretch Limousine's 0.05 on its bonnet):
                # the band average can be trusted after all, and it reads the wide centre post of the Bus and the
                # bright post of the Panto that the row-by-row gap test cannot (turn 762).
                post = self._split_post(ws, x0, x1)
            self.cabin["windscreen_post"] = post
        else:
            self.cabin["windscreen_post"] = {"present": False, "x": 0.0, "w": 0.0}
        self.cabin["windscreen_split"] = bool(self.cabin["windscreen_post"].get("present"))
        self.cabin["rear_post"] = (self._rear_split(rw, x0, x1) if rw and "rear_window" not in synth
                                   else {"present": False, "x": 0.0, "w": 0.0})
        self.cabin["rear_window_split"] = bool(self.cabin["rear_post"].get("present"))
        # A band the art did not yield (the game's table placed it) is still measured when the band really is on
        # glass: the same 0.18 share the split-post reading trusts (the Bus 0.34, the Karma Bus 0.29, the Pickup
        # 0.46, the Dementia Limousine 0.90 — against the Stretch Limousine's 0.05 on its bonnet). The builder
        # then gets the screen's own plan taper instead of the generic width (plan P6, turn 889).
        ws_drawn = "windscreen" not in synth
        ws_band = self._glass_band(ws, x0, x1) if ws is not None else None
        # A table-placed band is read only when the classifier saw a pane in it: the 0.18 share (the split-post
        # gate) and a plan width that does not jump row to row (`coherent`, turn 898 — the Bank Van's bright
        # reflection screen was read at 0.5 where the art draws ~0.7).
        ws_real = ws_drawn or (ws_band is not None and self._band_glass_share(ws, x0, x1) >= 0.18
                               and bool(ws_band.get("coherent")))
        self.cabin["glass_band"] = {
            "windscreen": ws_band if ws_real else
            {"half": 0.0, "corner_front": 0.0, "corner_rear": 0.0, "half_front": 0.0, "half_rear": 0.0,
             "arc": [], "coherent": False},
            "rear_window": self._glass_band(rw, x0, x1, rear=True) if "rear_window" not in synth
            else {"half": 0.0, "corner_front": 0.0, "corner_rear": 0.0, "half_front": 0.0, "half_rear": 0.0}}

    def _rear_band_from_glass(self, measured, glass_like, band_body, y0, y1):
        """The rear window the centre-line reading missed: a screen drawn around a centre post (the Stinger's two
        panes with the body between them) or in a glass too close in hue to the paint (the Michelli Roadster's)
        leaves `_measured_windows` with no rear band, and the game table then places a four-row strip where the
        art draws ten to seventeen. Read off the glass-like classifier instead: the share of glass-like pixels in
        the middle third of the body, per row; the first band of three rows or more behind the roof (within a gap
        of 7 % of the body) becomes the rear window, and the roof ends where that band starts."""
        roof = measured.get("roof")
        if not roof:
            return measured
        n = float(max(1, y1 - y0))
        gap = max(3, int(round(0.07 * n)))
        r0 = int(roof[1]) + 1
        runs, cur = [], None
        for y in range(r0, y1 + 1):
            total = float(band_body[y].sum())
            share = float((glass_like[y] & band_body[y]).sum()) / total if total > 0.0 else 0.0
            if share >= 0.25:
                cur = (y, y) if cur is None else (cur[0], y)
            elif cur is not None:
                runs.append(cur)
                cur = None
        if cur is not None:
            runs.append(cur)
        for start, end in runs:
            if end - start + 1 < 3:
                continue
            if start - r0 > gap:
                break
            out = dict(measured)
            out["rear_window"] = (int(start), int(end))
            out["synthetic"] = [key for key in (measured.get("synthetic") or []) if key != "rear_window"]
            if start - 1 >= int(roof[0]) + 4:
                out["roof"] = (int(roof[0]), int(start) - 1)
            return out
        return measured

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
        if self.cabin_rows:
            measured = dict(self.cabin_rows)
        # The pixel classifier shared with the renderer: paint keeps the paint's saturation, so dark neutral glass
        # is not mistaken for paint and the glass bands below stop being rectangles filled across the whole body.
        layers = paint_layers(self.rgb, self.mask & self.body_mask, distance_inside(self.mask) <= 1.01)
        glass_like = layers["glass_like"] & body
        # Kept before the bands clip it to their own rows: a V-shaped screen's panes run on past the band as thin
        # tips, and `_glass_band` reads them to find the apex the panes close at.
        self.glass_like = glass_like
        if measured is not None and measured.get("roof") and "rear_window" in (measured.get("synthetic") or []) \
                and self.kind in ("car", "sports", "compact", "limo") and self.shape != "hypercar" \
                and self.style != "wreck":
            measured = self._rear_band_from_glass(measured, glass_like, band_body, y0, y1)
        if measured is not None and measured.get("roof") and self.door_rows \
                and self.kind in ("car", "sports", "compact", "limo") and self.style != "wreck":
            band = self._band_from_profile(measured)
            if band:
                measured = dict(measured)
                measured.update(band)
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
                        # The roof band was cut to start right after the measured screen: once the table's band
                        # takes its place the roof has to start after that one instead, or the two overlap
                        # (the Panto: the rejected screen 21..24 left the roof starting at 25 over the table's
                        # screen 26..29 — the roof was built over the windscreen and the glass pane sat behind
                        # the roof's front edge).
                        roof_band = measured["roof"]
                        new_lo = max(int(roof_band[0]), measured["windscreen"][1] + 1)
                        if new_lo <= int(roof_band[1]):
                            measured["roof"] = (new_lo, int(roof_band[1]))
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
        """The lamps: lit, compact blobs in the two end zones (spriteanalysis.find_lamps — colour against the paint
        model plus local contrast, split at column valleys when two lamps were painted touching). Up to four per end
        (the U-Jerk's pair of round lamps per side); each blob carries its shape, fill, colour kind and front flag."""
        outline = distance_inside(self.mask) <= 1.01
        result = find_lamps(self.palette, self.mask, self.tyre_mask, outline, self.scale)
        self.lamp_front = result["front"]
        self.lamp_rear = result["rear"]
        self.lamp_mask = result["mask"]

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
    def roof_livery(self):
        """True when the roof carries a painted emblem or livery instead of one flat colour of paint (review 2,
        D1-2.1): at least 12 % of the roof band's pixels stand a clear chromaticity distance (> 0.10) off the body
        paint — the GT-A1's white roundel, the taxi's checker, the hot-dog vans' bun, the Furore's stripe. The
        builder maps such a roof with the plan uv (the sprite's own top-down art) instead of sampling one flat
        colour from the middle of the band, which sampled the emblem's own colour and erased it. The plain lit
        roof of most sprites (a brighter shade of the same paint) stays below it."""
        roof = self.roof_mask & self.mask
        area = int(roof.sum())
        if area < 8:
            return False
        return bool(int((self.palette.chroma_dist[roof] > 0.10).sum()) > 0.12 * area)

    def relief_rows(self, stations=25, shares=(0.0, 0.25, 0.5, 0.75, 1.0), radius=4):
        """The art's own shading as a grid the builder can lift the lid by (plan P1): `stations` rows along the body
        (the rows `station_half_widths_px` samples, so the builder's own stations line up with it) by `shares` of
        the row's half width across the lid.

        What it measures is the **high pass** of the art's luminance against the same luminance blurred over `radius`
        art rows: the broad shading of a panel (a bonnet bright down the middle) is the builder's own crown to make,
        and the paint's own median is its colour, so only what is brighter or darker than its surroundings is a
        drawn feature — a bonnet scoop, a rib, the shut lines, a trough, the hot dog on the van's roof. Divided by
        the paint's own contrast (median to p92) and clipped to ±1 (1.0 = a full highlight or a full groove), faded
        to 0 at the silhouette's edge (the flank has to stay even) and averaged left/right so the grid carries no
        cut-out sidewall shadow."""
        lum = luminance(self.rgb)
        # Turn 981 (review 2, S6): the blur runs over paint pixels only. The old box blur crossed the sharp edges
        # of a roof against its black windscreen or of a livery stripe against the paint and printed a halo
        # (+0.79 before a screen, -0.81 on it), which the lid then lifted as a step. Painted decals (emblems, the
        # Z-Type's yellow Z, a checker band, a livery) are not sheet-metal relief either: they stay at 0.
        clean = self.palette.paint & ~self.glass_mask & ~self.tyre_mask & ~self.lamp_mask
        if int(clean.sum()) < 32:
            clean = self.paint_mask & self.mask
        residual = lum - spriteanalysis._masked_blur(lum, clean, radius)
        paint = lum[clean]
        if len(paint):
            median = float(np.median(paint))
            high = float(np.percentile(paint, 92))
            span = max(0.04, high - median)
        else:
            span = 0.12
        detail = np.clip(residual / span, -1.0, 1.0)
        detail = np.where(clean, detail, 0.0)
        detail = detail * np.clip(distance_inside(self.mask) / 3.0, 0.0, 1.0)
        detail = spriteanalysis._masked_blur(detail, clean, 1)
        rows = []
        for i in range(stations):
            r = int(round(i * (self.height - 1) / float(max(1, stations - 1))))
            # The full silhouette's row, tyres included: subtracting the tyre mask put share 1.0 in the body's
            # inside on the axle rows (where the edge taper is 0), and the lid rose over the rear axle (S6).
            cols = np.nonzero(self.mask[r])[0]
            if len(cols) < 4:
                rows.append([0.0] * len(shares))
                continue
            centre = (cols.min() + cols.max()) * 0.5
            half = max(1.0, (cols.max() - cols.min()) * 0.5)
            values = []
            for share in shares:
                num = 0.0
                for sign in (-1.0, 1.0):
                    c = int(round(centre + sign * share * half))
                    c = max(int(cols.min()), min(int(cols.max()), c))
                    num += float(detail[r, c])
                values.append(round(num * 0.5, 3))
            rows.append(values)
        return rows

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

    def roof_sign(self):
        """A taxi's roof sign as the sprite draws it: the dark box painted inside the roof band — where along the
        roof it sits (a share of the roof's length from its front), how many rows it is and how wide its half is
        as a fraction of the body's half width. None when the roof band carries no such box. The builder places
        the lit sign on this box instead of at a fixed middle of the roof (the sprite paints the sign in the
        front third of the roof, the box used to stand at the middle)."""
        if not self.cabin or not self.cabin.get("roof"):
            return None
        r0, r1 = self.cabin["roof"]
        r1 = min(int(r1), self.height - 1)
        if r1 - r0 < 8:
            return None
        body = self.mask & ~self.tyre_mask
        lum = luminance(self.rgb)
        ys, xs = np.nonzero(body)
        if not len(ys):
            return None
        x0, x1 = int(xs.min()), int(xs.max())
        centre = (x0 + x1) * 0.5
        half = max(1.0, (x1 - x0 + 1) * 0.5)
        core = np.abs(np.arange(self.width) - centre) <= half * 0.30
        v = np.array([float(lum[y][body[y] & core].mean()) if (body[y] & core).any() else 0.0
                      for y in range(r0, r1 + 1)])
        ref = float(np.percentile(v, 90))
        if ref <= 0.05:
            return None
        thr = 0.62 * ref
        runs = [r for r in row_runs(v < thr, 0, len(v) - 1)
                if r[1] - r[0] + 1 >= max(4, int(0.10 * (r1 - r0 + 1)))]
        if not runs:
            return None
        a, b = max(runs, key=lambda r: r[1] - r[0])
        # The box carries its own lit face inside the dark frame (a couple of brighter rows): grow the run over the
        # neighbouring rows that are still darker than the roof's own paint, so the sign is measured whole.
        while a - 1 >= 0 and v[a - 1] < 0.78 * ref:
            a -= 1
        while b + 1 < len(v) and v[b + 1] < 0.78 * ref:
            b += 1
        colmask = np.zeros(self.width, bool)
        for y in range(r0 + a, r0 + b + 1):
            colmask |= body[y] & (lum[y] < 0.62 * ref)
        cx = int(round(centre))
        lo = hi = cx
        while lo - 1 >= 0 and colmask[lo - 1]:
            lo -= 1
        while hi + 1 < self.width and colmask[hi + 1]:
            hi += 1
        centre_row = r0 + (a + b) * 0.5
        return {"row": round(float(centre_row), 2),
                "share": round(float((centre_row - r0) / max(1.0, float(r1 - r0))), 3),
                "rows": int(b - a + 1), "len": round(float(b - a + 1) / float(self.height), 4),
                "half": round(float(((hi - lo + 1) * 0.5) / half), 3)}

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

    def hood_catwalk(self):
        """The 1940s bonnet's own edge: a dark groove (the shut line / shadow between the narrow bonnet and the
        fender) along the front section of the sprite. Rows from 6 % of the length to the windscreen (capped at
        30 %) are averaged as a luminance profile against the normalised half width |x| / half; a clear dark dip
        in the band 0.32..0.62 of the half width is the catwalk. Returns {"present": bool} plus the dip's own
        half-width fraction at the front of the bonnet and at the cowl (0 where the art draws none), and the art
        rows those two halves were averaged over (`row_front`, `row_cowl`) — the bonnet's plan is a straight
        taper between those two points."""
        ws_row = self.height * 0.30
        if self.cabin and self.cabin.get("windscreen"):
            ws_row = float(self.cabin["windscreen"][0])
        r0 = int(round(self.height * 0.06))
        r1 = int(round(min(ws_row, self.height * 0.30)))
        if r1 - r0 < 2:
            return {"present": False}
        lum = self.palette.lum
        bins = 20
        rows_prof = []
        valleys = []
        for r in range(r0, r1 + 1):
            xs = np.nonzero(self.mask[r])[0]
            if len(xs) < 8:
                continue
            xc = (xs.min() + xs.max()) * 0.5
            half = max(1.0, (xs.max() - xs.min()) * 0.5)
            u = np.abs(xs - xc) / half
            keep = (u >= 0.0) & (u <= 1.0)
            if not keep.any():
                continue
            idx = np.minimum(bins - 1, (u[keep] * bins).astype(int))
            vals = lum[r, xs[keep]]
            row = np.full(bins, np.nan, np.float64)
            for b in range(bins):
                sel = idx == b
                if sel.any():
                    row[b] = float(vals[sel].mean())
            rows_prof.append(row)
            lo, hi = int(bins * 0.32), int(math.ceil(bins * 0.62))
            seg = row[lo:min(bins, hi + 1)]
            if np.isfinite(seg).any():
                valleys.append((r, (lo + int(np.nanargmin(seg)) + 0.5) / bins))
        if len(rows_prof) < 2:
            return {"present": False}
        stack = np.vstack(rows_prof)
        prof = np.nanmean(stack, axis=0)

        def band_mean(a, b):
            seg = prof[int(a * bins):max(int(a * bins) + 1, int(b * bins))]
            seg = seg[np.isfinite(seg)]
            return float(seg.mean()) if len(seg) else 0.0

        inner = band_mean(0.05, 0.28)
        valley = band_mean(0.36, 0.58)
        fender = band_mean(0.66, 0.94)
        present = bool(valley > 0.0 and valley < 0.5 * (inner + fender) * 0.86
                       and valley < inner * 0.90 and valley < fender * 0.93)
        half_front = half_cowl = 0.0
        row_front = row_cowl = 0.0
        if valleys:
            third = max(1, len(valleys) // 3)
            half_front = float(np.mean([u for _r, u in valleys[:third]]))
            half_cowl = float(np.mean([u for _r, u in valleys[-third:]]))
            # The rows those two averages were taken over: the bonnet's plan is a straight taper between them, so
            # the builder needs where along the car they sit (the window is 6 %..30 % of the length, capped at the
            # windscreen, which is a different span on a long-bonnet car).
            row_front = float(np.mean([r for r, _u in valleys[:third]]))
            row_cowl = float(np.mean([r for r, _u in valleys[-third:]]))
        return {"present": present, "half_front": round(half_front, 3), "half_cowl": round(half_cowl, 3),
                "row_front": round(row_front, 1), "row_cowl": round(row_cowl, 1)}

    def measurements(self):
        def rounded(item):
            return {k: (round(v, 2) if isinstance(v, (int, float)) and not isinstance(v, bool) else v)
                    for k, v in item.items()}

        return {
            "size_px": [int(self.width), int(self.height)],
            "cabin": self.cabin,
            "wheels": [rounded(w) for w in self.wheels],
            # A lamp blob carries strings too now (shape, colour kind, front flag), so not every value is rounded.
            "lamp_front": [rounded(b) for b in self.lamp_front],
            "lamp_rear": [rounded(b) for b in self.lamp_rear],
            "windscreen_bow": self.windscreen_bow(),
            "roof_beacon": self.roof_beacon(),
            "glass_pixels": int(self.glass_mask.sum()),
            "roof_pixels": int(self.roof_mask.sum()),
            "tyre_pixels": int(self.tyre_mask.sum()),
            "peak_height": round(self.peak_height, 3),
        }

# ---- Sections along the length ----
# The sections in the order they sit along a car, front (row 0) first. `nose` and `tail` are whatever is outside the
# cabin: a bonnet, a boot, a flat bed, the end cap of a van.
NAMES = ("nose", "windscreen", "roof", "rear_window", "tail", "body")


def row_spans(mask):
    """For every row the art's first and last painted column (None where the row is empty)."""
    height = mask.shape[0]
    spans = [None] * height
    for y in range(height):
        xs = np.nonzero(mask[y])[0]
        if len(xs):
            spans[y] = (int(xs.min()), int(xs.max()))
    return spans


def _half(spans, y):
    return 0.0 if spans[y] is None else (spans[y][1] - spans[y][0] + 1) * 0.5


def _mean_half(spans, rows):
    values = [_half(spans, y) for y in rows if 0 <= y < len(spans) and spans[y] is not None]
    return float(np.mean(values)) if values else 0.0


def layout_of(parts):
    """Which shape family the measured bands make: a saloon has a windscreen *and* a rear window, a van or a truck
    cab has a windscreen only, a box (a bus, a train, a tank) has neither: one long roof."""
    cabin = parts.cabin or {}
    roof, windscreen, rear = cabin.get("roof"), cabin.get("windscreen"), cabin.get("rear_window")
    if not roof:
        return "plain"
    if cabin.get("canopy"):
        return "canopy"
    if windscreen and rear:
        return "three-box"
    if windscreen or rear:
        return "cab-box"
    return "box"


def sections(parts):
    """The sprite cut into sections along its length. Returns a dict:

    `layout`   as `layout_of`: three-box / cab-box / box / canopy / plain
    `sections` a list of {name, row0, row1, fraction, half (cells, mean), half_start/mid/end, half_max, taper},
               in order from the front
    `y_first`, `y_last`, `length_px`, `half_max` (cells) — the body's own extent
    `axles`    the game's wheel offsets from the car table as fractions of the length, `wheel_rows` the tyre blobs
               the scan found (a cross-check only: the blobs go missing on light tyres)
    `corner`   how long the silhouette takes to reach its full width from each end (a fraction of the length): the
               radius a modeller has to round the nose and the tail with
    """
    body = parts.body_mask
    spans = row_spans(body)
    ys = np.nonzero(body.any(axis=1))[0]
    if not len(ys):
        return None
    y_first, y_last = int(ys.min()), int(ys.max())
    length = y_last - y_first + 1
    cell_x = float(parts.info["w"]) / 64.0 / parts.width if parts.info else 1.0
    cabin = parts.cabin or {}
    roof = cabin.get("roof")
    windscreen = cabin.get("windscreen")
    rear = cabin.get("rear_window")

    # The row bands: whatever the centre line gave; a car with no measured band is one section.
    bands = {}
    if roof:
        before = windscreen[0] if windscreen else roof[0]
        bands["nose"] = (y_first, before - 1)
        if windscreen:
            bands["windscreen"] = tuple(windscreen)
        bands["roof"] = tuple(roof)
        # The tail keeps at least a couple of rows (review 2, S3): a synthetic rear window that ran to the last
        # row left the tail band reversed (Box Truck [216, 215], Land Roamers, Wreck 6).
        min_tail = max(2, int(0.02 * length))
        if rear:
            rear = (rear[0], max(rear[0], min(rear[1], y_last - min_tail)))
            bands["rear_window"] = tuple(rear)
        after = rear[1] if rear else roof[1]
        after = min(after, y_last - min_tail)
        bands["tail"] = (after + 1, y_last)
    else:
        # Nothing measured along the centre line (a bus, a train, a tank): the body is one section, not a guess.
        bands["body"] = (y_first, y_last)

    out = []
    for name in NAMES:
        band = bands.get(name)
        if band is None:
            continue
        row0, row1 = max(y_first, band[0]), min(y_last, band[1])
        if row1 < row0:
            continue
        rows = list(range(row0, row1 + 1))
        start = _mean_half(spans, rows[:max(1, len(rows) // 5)])
        end = _mean_half(spans, rows[-max(1, len(rows) // 5):])
        middle = _mean_half(spans, rows[len(rows) // 3:max(len(rows) // 3 + 1, 2 * len(rows) // 3)])
        out.append({
            "name": name,
            "row0": int(row0),
            "row1": int(row1),
            "fraction": round(len(rows) / float(length), 4),
            "half": round(_mean_half(spans, rows) * cell_x, 4),
            "half_start": round(start * cell_x, 4),
            "half_mid": round(middle * cell_x, 4),
            "half_end": round(end * cell_x, 4),
            "half_max": round(max(_half(spans, y) for y in rows) * cell_x, 4),
            "taper": round((end - start) / max(1.0, _mean_half(spans, rows)), 3),
        })

    half_max = max(_half(spans, y) for y in range(y_first, y_last + 1)) * cell_x
    # The corner of the plan: how many rows in from the end the silhouette takes to reach 95 % of the width the body
    # has a sixth of the way in. A pointed nose (a sports car) needs a long radius, a van's a short one.
    body_half = _half(spans, y_first + max(1, int(length / 6.0))) * cell_x
    corner = {}
    for label, rows in (("front", range(y_first, y_last + 1)), ("rear", range(y_last, y_first - 1, -1))):
        reach = None
        for step, y in enumerate(rows):
            if _half(spans, y) * cell_x >= 0.95 * max(body_half, 1e-6):
                reach = step
                break
        corner[label] = round((reach if reach is not None else 0) / float(length), 4)

    # The axles: the game's own wheel offsets from the table, as fractions of the body's length (they are the ones
    # the physics and the model's wheels use; the tyre blobs the scan finds are only a cross-check).
    axles = []
    if parts.info and parts.info.get("h"):
        scale_rows = parts.height / float(parts.info["h"])
        for key in ("front_wheel", "rear_wheel"):
            if key in parts.info:
                row = parts.height * 0.5 - parts.info[key] * scale_rows
                axles.append(round((row - y_first) / float(length), 4))
    wheel_rows = sorted(round((w["y"] - y_first) / float(length), 4) for w in parts.wheels)
    return {
        "layout": layout_of(parts),
        "sections": out,
        "y_first": y_first,
        "y_last": y_last,
        "length_px": length,
        "half_max": round(half_max, 4),
        "corner": corner,
        "axles": sorted(axles),
        "wheel_rows": wheel_rows,
    }


def section_at(measured, row):
    """The section a sprite row falls in (None outside the body)."""
    for s in measured["sections"]:
        if s["row0"] <= row <= s["row1"]:
            return s
    return None


def describe(measured):
    """One line of text, for the study's report: the sections and their fractions of the length."""
    return "  ".join("%s %.0f%%" % (s["name"][:5], 100.0 * s["fraction"]) for s in measured["sections"])

# ---- The rim band just inside the silhouette ----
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
    lum = luminance(parts.rgb)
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


def _glass_runs(row):
    """The glass runs of one row of the mask, as (first, last) column pairs."""
    xs = np.nonzero(row)[0]
    if not len(xs):
        return []
    out = []
    start = prev = int(xs[0])
    for x in xs[1:]:
        x = int(x)
        if x > prev + 1:
            out.append((start, prev))
            start = x
        prev = x
    out.append((start, prev))
    return out


def _theil_sen(points):
    """The robust straight line through (x, y) points: the median of the pairwise slopes and the median intercept
    it leaves. One row whose glass ran into a highlight cannot tilt it the way a least-squares fit is pulled."""
    slopes = []
    for i in range(len(points)):
        xi, yi = points[i]
        for j in range(i + 1, len(points)):
            xj, yj = points[j]
            if xj != xi:
                slopes.append((yj - yi) / float(xj - xi))
    if not slopes:
        return 0.0, float(np.median([y for _x, y in points]))
    slope = float(np.median(slopes))
    return slope, float(np.median([y - slope * x for x, y in points]))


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

# ---- Door spans from the game's own opening frames ----
PIXELS_PER_CELL = 64.0
# Car_10.cpp kDoorFirstDeltaIdx_61A808: the CarDeltaBitsEnum bit that holds frame 1 of each door; frame f is
# bit + f - 1. Door 0 = front-right, 1 = front-left, 2 = rear-right, 3 = rear-left.
DOOR_FIRST_DELTA = (7, 24, 11, 28)
# Car_Door::AnimateOpening: mAnimationFrame runs 1..4 (0 = closed, no bit set).
DOOR_FRAME_COUNT = 4
# DamageAreaFlags::ApplyDamageDeltas: a mask bit >= 22 applies delta slot (bit - 17) mirrored horizontally.
DOOR_MIRROR_FROM = 22
DOOR_MIRROR_OFFSET = 17
# CarDeltaBitsEnum (Source/enums.hpp): what each of the 32 mask bits of a car sprite patches. Bits 22..31 reuse a
# slot of bits 5..14 mirrored, so the delta table itself carries slots 0..21.
CAR_DELTA_BITS = ("TopLeftDamage_0", "TopRightDamage_1", "BottomRightDamage_2", "BottomLeftDamage_3",
                  "WindshieldDamage_4", "BackRightBrakeLight_5", "FrontRightHeadlight_6",
                  "BottomRightDoor1_7", "BottomRightDoor2_8", "BottomRightDoor3_9", "BottomRightDoor4_10",
                  "TopRightDoor1_11", "TopRightDoor2_12", "TopRightDoor3_13", "TopRightDoor4_14",
                  "BottomLeftRoofLight_15", "BottomRightRoofLight_16", "TopLeftRoofLight_17", "TopRightRoofLight_18",
                  "Bit19_19", "Bit20_20", "Bit21_21", "BackLeftBrakeLight_22", "FrontLeftHeadlight_23",
                  "BottomLeftDoor1_24", "BottomLeftDoor2_25", "BottomLeftDoor3_26", "BottomLeftDoor4_27",
                  "TopLeftDoor1_28", "TopLeftDoor2_29", "TopLeftDoor3_30", "TopLeftDoor4_31")


def read_page(path):
    with open(path, "rb") as handle:
        magic = handle.read(4)
        if magic != b"RGBA":
            raise ValueError("%s: not an RGBA page" % path)
        width, height = struct.unpack("<II", handle.read(8))
        return Image.frombytes("RGBA", (width, height), handle.read(width * height * 4))


class Atlas:
    def __init__(self, folder, name):
        self.image = read_page(os.path.join(folder, "atlas_%s.rgba" % name))
        with open(os.path.join(folder, "atlas_%s.json" % name), "r", encoding="utf-8") as handle:
            self.rects = {entry["name"]: entry for entry in json.load(handle)["sprites"]}

    def crop(self, name):
        entry = self.rects.get(name)
        if not entry:
            return None
        return np.asarray(self.image.crop((entry["x"], entry["y"], entry["x"] + entry["w"],
                                           entry["y"] + entry["h"]))).astype(np.int16)


def _mask_angle(mask):
    """The long axis of a mask, in degrees (0 = across the car, 90 = along it), or None for a speck."""
    ys, xs = np.where(mask)
    if len(xs) < 4:
        return None
    pts = np.stack([xs - xs.mean(), ys - ys.mean()], 1).astype(float)
    cov = pts.T @ pts / len(pts)
    w, v = np.linalg.eigh(cov)
    d = v[:, int(np.argmax(w))]
    return math.degrees(math.atan2(d[1], d[0])) % 180.0


def _angle_diff(a, b):
    d = abs(a - b) % 180.0
    return min(d, 180.0 - d)


def _leaf_degrees(mask):
    """The long axis of a leaf measured from the car's length axis: 0 = along the body, 90 = straight across it
    (an open door standing square out of the flank), folded to 0..90 so the left and the right side read alike."""
    a = _mask_angle(mask)
    if a is None:
        return None
    d = (90.0 - a) % 180.0
    return min(d, 180.0 - d)


def _bbox(mask):
    """[row0, row1, col0, col1] of a mask, or None when it is empty."""
    ys, xs = np.where(mask)
    if not len(ys):
        return None
    return [int(ys.min()), int(ys.max()), int(xs.min()), int(xs.max())]


def _component_sizes(mask):
    """Pixel counts of the 8-connected blobs of a mask, largest first (a rear door pair draws two leaves)."""
    height, width = mask.shape
    seen = np.zeros_like(mask, dtype=bool)
    sizes = []
    for y in range(height):
        for x in range(width):
            if not mask[y, x] or seen[y, x]:
                continue
            stack = [(y, x)]
            seen[y, x] = True
            count = 0
            while stack:
                cy, cx = stack.pop()
                count += 1
                for dy in (-1, 0, 1):
                    for dx in (-1, 0, 1):
                        ny, nx = cy + dy, cx + dx
                        if 0 <= ny < height and 0 <= nx < width and mask[ny, nx] and not seen[ny, nx]:
                            seen[ny, nx] = True
                            stack.append((ny, nx))
            sizes.append(count)
    return sorted(sizes, reverse=True)


def measure_door_lift(base, first, opened):
    """Whether this door lifts about the roof line instead of swinging on a vertical hinge (turn 500).

    Two readings of the frames, both from the art:
    - a side-hinged door's edge sweeps round in the horizontal plane, so the changed rectangle outside the closed
      body turns from along the car at the first frame to across it at the last (measured at least 69 degrees on
      every hinged car); a lifting panel keeps its long axis along the body (0-21 degrees on the four lift cars);
    - the lift is a panel, not an edge: the part outside the flank is a filled plate (the Schmidt, the Furore GT
      and the Wellard draw the panel flat beside the flank), or the part over the body is a plate too (the Benson's
      panel stands over the cabin, with only a sliver outside). A side-hinged door's outside part is a thin bar
      and its inside part is the doorway strip along the flank.
    Checked against a hand review of all 68 car sprites with door frames: lift = 1 Wellard, 35 Benson, 36 Schmidt,
    83 Furore GT; no other car matches."""
    if base is None or opened is None or first is None:
        return False
    if base.shape != opened.shape or base.shape != first.shape:
        return False
    opaque = base[:, :, 3] > 0
    last = np.abs(opened - base).sum(2) > 30
    out_last = last & ~opaque
    ins_last = last & opaque
    a_first = _mask_angle((np.abs(first - base).sum(2) > 30) & ~opaque)
    a_last = _mask_angle(out_last)
    if a_first is None or a_last is None:
        return False
    if _angle_diff(a_first, a_last) >= 40.0:
        return False
    q = np.where(out_last.any(axis=1))[0]
    p = np.where(out_last.any(axis=0))[0]
    if len(q) and len(p):
        oh = int(q.max() - q.min() + 1)
        ow = int(p.max() - p.min() + 1)
        if min(oh, ow) >= 5 and int(out_last.sum()) >= 0.4 * oh * ow:
            return True
    iq = np.where(ins_last.any(axis=1))[0]
    ip = np.where(ins_last.any(axis=0))[0]
    if len(iq) and len(ip):
        ih = int(iq.max() - iq.min() + 1)
        iw = int(ip.max() - ip.min() + 1)
        if iw >= 10 and int(ins_last.sum()) >= 0.5 * ih * iw:
            return True
    return False


def _doorway_rows(kind, outside, row0, row1):
    """The doorway's rows read off the leaf itself, where the repainted flank says something else.

    The pixels that change inside the silhouette are the opening and whatever else the art repaints there: the panel
    of a sliding door after it has moved (the bus: opening and panel together, half again too long), the shade along
    the sill (the Shark's rear door reached six rows into the front one), or only a part of the opening because the
    rest was dark already (the Land Roamer: 5 of 9 rows). The leaf outside the silhouette has no such company:
    a sliding panel stands square before its doorway in the first frame that shows it, still closed; a leaf hinged in front ends at the
    doorway's rear edge in the first frame, nearly shut, and at its front edge in the last, square out."""
    boxes = [_bbox(o) if int(o.sum()) >= 4 else None for o in outside]
    if kind == "slide":
        if boxes[0]:
            return boxes[0][0], boxes[0][1]
        if boxes[-1]:       # flush at first (the train cab): what the panel in its last place leaves uncovered
            if boxes[-1][0] - row0 >= row1 - boxes[-1][1]:
                return row0, boxes[-1][0] - 1
            return boxes[-1][1] + 1, row1
        return row0, row1
    if kind != "swing" or not boxes[-1] or boxes[-1][0] + boxes[-1][1] < row0 + row1:      # (hinged at the rear)
        return row0, row1
    if boxes[0] and boxes[0][0] <= row0 - 3:
        row0 = boxes[0][0]
    if boxes[-1][1] <= row1 - 4:
        row1 = boxes[-1][1]
    return row0, row1


def measure_door_detail(base, frames, table_side):
    """The whole of one door, read from its closed body and its four opening frames (`frames` = crops f1..f4 of
    the same sprite; the game's `open_<model>_d<door>_f<frame>`, the closed body with one delta bit applied).

    Raw sprite pixels throughout: row 0 is the car's REAR, the bottom row its FRONT (the art's front is at the
    bottom, docs-3d/REFERENCE-3D.md "Car sprite orientation"), column 0 the left edge. A pixel is "changed" when the
    frame differs from the closed body by more than 30 in RGB sum; changed pixels inside the closed silhouette are
    the opening (its row span gives the doorway), changed pixels outside it are the leaf/panel.

    `kind` is one of:
    - `swing`      the leaf turns out of the flank about a hinge at one end of the doorway (`hinge_end`), `leaf_deg`
                   running from ~0 (folded along the body) to 60..90 (square out);
    - `lift`       the panel lifts about the roof line as a plate (measure_door_lift: Wellard, Benson, Schmidt,
                   Furore GT);
    - `slide`      the opening is only inside the silhouette, or the panel travels along the flank staying parallel
                   to the car (`leaf_deg` < 45 at the last frame): the vans' sliding door, the bus and train doors;
    - `hatch`      a small sparse inside-only opening (the Tank's hatches);
    - `rear-swing` a door in the rear face drawn as two leaves hinged at the rear corners (two outside blobs);
    - `ramp`       a door in the rear face drawn as one full-width plate (the APC's ramp).
    Returns None when the frames are missing or nothing changes."""
    frames = list(frames) + [None] * max(0, DOOR_FRAME_COUNT - len(frames))
    frames = frames[:DOOR_FRAME_COUNT]
    if base is None or any(frame is None or frame.shape != base.shape for frame in frames):
        return None
    height, width = base.shape[:2]
    # The silhouette at the same threshold the atlas box is cropped with: `> 0` counted the drop shadow
    # under the car as body, which shifted the body rows and the doorway's z0/z1 against art_rect (S7).
    body = base[:, :, 3] >= atlas.ALPHA_SOLID
    body_rows = np.where(body.any(axis=1))[0]
    if not len(body_rows):
        return None
    body_y0, body_y1 = int(body_rows.min()), int(body_rows.max())
    changes = []
    for frame in frames:
        changed = np.abs(frame - base).sum(2) > 30
        changes.append((changed, changed & body, changed & ~body))
    inside = [c[1] for c in changes]
    outside = [c[2] for c in changes]
    ins_last, out_last = inside[-1], outside[-1]
    changed_px = int(changes[-1][0].sum())
    if not ins_last.any() and not out_last.any():
        return None
    outside_any = max(int(o.sum()) for o in outside)
    lift = measure_door_lift(base, frames[0], frames[3])

    # Which side of the sprite the art opens: the door table's side is the authority (`rx` wrapped by a cell);
    # the art's own columns are recorded beside it so a mismatch would show.
    anchor = ins_last if ins_last.any() else out_last
    ys, xs = np.where(anchor)
    side_px = "right" if xs.mean() > (width - 1) * 0.5 else "left"

    if table_side == "rear":
        big = [size for size in _component_sizes(out_last) if size >= 10]
        kind = "rear-swing" if len(big) >= 2 else ("ramp" if big else "slide")
    elif lift:
        kind = "lift"
    elif outside_any == 0:
        box = _bbox(ins_last)
        h = box[1] - box[0] + 1
        w = box[3] - box[2] + 1
        fill = ins_last.sum() / float(h * w)
        kind = "slide" if fill >= 0.7 and h > w else "hatch"
    else:
        ob = _bbox(out_last)
        oh = ob[1] - ob[0] + 1
        ow = ob[3] - ob[2] + 1
        deg = _leaf_degrees(out_last)
        sliding = deg is not None and deg < 45.0 and oh >= 2 * ow
        kind = "slide" if sliding else "swing"

    # `lift` is the legacy flag build_car and the report read; it now means the classified kind is `lift` (the raw
    # measure_door_lift also fires on the two-leaf rear doors, where the panel is not a lifting door).
    record = {"side": table_side, "side_px": side_px, "kind": kind, "lift": kind == "lift"}
    if out_last.any():
        ob = _bbox(out_last)
        swing_row = (ob[0] + ob[1]) * 0.5
    else:
        swing_row = None

    if ins_last.any():
        row0, row1, col0, col1 = _bbox(ins_last)
        row0, row1 = _doorway_rows(kind, outside, row0, row1)
        if swing_row is not None:
            hinge_row = row1 if abs(swing_row - row1) < abs(swing_row - row0) else row0
        else:
            hinge_row = row1
        record.update({"row0": row0, "row1": row1, "col0": col0, "col1": col1})
        record["art_h"], record["art_w"] = height, width
        record["y0"], record["y1"] = body_y0, body_y1
        record["length_px"] = row1 - row0 + 1
        record["hinge_row"] = hinge_row
        if kind == "swing":
            record["hinge_end"] = "front" if abs(hinge_row - row1) <= abs(hinge_row - row0) else "rear"
            body_cols = np.where(body[hinge_row])[0]
            if len(body_cols):
                record["hinge_col"] = int(body_cols.max()) if table_side == "right" else int(body_cols.min())
        else:
            record["hinge_end"] = None

    open_last = int(ins_last.sum())
    record["open_frac"] = [round(int((inside[i] & ins_last).sum()) / float(open_last), 3) if open_last else 0.0
                           for i in range(DOOR_FRAME_COUNT)]
    frames_out = []
    for index in range(DOOR_FRAME_COUNT):
        changed, ins, out = changes[index]
        item = {"f": index + 1, "changed": int(changed.sum()), "inside": int(ins.sum()), "outside": int(out.sum()),
                "leaf_deg": round(_leaf_degrees(out), 1) if int(out.sum()) >= 4 else None}
        box = _bbox(ins)
        if box:
            item["in_rows"] = [box[0], box[1]]
            item["in_cols"] = [box[2], box[3]]
        box = _bbox(out)
        if box:
            item["out_rows"] = [box[0], box[1]]
            item["out_cols"] = [box[2], box[3]]
            item["out_centroid"] = [round(float(np.where(out)[0].mean()), 1), round(float(np.where(out)[1].mean()), 1)]
        frames_out.append(item)
    record["frames_detail"] = frames_out
    record["leaf_deg"] = [item["leaf_deg"] for item in frames_out]
    if kind == "slide":
        centroids = [item["out_centroid"] for item in frames_out if "out_centroid" in item]
        if len(centroids) >= 2:
            # A panel that leaves the flank travels along the car: the row shift of its outside pixels' centroid,
            # + = toward the FRONT (higher row index), - = toward the rear.
            record["slide_px"] = int(round(centroids[-1][0] - centroids[0][0]))
        elif inside[0].any():
            # No pixels leave the silhouette: the panel slides flush over the body, so only the opening shows (the
            # vans' sliding door). The end of the doorway that the first frame reveals is the end the panel has
            # vacated — the panel moves away from it by its own length (the doorway is fully open at the last frame).
            first_box = _bbox(inside[0])
            row0, row1 = record["row0"], record["row1"]
            if abs(first_box[0] - row0) <= abs(first_box[1] - row1):
                record["slide_px"] = record["length_px"]
            else:
                record["slide_px"] = -record["length_px"]
    return record


def measure_door(base, opened, first=None):
    """(rows, hinge_row, side) of one door from the closed and the fully open picture of the same body — the
    turn-145 measurement kept for callers that have only the last frame (measure_door_detail reads all four)."""
    if base is None or opened is None or base.shape != opened.shape:
        return None
    frames = [first, opened, opened, opened]
    frames = [frame if frame is not None else opened for frame in frames]
    detail = measure_door_detail(base, frames, "right")
    if detail is None or "row0" not in detail:
        return None
    return {"row0": detail["row0"], "row1": detail["row1"], "hinge_row": detail["hinge_row"],
            "side": detail["side_px"], "art_h": detail["art_h"], "art_w": detail["art_w"],
            "lift": measure_door_lift(base, first, opened) if first is not None else False}


def door_side_from_table(entry, sprite_width_px):
    """The side the game's own door_info says: `rx` is the side coordinate, wrapped by one cell."""
    rx, ry = entry
    while rx >= 64:
        rx -= 64
    while rx <= -64:
        rx += 64
    if rx == 0:
        return "rear", rx, ry
    return ("right" if rx > 0 else "left"), rx, ry


def door_delta_bits(door):
    """The four CarDeltaBitsEnum mask bits (frames 1..4) and the delta-table slot they read for one door."""
    bits = [DOOR_FIRST_DELTA[door] + frame for frame in range(DOOR_FRAME_COUNT)]
    mirrored = bits[0] >= DOOR_MIRROR_FROM
    slots = [bit - DOOR_MIRROR_OFFSET if mirrored else bit for bit in bits]
    return bits, slots, mirrored


def door_model_span(record, table_h):
    """Adds the model-space span to a measured door record: z0/z1 = the doorway's front/rear edge and hinge_z =
    the hinge row, in cells on the model's length axis (front at -z, rear at +z because sprite row 0 is the rear).
    The model spans the table's `h` cells over the sprite's solid silhouette rows `y0..y1` — the same formula as
    turn 145, so the numbers the 3D specs already carry do not move. A sliding door's travel (`slide_px`, sprite
    rows) is converted the same way into `slide_cells` (signed, + = toward the rear)."""
    length = table_h / PIXELS_PER_CELL
    height = record["y1"] - record["y0"] + 1
    y0 = record["y0"]
    record["z0"] = round(length * 0.5 - (record["row1"] - y0 + 1) / height * length, 4)
    record["z1"] = round(length * 0.5 - (record["row0"] - y0) / height * length, 4)
    record["hinge_z"] = round(length * 0.5 - (record["hinge_row"] - y0 + 0.5) / height * length, 4)
    if "slide_px" in record:
        record["slide_cells"] = round(-record["slide_px"] * length / float(height), 4)
    return record


def main_scan(argv=None):
    parser = argparse.ArgumentParser(prog="spritescan.py", description="Splits a top-down car sprite into its parts.")
    parser.add_argument("--atlases", required=True)
    parser.add_argument("--cars", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--only", default="")
    parser.add_argument("--scale", type=int, default=4)
    args = parser.parse_args(argv)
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


def main_sections(argv=None):
    parser = argparse.ArgumentParser(prog="spritescan.py sections", description="The sprite as sections along its length.")
    parser.add_argument("--atlases", required=True)
    parser.add_argument("--cars", required=True)
    parser.add_argument("--only", default="")
    parser.add_argument("--json", default="", help="write the measurement of every car into this file")
    args = parser.parse_args(argv)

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
        parts = SpriteParts(art, info)
        measured = sections(parts)
        name, kind, style = vehicle_types.vehicle(number)
        report[number] = measured
        print("%3d %-20s %-8s %-9s %s  corner %.2f/%.2f  axles %s" % (
            number, name[:20], kind, style, describe(measured),
            measured["corner"]["front"], measured["corner"]["rear"],
            ",".join("%.2f" % r for r in measured["axles"])))
    if args.json:
        os.makedirs(os.path.dirname(os.path.abspath(args.json)), exist_ok=True)
        with open(args.json, "w", encoding="utf-8") as handle:
            json.dump(report, handle, indent=1)
        print("%d cars -> %s" % (len(report), args.json))


def main_rim(argv=None):
    parser = argparse.ArgumentParser(prog="spritescan.py rim", description="The rim band just inside the silhouette.")
    parser.add_argument("--atlases", required=True)
    parser.add_argument("--cars", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--only", default="")
    args = parser.parse_args(argv)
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
        parts = SpriteParts(art, info)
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


def main_doors(argv=None):
    parser = argparse.ArgumentParser(prog="spritescan.py doors",
                                     description="Every car door measured from the game's own opening frames.")
    parser.add_argument("--dump", default="", help="folder with atlas_car.* and atlas_car_open.* (and "
                                                   "atlas_car_deltas.json) written by REG2_3D_DUMPATLAS")
    parser.add_argument("--cars", default="tools/specs/cars/cars.json", help="cars.json from REG2_3D_CARDBG")
    parser.add_argument("--spec", default="", help="folder of car_spec_NNN.json (prints the table, no dump needed)")
    parser.add_argument("--out", default="", help="write the measurements to this JSON")
    args = parser.parse_args(argv)

    table = {}
    if os.path.exists(args.cars):
        with open(args.cars, "r", encoding="utf-8") as handle:
            table = {int(car["car"]): car for car in json.load(handle)["cars"]}

    base_atlas = open_atlas = None
    inventory = {}
    if args.dump:
        base_atlas = Atlas(args.dump, "car")
        open_atlas = Atlas(args.dump, "car_open")
        delta_path = os.path.join(args.dump, "atlas_car_deltas.json")
        if os.path.exists(delta_path):
            with open(delta_path, "r", encoding="utf-8") as handle:
                for entry in json.load(handle)["deltas"]:
                    inventory[entry["model"]] = {"sprite": entry["sprite"], "true_index": entry["true"],
                                                 "slots": entry["len"]}

    out = {}
    for number in sorted(table):
        car = table[number]
        doors = car.get("doors", 0) or 0
        entries = car.get("door_px") or []
        rows = []
        for index in range(min(doors, 4)):
            entry = entries[index] if index < len(entries) else (0, 0)
            side, rx, ry = door_side_from_table(entry, car["w"])
            bits, slots, mirrored = door_delta_bits(index)
            record = {"door": index, "side": side, "rx": rx, "ry": ry, "delta_bits": bits,
                      "delta_slot": slots[0], "mirrored": mirrored}
            if base_atlas is not None:
                base = base_atlas.crop("car_%03d_p2_r0" % car["sprite"])
                frames = [open_atlas.crop("open_%03d_d%d_f%d" % (number, index, frame))
                          for frame in range(1, DOOR_FRAME_COUNT + 1)]
                present = sum(1 for frame in frames if frame is not None)
                measured = measure_door_detail(base, frames, side) if present == DOOR_FRAME_COUNT else None
                record["frames"] = present
                if measured:
                    record.update(measured)
                    door_model_span(record, car["h"])
                else:
                    record["kind"] = "none"
            rows.append(record)
        out[number] = rows

    if args.spec or not args.out:
        print("%-4s %-10s %-4s %-5s %-5s %-10s %-6s %-10s %-10s %-6s %s" % (
            "car", "kind", "door", "side", "rx,ry", "frames", "rows", "hinge", "end", "z0..z1", "delta"))
        for number in sorted(out):
            for record in out[number]:
                print("%-4d %-10s %-4d %-5s %-10s %-6s %-10s %-10s %-6s %s %s" % (
                    number, record.get("kind", "-"), record["door"], record["side"],
                    "%d,%d" % (record["rx"], record["ry"]), record.get("frames", "-"),
                    "%d..%d" % (record["row0"], record["row1"]) if "row0" in record else "-",
                    record.get("hinge_row", "-"), record.get("hinge_end") or "-",
                    "%.3f..%.3f" % (record["z0"], record["z1"]) if "z0" in record else "-",
                    "%d-%d%s" % (record["delta_bits"][0], record["delta_bits"][-1],
                                 "M" if record.get("mirrored") else "")))

    if args.out:
        os.makedirs(os.path.dirname(args.out) or ".", exist_ok=True)
        payload = {"doors": {str(k): v for k, v in sorted(out.items())},
                   "inventory": {str(k): v for k, v in sorted(inventory.items())}}
        with open(args.out, "w", encoding="utf-8") as handle:
            json.dump(payload, handle, indent=1)
        print("%d cars, %d doors -> %s" % (len(out), sum(len(v) for v in out.values()), args.out))
    return 0


COMMANDS = {"scan": main_scan, "sections": main_sections, "rim": main_rim, "doors": main_doors}


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    command = argv[0] if argv and argv[0] in COMMANDS else "scan"
    if argv and argv[0] in COMMANDS:
        argv = argv[1:]
    return COMMANDS[command](argv)


if __name__ == "__main__":
    sys.exit(main())
