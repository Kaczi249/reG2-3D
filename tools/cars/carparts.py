"""Per-pixel part map of a car sprite, for the model builder — and the pixel-level paint/detail map.

The sprite is the only view of a car the game has, and a car is not just paint, glass and a roof: the art draws the
bonnet, the boot lid, the doors, the bumpers, the grille, the mirrors, the lamps, vents, a roof sign or a bonnet
ornament. `SpriteParts` (spritescan.py) gives the first coarse masks; this pass walks the sprite pixel by pixel on top
of them and labels every pixel with the part it belongs to, so the generator can build those parts at the places the
sprite actually draws them instead of from rectangles and guesses.

The labels are built from the art's own shapes: a mask is a connected component of pixels, not a row band. The
summary written to the car spec carries measured extents, lateral/longitudinal positions and sizes as fractions of
the body, plus a short list of the small details (ornaments, vents, mirrors, grille, lamps) the builder can turn into
geometry or material.

Turn 377: the pixel roles and the lamps come from the rebuilt analysis in `spriteanalysis.py` (`SpriteParts.palette` —
the paint-model palette plus local contrast; `parts.lamp_mask` — the lamp components `find_lamps` kept, split and
colour-classified). The details' ornaments are the lit elements of that palette that stand out from their panel
(`Palette.contrast`), so a flat lit roof is not ornamented; the bumper and grille finish is chrome when the palette
calls most of their pixels chrome.

Turn 379: `analyse(parts)` is now a two-stage per-pixel analyser. The pixel stage (`spriteanalysis.material_posterior`)
gives every opaque pixel soft weights over eight materials (paint, glass, chrome, trim, dark, lamp_white, lamp_warm,
lamp_cool) from its colour against the paint model, local contrast, texture and position, and relaxes them with a
bilateral mean-field pass in which each pixel's eight neighbours vote for their material, weighted by colour
similarity. The region stage groups the pixels by material and panel zone (`spriteanalysis.key_components`:
bonnet / roof / trunk / door left, door right / body / end zones, side glass), then evaluates every region from its
mean material weights, position along the body, size, fill, contrast and wheel closeness, scoring every part
hypothesis and keeping the winner's weight and the runner-up margin as its confidence. A large piece of another
material in a panel zone (a pickup bed, a two-tone flank) stays that panel; a small non-paint piece inside a panel is
evaluated as an ornament/vent. The lamp blobs of `find_lamps`, the tyres and the rims stay authoritative. The result's
`materials` / `material_confidence` give the pixel posterior and `with_regions=True` adds the evaluated region list.

`review` is the reader/agent entry point: it writes `sprite_review.json` (every region with its weight, confidence,
runner-up margin, material distribution, geometry and notes) and `sprite_review.md` (compact per-car tables), plus
`audit_<NNN>.png` (sprite | material posterior | part map) with `--render`.

`analyze(parts)` is the pixel-level paint and detail map: the sprite is drawn already lit (brighter on the roof, darker
in the shade, chrome/glass/lamps baked into the same pixels), so this separates the layers for the renderer — it
estimates the body paint from the largest chromaticity cluster in the body interior, marks a pixel as paint when its
chromaticity matches the paint and its brightness is a plausible shaded/brightened variant of it, keeps the small
paint details (a vent, a panel line) with a local high-pass luminance, and leaves every non-paint pixel (livery,
chrome, glass, lamps, tyres) as its own art.

    python3 tools/cars/carparts.py --atlases ... --cars assets/specs/cars/cars.json --out /tmp/carparts [--only 50]
    python3 tools/cars/carparts.py map --atlases ... --cars assets/specs/cars/cars.json --out /tmp/carmaps --only 70,12,37
    python3 tools/cars/carparts.py review --atlases ... --cars assets/specs/cars/cars.json --out /tmp/review [--render]

The audit PNG of any command paints every class/label in its own colour next to the sprite, so the segmentation can
be inspected instead of trusted.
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

import atlas
import spriteanalysis as sa
import spritescan
import vehicle_types


# ---- The per-pixel part labels ----
# Labels. 0 is body paint; -1 is background.
BODY = 0
HOOD = 1
ROOF = 2
TRUNK = 3
GLASS = 4
SIDE_GLASS = 5
DOOR_L = 6
DOOR_R = 7
LAMP_FRONT = 8
LAMP_REAR = 9
BUMPER_FRONT = 10
BUMPER_REAR = 11
GRILLE = 12
MIRROR = 13
DETAIL = 14
TRIM = 15
TYRE = 16
RIM = 17

NAMES = ("body", "hood", "roof", "trunk", "glass", "side_glass", "door_left", "door_right", "lamp_front",
         "lamp_rear", "bumper_front", "bumper_rear", "grille", "mirror", "detail", "trim", "tyre", "rim")

COLOURS = {
    BODY: (0.56, 0.20, 0.16), HOOD: (0.82, 0.30, 0.18), ROOF: (0.92, 0.72, 0.24), TRUNK: (0.72, 0.44, 0.20),
    GLASS: (0.16, 0.36, 0.88), SIDE_GLASS: (0.28, 0.58, 0.98), DOOR_L: (0.62, 0.26, 0.34),
    DOOR_R: (0.48, 0.22, 0.44), LAMP_FRONT: (1.0, 1.0, 0.72), LAMP_REAR: (0.95, 0.24, 0.20),
    BUMPER_FRONT: (0.72, 0.76, 0.82), BUMPER_REAR: (0.48, 0.52, 0.60), GRILLE: (0.12, 0.12, 0.14),
    MIRROR: (0.90, 0.40, 0.90), DETAIL: (0.98, 0.88, 0.28), TRIM: (0.34, 0.34, 0.38),
    TYRE: (0.03, 0.03, 0.04), RIM: (0.78, 0.80, 0.86),
}


# A detail candidate whose outline gradient is under this share of the panel's own paint contrast is a soft
# reflection of the paint, not an object drawn on it; an "ornament" whose brightest pixel does not beat the paint
# 2-3 px around it by this much is a shadow or a dark fitting, not a badge (turn 863).
DETAIL_DIFFUSE_GRADIENT = 0.25
DETAIL_ORNAMENT_PEAK = 0.0


def _dilate(values, times=1):
    out = values.copy()
    for _ in range(times):
        step = out.copy()
        step[1:] |= out[:-1]
        step[:-1] |= out[1:]
        step[:, 1:] |= out[:, :-1]
        step[:, :-1] |= out[:, 1:]
        out = step
    return out


def _components(mask):
    return spritescan.components(mask)


def _bbox(mask):
    ys, xs = np.nonzero(mask)
    if not len(ys):
        return None
    return int(xs.min()), int(ys.min()), int(xs.max()), int(ys.max())


def _span_rows(span):
    if not span:
        return None
    a, b = int(span[0]), int(span[1])
    return (a, b) if b >= a else (b, a)


def _row_band(rows, height):
    out = np.zeros(height, bool)
    for a, b in rows:
        if a is not None and b is not None:
            out[max(0, a):min(height - 1, b) + 1] = True
    return out


def _mean_colour(rgb, mask):
    if not mask.any():
        return [0.0, 0.0, 0.0]
    c = rgb[mask].mean(axis=0)
    return [round(float(v), 3) for v in c]


def analyse(parts, with_labels=False, with_regions=False):
    """Label every opaque pixel of `parts` with the car part it draws and return a JSON-safe summary.

    Turn 379: the labels come from a two-stage per-pixel analyser (tools/cars/spriteanalysis.py):

    1. `spriteanalysis.material_posterior` gives every pixel soft weights over the eight materials — paint, glass,
       chrome, trim, dark, lamp_white, lamp_warm, lamp_cool — from its colour against the paint model, local
       contrast, texture and position, then a bilateral mean-field relaxation lets the eight neighbours vote
       (weighted by colour similarity) so a dithered speckle joins the material around it while a real colour edge
       stays sharp. The unary posterior and the relaxed posterior are both kept (the latter drives the part map).
    2. The pixels are grouped: a key combines the material with its panel zone (bonnet / roof / trunk / door left,
       door right / body / front and rear end zones; the glass flank is the side glass) and `key_components` takes
       the connected pieces. A big piece of another material in a panel zone (a pickup bed, a two-tone flank) is
       still that panel. Each region is then evaluated: its mean material weights, position along the body, size,
       fill, contrast and wheel closeness score every part hypothesis (tyre, rim, lamp, bumper, grille, mirror,
       ornament/vent, panel, trim); the best hypothesis wins and the runner-up margin is kept as the region's
       confidence. The lamp recogniser (`find_lamps`), the tyres and the rims stay authoritative where they are
       sure (the builder's `lamps` list comes from the same blobs).

    The result carries the measured detail lists the builder reads (lamps, bumpers, grille, mirrors, details,
    doors, panels, classes); `with_regions=True` adds the evaluated region list for the review report."""
    rgb = np.clip(parts.rgb, 0.0, 1.0).astype(np.float32)
    mask = parts.mask & parts.body_mask
    height, width = mask.shape
    ys, xs = np.nonzero(mask)
    if not len(ys):
        empty = {"classes": {}, "details": [], "lamps": [], "body_px": 0}
        if with_labels:
            empty["labels"] = np.full(mask.shape, -1, np.int32)
        if with_regions:
            empty["regions"] = []
        return empty
    y_first, y_last = int(ys.min()), int(ys.max())
    x_first, x_last = int(xs.min()), int(xs.max())
    length = max(1, y_last - y_first + 1)
    body_width = max(1, x_last - x_first + 1)
    centre_x = (x_first + x_last) * 0.5
    body_px = int(mask.sum())
    columns = np.arange(width)[None, :]
    rows = np.arange(height)[:, None]
    row_half = np.ones(height, np.float32)
    row_left = np.full(height, x_first, np.int32)
    row_right = np.full(height, x_last, np.int32)
    for y in range(y_first, y_last + 1):
        rx = np.nonzero(mask[y])[0]
        if len(rx):
            row_left[y], row_right[y] = int(rx.min()), int(rx.max())
            row_half[y] = max(1.0, (row_right[y] - row_left[y] + 2) * 0.5)
    xnorm = np.clip((columns - centre_x) / row_half[:, None], -1.4, 1.4)
    absx = np.abs(xnorm)
    z = (rows - y_first) / float(max(1, length - 1))

    def z_frac(y):
        return float(np.clip((y - y_first) / float(max(1, length - 1)), 0.0, 1.0))

    def x_norm(x, y):
        return float(np.clip((x - centre_x) / max(1.0, float(row_half[int(y)])), -1.2, 1.2))

    def profile_of(comp, max_rows=10):
        ys_c = np.nonzero(comp.any(axis=1))[0]
        if not len(ys_c):
            return []
        ya, yb = int(ys_c.min()), int(ys_c.max())
        n = yb - ya + 1
        if n <= max_rows:
            picked = list(range(ya, yb + 1))
        else:
            picked = sorted(set(int(round(ya + (yb - ya) * i / (max_rows - 1))) for i in range(max_rows)))
        out = []
        for y in picked:
            xs_c = np.nonzero(comp[y])[0]
            if len(xs_c):
                out.append([round(z_frac(y), 3), round(x_norm(int(xs_c.min()), y), 3),
                            round(x_norm(int(xs_c.max()), y), 3)])
        return out

    def panel_record(panel_mask):
        bb = _bbox(panel_mask)
        if bb is None:
            return None
        bx0, by0, bx1, by1 = bb
        widths = []
        for y in range(by0, by1 + 1):
            r = np.nonzero(panel_mask[y])[0]
            if len(r):
                widths.append((r.max() - r.min() + 1) / float(body_width))
        return {
            "z0": round(z_frac(by0), 3),
            "z1": round(z_frac(by1), 3),
            "x": round(x_norm((bx0 + bx1) * 0.5, (by0 + by1) * 0.5), 3),
            "width": round(float(np.mean(widths)), 3) if widths else 0.0,
            "width_max": round(float(max(widths)), 3) if widths else 0.0,
            "area": int(panel_mask.sum()),
        }

    # ---- 1. the per-pixel material posterior (soft weights + neighbour relaxation) ----
    materials = sa.material_posterior(parts)
    probs = materials["probs"]
    mat_labels = materials["labels"]
    mat_conf = materials["confidence"]
    mat_names = materials["names"]

    # ---- the panel / glass zones (where along the body a piece sits) ----
    cut = spritescan.sections(parts) or {}
    bands = {s["name"]: (int(s["row0"]), int(s["row1"])) for s in cut.get("sections", [])}
    nose, ws_band, roof_band, rw_band, tail = (bands.get(k) for k in
                                               ("nose", "windscreen", "roof", "rear_window", "tail"))
    cabin = parts.cabin or {}
    canopy = bool(cabin.get("canopy"))

    def rmask(band):
        out = np.zeros(height, bool)
        if band:
            out[max(0, int(band[0])):min(height - 1, int(band[1])) + 1] = True
        return out

    nose_r, ws_r, roof_r, rw_r, tail_r = (rmask(b) for b in (nose, ws_band, roof_band, rw_band, tail))
    cabin_r = ws_r | roof_r | rw_r

    # wheel closeness: the ellipse around each measured wheel (soft, 1 inside, 0 by 1.55 radii)
    def _ramp(value, lo, hi):
        return np.clip((value - lo) / max(hi - lo, 1e-6), 0.0, 1.0)

    wheel_soft = np.zeros((height, width), np.float32)
    for wheel in parts.wheels:
        ex = (columns - wheel["x"]) / max(1.0, wheel["rx"] * 1.3)
        ey = (rows - wheel["y"]) / max(1.0, wheel["ry"] * 1.3)
        d = np.sqrt(ex * ex + ey * ey)
        wheel_soft = np.maximum(wheel_soft, 1.0 - _ramp(d, 0.85, 1.55))

    # panel zone of a paint (or other) pixel
    zone = np.full((height, width), BODY, np.int32)
    # The bonnet and the boot lid only: the outer fifth of the nose/tail rows is the fender (a side lamp, a vent,
    # an ornament draws there), which stays BODY rather than being labelled part of the lid.
    lid_zone = absx <= 0.58
    if nose_r.any():
        zone[nose_r[:, None] & mask & lid_zone] = HOOD
    if tail_r.any():
        zone[tail_r[:, None] & mask & lid_zone] = TRUNK
    if roof_r.any():
        rr = roof_r[:, None] & mask
        central = absx <= 0.50
        zone[rr & central] = ROOF
        zone[rr & ~central & (columns < centre_x)] = DOOR_L
        zone[rr & ~central & (columns >= centre_x)] = DOOR_R
    for band in (ws_band, rw_band):
        if band:
            br = rmask(band)[:, None] & mask
            flank = absx > 0.42
            zone[br & flank & (columns < centre_x)] = DOOR_L
            zone[br & flank & (columns >= centre_x)] = DOOR_R
    gside = roof_r[:, None] & (absx > 0.35) & (not canopy)
    depth_bump = max(3, int(round(0.11 * length)))
    front_bump_r = (rows <= y_first + depth_bump - 1) & np.ones((1, width), bool)
    rear_bump_r = (rows >= y_last - depth_bump + 1) & np.ones((1, width), bool)
    zone_all = zone.copy()
    zone_all[front_bump_r & mask] = 90
    zone_all[rear_bump_r & mask] = 91

    # ---- 2. group the pixels: material x zone, connected pieces ----
    keys = mat_labels * 100 + zone_all + 1
    keys[mat_labels == 1] = 101 + gside[mat_labels == 1].astype(np.int32)
    keys[~mask] = 0
    region_labels, region_count = sa.key_components(keys)

    ids = region_labels[mask].astype(np.int32)
    py = ys.astype(np.int32)
    px = xs.astype(np.int32)
    order = np.argsort(ids, kind="stable")
    ids = ids[order]
    py = py[order]
    px = px[order]
    starts = np.searchsorted(ids, np.arange(1, region_count + 1))
    ends = np.searchsorted(ids, np.arange(1, region_count + 1), side="right")

    lamp_end = 0.20
    front_lamp = (z < lamp_end) & mask
    rear_lamp = (z > 1.0 - lamp_end) & mask
    nose_zone = (z <= 0.09) & mask
    centre_zone = absx <= 0.50
    ws_near = rmask((max(y_first, ws_band[0] - 3), min(y_last, ws_band[1] + 3))) if ws_band else np.zeros(height, bool)
    outline = (spritescan.distance_inside(parts.mask) <= 1.01) & mask
    pal = parts.palette
    contrast = pal.contrast
    lum_rel = pal.lum / max(0.05, float(pal.paint_lum))

    regions = []
    for index in range(region_count):
        a, b = int(starts[index]), int(ends[index])
        if b <= a:
            continue
        rr, cc = py[a:b], px[a:b]
        sub = np.zeros(mask.shape, bool)
        sub[rr, cc] = True
        area = int(b - a)
        x0, x1, y0, y1 = int(cc.min()), int(cc.max()), int(rr.min()), int(rr.max())
        wpx, hpx = x1 - x0 + 1, y1 - y0 + 1
        cx, cy = float(cc.mean()), float(rr.mean())
        mat_here = int(mat_labels[rr[0], cc[0]])
        if mat_here == 0:
            cand = int(zone[rr[0], cc[0]])
        elif mat_here == 1:
            cand = SIDE_GLASS if bool(gside[rr[0], cc[0]]) else GLASS
        else:
            cand = None

        def frac(field):
            return float(field[rr, cc].mean())

        mat_vec = probs[rr, cc].mean(axis=0)
        regions.append({
            "id": len(regions) + 1, "mat": mat_here, "cand": cand, "zone": int(zone[rr[0], cc[0]]),
            "area": area, "bbox": (x0, y0, x1, y1), "w_px": wpx, "h_px": hpx,
            "fill": area / float(max(1, wpx * hpx)),
            "cx": cx, "cy": cy, "z": (cy - y_first) / float(length), "x": x_norm(cx, cy),
            "w_frac": wpx / float(body_width), "h_frac": hpx / float(length),
            "area_frac": area / float(body_px), "mat_vec": mat_vec,
            "colour": [round(float(v), 3) for v in rgb[rr, cc].mean(axis=0)],
            "contrast": float(contrast[rr, cc].mean()), "contrast_max": float(contrast[rr, cc].max()),
            "lum_rel": float(lum_rel[rr, cc].mean()),
            "edge_frac": frac(outline), "wheel_frac": float((wheel_soft[rr, cc] > 0.4).mean()),
            "front_bump": frac(front_bump_r), "rear_bump": frac(rear_bump_r),
            "front_lamp": frac(front_lamp), "rear_lamp": frac(rear_lamp),
            "nose_frac": frac(nose_zone), "centre_frac": frac(centre_zone),
            "in_nose_band": frac(nose_r[:, None] & np.ones((1, width), bool)),
            "in_roof_band": frac(roof_r[:, None] & np.ones((1, width), bool)),
            "in_tail_band": frac(tail_r[:, None] & np.ones((1, width), bool)),
            "in_cabin": frac(cabin_r[:, None] & np.ones((1, width), bool)),
            "ws_side": frac(ws_near[:, None] & (absx > 0.70)),
            "overlap_lamp": frac(parts.lamp_mask), "overlap_tyre": frac(parts.tyre_mask),
            "sub": sub,
        })

    def M(reg, name):
        return float(reg["mat_vec"][mat_names.index(name)])

    def classify_region(reg):
        scores = {}
        smaller = reg["area_frac"]
        compact = (smaller <= 0.030 and reg["w_frac"] <= 0.42 and reg["h_frac"] <= 0.16
                   and reg["fill"] >= 0.30 and reg["w_px"] <= 3.0 * reg["h_px"])
        lamp_m = M(reg, "lamp_white") + M(reg, "lamp_warm") + M(reg, "lamp_cool")
        nonpaint = M(reg, "trim") + M(reg, "chrome") + M(reg, "dark")
        if reg["mat"] == 0:
            scores[reg["cand"]] = 0.60 + 0.40 * M(reg, "paint")
        elif reg["mat"] == 1:
            scores[reg["cand"]] = 0.60 + 0.40 * M(reg, "glass")
        else:
            tyreshape = (smaller <= 0.05 and reg["w_frac"] <= 0.25 and reg["h_frac"] <= 0.16
                         and reg["edge_frac"] < 0.6)
            tyre_ok = tyreshape and reg["wheel_frac"] >= 0.35
            scores[TYRE] = (M(reg, "dark") * (0.35 + 0.9 * reg["wheel_frac"]) * (1.0 if tyre_ok else 0.12)
                            * (1.0 - 0.9 * reg["edge_frac"]) * 1.3)
            rim_ok = smaller <= 0.02 and reg["wheel_frac"] >= 0.5 and reg["edge_frac"] < 0.6
            scores[RIM] = ((M(reg, "chrome") + 0.5 * M(reg, "trim")) * (0.2 + 0.9 * reg["wheel_frac"])
                           * (1 - 0.5 * M(reg, "dark")) * (1.0 if rim_ok else 0.1))
            lamp_shape = 1.0 if compact else 0.15
            if reg["overlap_lamp"] > 0.4 and compact:
                lamp_shape *= 2.0
            contrast_term = 0.4 + 0.6 * min(1.0, reg["contrast_max"] / 0.35)
            scores[LAMP_FRONT] = lamp_m * reg["front_lamp"] * lamp_shape * contrast_term
            scores[LAMP_REAR] = lamp_m * reg["rear_lamp"] * lamp_shape * contrast_term
            if reg["overlap_lamp"] > 0.4 and compact:
                if reg["z"] >= 0.5:
                    scores[LAMP_REAR] = max(scores.get(LAMP_REAR, 0.0), 1.5)
                else:
                    scores[LAMP_FRONT] = max(scores.get(LAMP_FRONT, 0.0), 1.5)
            nonpaint_w = nonpaint * (1.0 - 0.7 * min(1.0, lamp_m))
            wide = _ramp(reg["w_frac"], 0.10, 0.30)
            short = 1.0 if reg["h_frac"] <= 0.16 else max(0.2, 0.16 / max(reg["h_frac"], 1e-3))
            scores[BUMPER_FRONT] = nonpaint_w * reg["front_bump"] * wide * short * 1.1
            scores[BUMPER_REAR] = nonpaint_w * reg["rear_bump"] * wide * short * 1.1
            gr_mat = 0.55 * M(reg, "dark") + 0.45 * M(reg, "trim") + 0.25 * M(reg, "chrome")
            gr_h = 1.0 if reg["h_frac"] <= 0.10 else max(0.2, 0.10 / max(reg["h_frac"], 1e-3))
            scores[GRILLE] = (gr_mat * reg["nose_frac"] * reg["centre_frac"]
                              * _ramp(reg["w_frac"], 0.04, 0.15) * gr_h * 1.5)
            small_mirror = 1.0 if (smaller <= 0.02 and reg["w_frac"] <= 0.18 and reg["h_frac"] <= 0.08) else 0.05
            scores[MIRROR] = nonpaint_w * reg["ws_side"] * small_mirror * 1.2
            surface = min(1.0, reg["in_nose_band"] + reg["in_roof_band"] + reg["in_tail_band"])
            small_detail = 1.0 if (0.0002 <= smaller <= 0.04 and reg["w_frac"] <= 0.55 and reg["h_frac"] <= 0.22) else 0.0
            bright = (M(reg, "chrome") + lamp_m) * (0.4 + 0.6 * min(1.0, reg["contrast"] / 0.25))
            vent = (M(reg, "dark") + 0.5 * M(reg, "trim")) * (1.0 if reg["w_px"] >= 1.25 * reg["h_px"] else 0.15)
            scores[DETAIL] = (surface * small_detail * (bright + 0.55 * vent)
                              * (1.0 - 0.7 * M(reg, "paint")) * 1.2)
            scores[DETAIL] += small_detail * max(0.0, lamp_m * (1.0 - reg["front_lamp"] - reg["rear_lamp"]))
            big = _ramp(smaller, 0.02, 0.06)
            if big > 0 and reg["zone"] in (HOOD, ROOF, TRUNK, DOOR_L, DOOR_R, BODY):
                scores[reg["zone"]] = max(scores.get(reg["zone"], 0.0), nonpaint_w * big * 1.05)
            scores[TRIM] = nonpaint_w * 0.30
            scores[BODY] = M(reg, "paint") * 0.30
        ordered = sorted(scores.items(), key=lambda kv: -kv[1])
        best, best_score = ordered[0]
        second = ordered[1][1] if len(ordered) > 1 else 0.0
        total = sum(max(0.0, value) for _key, value in ordered) or 1.0
        return best, round(float(min(1.0, max(0.0, best_score))), 3), round(float(max(0.0, best_score) / total), 3), \
            round(float(best_score - second), 3), [(NAMES[k], round(float(v), 3)) for k, v in ordered[:3]]

    part_label = np.full((height, width), -1, np.int32)
    weight_map = np.zeros((height, width), np.float32)
    conf_map = np.zeros((height, width), np.float32)
    margin_map = np.zeros((height, width), np.float32)
    for reg in regions:
        best, weight, conf, margin, alts = classify_region(reg)
        reg["part"], reg["weight"], reg["conf"], reg["margin"] = best, weight, conf, margin
        reg["alts"] = alts
        sub = reg.pop("sub")
        part_label[sub] = best
        weight_map[sub] = weight
        conf_map[sub] = conf
        margin_map[sub] = margin
    part_label[~mask] = -1

    # ---- 3. the recognisers the builder already trusts stay authoritative ----
    # lamps from find_lamps (split at valleys, colour-classified) — the same blobs the `lamps` list is built from
    lamps = []
    lamp_labels, lamp_count = sa.key_components(np.where(parts.lamp_mask & mask, 1, 0))
    for i in range(1, lamp_count + 1):
        comp = lamp_labels == i
        bb = _bbox(comp)
        if bb is None:
            continue
        bx0, by0, bx1, by1 = bb
        cy = (by0 + by1) * 0.5
        front = cy - y_first < (y_last - cy)
        typ = LAMP_FRONT if front else LAMP_REAR
        part_label[comp] = typ
        weight_map[comp] = 1.0
        conf_map[comp] = 1.0
        margin_map[comp] = 1.0
        cw_px, ch_px = bx1 - bx0 + 1, by1 - by0 + 1
        fill = float(comp.sum()) / float(max(1, cw_px * ch_px))
        if fill >= 0.70 and abs(cw_px - ch_px) <= 0.30 * max(cw_px, ch_px):
            shape = "round"
        elif cw_px >= 2.2 * ch_px:
            shape = "bar"
        else:
            shape = "rect"
        colour = _mean_colour(rgb, comp)
        lamps.append({
            "front": bool(front), "x": round(x_norm((bx0 + bx1) * 0.5, cy), 3), "z": round(z_frac(cy), 3),
            "w": round(cw_px / float(body_width), 3), "h": round(ch_px / float(length), 3),
            "area": int(comp.sum()), "shape": shape, "fill": round(fill, 3),
            "kind": ("red" if colour[0] - colour[2] > 0.20 and colour[1] < 0.62 * colour[0]
                     else "amber" if colour[0] - colour[2] > 0.08 and colour[1] > colour[2] else "white"),
            "colour": colour, "profile": profile_of(comp),
        })
    lamps.sort(key=lambda item: (-item["front"], -item["area"]))

    tyre_px = parts.tyre_mask & mask
    part_label[tyre_px] = TYRE
    weight_map[tyre_px] = 1.0
    conf_map[tyre_px] = 1.0
    margin_map[tyre_px] = 1.0
    for wheel in parts.wheels:
        box = ((np.abs(columns - wheel["x"]) <= wheel["rx"])
               & (np.abs(rows - wheel["y"]) <= wheel["ry"]) & mask)
        rim = box & (part_label != TYRE) & (part_label != LAMP_FRONT) & (part_label != LAMP_REAR) & \
            (parts.bright_mask | (pal.lum > pal.paint_lum * 1.25))
        part_label[rim] = RIM
        weight_map[rim] = 1.0
        conf_map[rim] = 1.0
        margin_map[rim] = 1.0

    # ---- 4. clean up: absorb singleton speckles into the majority neighbour ----
    def merge_tiny(keep):
        labels_now, n_now = sa.key_components(np.where(mask, part_label + 1, 0))
        min_area = max(3, int(round(0.0012 * body_px)))
        changed = False
        for i in range(1, n_now + 1):
            if int((labels_now == i).sum()) >= min_area:
                continue
            comp = labels_now == i
            this = int(part_label[comp][0])
            if this in keep:
                continue
            votes = {}
            for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                nb = _shift(part_label, dy, dx)
                for value in nb[comp]:
                    if value >= 0 and value != this:
                        votes[int(value)] = votes.get(int(value), 0) + 1
            if votes:
                part_label[comp] = max(votes.items(), key=lambda kv: kv[1])[0]
                changed = True
        return changed

    def _shift(values, dy, dx):
        out = np.full_like(values, -1)
        h, w = values.shape
        ys0, ys1 = max(0, dy), min(h, h + dy)
        xs0, xs1 = max(0, dx), min(w, w + dx)
        yd0, yd1 = max(0, -dy), min(h, h - dy)
        xd0, xd1 = max(0, -dx), min(w, w - dx)
        if ys1 > ys0 and xs1 > xs0:
            out[ys0:ys1, xs0:xs1] = values[yd0:yd1, xd0:xd1]
        return out

    for _ in range(3):
        if not merge_tiny({LAMP_FRONT, LAMP_REAR, TYRE, RIM, DETAIL}):
            break

    # ---- 5. the end rows are the bumpers whatever the paint (the dark outline the sprite draws all round) ----
    reserved_bumper = (part_label == LAMP_FRONT) | (part_label == LAMP_REAR) | (part_label == TYRE) | \
                      (part_label == RIM) | (part_label == GLASS) | (part_label == SIDE_GLASS)
    outer_front = mask & (rows <= y_first + 1) & ~reserved_bumper
    outer_rear = mask & (rows >= y_last - 1) & ~reserved_bumper
    part_label[outer_front] = BUMPER_FRONT
    part_label[outer_rear] = BUMPER_REAR

    # ---- 6. details: the small non-paint pieces on the top surfaces, evaluated from their own shape ----
    details = []
    detail_labels, detail_count = sa.key_components(np.where(part_label == DETAIL, 1, 0))

    def panel_of(y):
        yi = max(0, min(height - 1, int(round(y))))
        if nose and nose[0] <= yi <= nose[1]:
            return "hood"
        if roof_band and roof_band[0] <= yi <= roof_band[1]:
            return "roof"
        if tail and tail[0] <= yi <= tail[1]:
            return "trunk"
        return "body"

    # the art is lit paint: a soft highlight on a bonnet/roof/boot is the panel, not a plate stuck on it. The
    # luminance gradient on a blob's outline is compared against the panel's own paint contrast (p92 - median),
    # and an "ornament" whose brightest pixel is not brighter than the paint 2-3 px out is a shadow or a dark
    # fitting, not a badge.
    detail_lum = spritescan.luminance(rgb)
    grad_y, grad_x = np.gradient(detail_lum)
    detail_grad = np.hypot(grad_x, grad_y)
    paint_lum = detail_lum[parts.paint_mask] if parts.paint_mask.any() else detail_lum[mask]
    paint_span = max(0.04, float(np.percentile(paint_lum, 92)) - float(np.median(paint_lum)))

    detail_candidates = []
    for i in range(1, detail_count + 1):
        comp = detail_labels == i
        bb = _bbox(comp)
        if bb is None:
            continue
        bx0, by0, bx1, by1 = bb
        cw, ch = bx1 - bx0 + 1, by1 - by0 + 1
        area = int(comp.sum())
        cxx, cyy = (bx0 + bx1) * 0.5, (by0 + by1) * 0.5
        mvec = probs[comp].mean(axis=0)
        bright_m = float(mvec[mat_names.index("chrome")] + mvec[mat_names.index("lamp_white")]
                         + mvec[mat_names.index("lamp_warm")] + mvec[mat_names.index("lamp_cool")])
        dark_m = float(mvec[mat_names.index("dark")] + mvec[mat_names.index("trim")])
        kind = "ornament" if bright_m >= dark_m else "vent"
        material = "chrome" if bright_m >= 0.35 and bright_m >= dark_m else "trim"
        # a thin long line (a seam/pinstripe) is not a detail object; a vent is wider than tall
        if area < max(2, int(0.0003 * body_px)) or area > max(12, int(0.040 * body_px)):
            continue
        if cw > body_width * 0.55 or ch > length * 0.22:
            continue
        if kind == "vent" and cw < ch * 1.25:
            continue
        if kind == "ornament" and cw > ch * 6.0 and ch <= 2:
            continue
        outline = _dilate(comp) & ~comp
        outline_grad = float(detail_grad[outline].mean()) if outline.any() else 0.0
        if outline_grad < DETAIL_DIFFUSE_GRADIENT * paint_span:
            continue
        surround = _dilate(comp, 3) & ~_dilate(comp)
        if kind == "ornament" and surround.any() and \
                float(detail_lum[comp].max()) <= float(np.median(detail_lum[surround])) + DETAIL_ORNAMENT_PEAK:
            continue
        detail_candidates.append((area, comp, kind, material, {
            "kind": kind, "panel": panel_of(cyy), "x": round(x_norm(cxx, cyy), 3), "z": round(z_frac(cyy), 3),
            "w": round(cw / float(body_width), 3), "h": round(ch / float(length), 3), "area": area,
            "material": material, "colour": _mean_colour(rgb, comp), "profile": profile_of(comp),
        }))
    accepted_mask = np.zeros(mask.shape, bool)
    for kind in ("ornament", "vent"):
        pool = sorted([item for item in detail_candidates if item[2] == kind], key=lambda item: -item[0])
        for _area, comp, _kind, _material, rec in pool[:5]:
            accepted_mask |= comp
            details.append(rec)
    # a rejected detail is just part of the panel it lies on (the pickup bed's ribs are the bed, not vents)
    rejected = (part_label == DETAIL) & ~accepted_mask
    if rejected.any():
        for y, x in zip(*np.nonzero(rejected)):
            panel = panel_of(y)
            replacement = {"hood": HOOD, "roof": ROOF, "trunk": TRUNK, "body": BODY}[panel]
            part_label[y, x] = replacement

    # ---- 7. the summaries the builder reads ----
    classes = {}
    for value, name in enumerate(NAMES):
        count = int((part_label == value).sum())
        if count:
            classes[name] = count

    bumper_metrics = {}
    for front, name, typ in ((True, "front", BUMPER_FRONT), (False, "rear", BUMPER_REAR)):
        chosen = part_label == typ
        bb = _bbox(chosen)
        if bb is None:
            bumper_metrics[name] = {"present": False, "rows": None, "width": 0.0, "height": 0.0,
                                    "area": 0, "material": "trim"}
            continue
        bx0, by0, bx1, by1 = bb
        chrome_share = float(probs[chosen, mat_names.index("chrome")].mean()) if chosen.any() else 0.0
        bumper_metrics[name] = {
            "present": True, "rows": [int(by0), int(by1)],
            "width": round((bx1 - bx0 + 1) / float(body_width), 3),
            "height": round((by1 - by0 + 1) / float(length), 3),
            "area": int(chosen.sum()),
            "material": "chrome" if chrome_share > 0.35 else "trim",
        }

    def material_name_of(region_mask):
        mvec = probs[region_mask].mean(axis=0)
        return mat_names[int(np.argmax(mvec))], float(mvec[int(np.argmax(mvec))])

    grille = part_label == GRILLE
    grille_record = None
    if grille.any():
        grille_record = panel_record(grille)
        grille_record["material"] = "chrome" if float(probs[grille, mat_names.index("chrome")].mean()) > 0.35 else "trim"
        grille_record["profile"] = profile_of(grille)
    mirror_mask = part_label == MIRROR
    mirrors = (dict(panel_record(mirror_mask), profile=profile_of(mirror_mask)) if mirror_mask.any() else None)

    # ---- 8. the evaluated region list (for the review report / agent) ----
    region_list = []
    if with_regions:
        final_labels, final_count = sa.key_components(np.where(mask, part_label + 1, 0))
        fids = final_labels[mask].astype(np.int32)
        fy = ys.astype(np.int32)
        fx = xs.astype(np.int32)
        order_f = np.argsort(fids, kind="stable")
        fids = fids[order_f]
        fy = fy[order_f]
        fx = fx[order_f]
        fstarts = np.searchsorted(fids, np.arange(1, final_count + 1))
        fends = np.searchsorted(fids, np.arange(1, final_count + 1), side="right")
        for index in range(final_count):
            a, b = int(fstarts[index]), int(fends[index])
            if b <= a:
                continue
            rr, cc = fy[a:b], fx[a:b]
            area = int(b - a)
            value = int(part_label[rr[0], cc[0]])
            if value < 0:
                continue
            x0, x1, y0, y1 = int(cc.min()), int(cc.max()), int(rr.min()), int(rr.max())
            wpx, hpx = x1 - x0 + 1, y1 - y0 + 1
            cx, cy = float(cc.mean()), float(rr.mean())
            mvec = probs[rr, cc].mean(axis=0)
            mat_order = np.argsort(-mvec)
            detail_name = None
            if value == GLASS:
                if canopy and roof_band and roof_band[0] <= cy <= roof_band[1]:
                    detail_name = "canopy"
                elif ws_band and ws_band[0] - 2 <= cy <= ws_band[1] + 2:
                    detail_name = "windscreen"
                elif rw_band and rw_band[0] - 2 <= cy <= rw_band[1] + 2:
                    detail_name = "rear_window"
                elif roof_band and cy < roof_band[0]:
                    detail_name = "windscreen"
                else:
                    detail_name = "rear_window"
            elif value == SIDE_GLASS:
                detail_name = "side"
            in_ellipse = wheel_soft[rr, cc] > 0.4
            rec = {
                "part": NAMES[value], "detail": detail_name,
                "area": area, "area_frac": round(area / float(body_px), 4),
                "z0": round(z_frac(y0), 3), "z1": round(z_frac(y1), 3), "z": round(z_frac(cy), 3),
                "x": round(x_norm(cx, cy), 3), "w": round(wpx / float(body_width), 3),
                "h": round(hpx / float(length), 3), "fill": round(area / float(max(1, wpx * hpx)), 3),
                "weight": round(float(weight_map[rr, cc].mean()), 3),
                "conf": round(float(conf_map[rr, cc].mean()), 3),
                "margin": round(float(margin_map[rr, cc].mean()), 3),
                "material": mat_names[int(mat_order[0])],
                "materials": {mat_names[int(k)]: round(float(mvec[int(k)]), 3)
                              for k in mat_order[:3] if float(mvec[int(k)]) >= 0.08},
                "colour": [round(float(v), 3) for v in rgb[rr, cc].mean(axis=0)],
                "contrast": round(float(contrast[rr, cc].mean()), 3),
                "wheel": round(float(in_ellipse.mean()), 3),
                "edge": round(float(outline[rr, cc].mean()), 3),
            }
            region_list.append(rec)

    result = {
        "layout": cut.get("layout", "plain"),
        "body_px": body_px,
        "art_px": [int(width), int(height)],
        "classes": classes,
        "panels": {
            "hood": panel_record(part_label == HOOD),
            "roof": panel_record(part_label == ROOF),
            "trunk": panel_record(part_label == TRUNK),
            "glass": panel_record(part_label == GLASS),
            "side_glass": panel_record(part_label == SIDE_GLASS),
        },
        "bumpers": bumper_metrics,
        "grille": grille_record,
        "mirrors": mirrors,
        "lamps": lamps,
        "details": details,
        "doors": {
            "left_px": int((part_label == DOOR_L).sum()),
            "right_px": int((part_label == DOOR_R).sum()),
            "rows": [int(min(np.nonzero((part_label == DOOR_L) | (part_label == DOOR_R))[0])),
                     int(max(np.nonzero((part_label == DOOR_L) | (part_label == DOOR_R))[0]))]
            if ((part_label == DOOR_L) | (part_label == DOOR_R)).any() else None,
        },
        "materials": {name: int((mat_labels == i).sum()) for i, name in enumerate(mat_names)
                      if int((mat_labels == i).sum())},
        "material_confidence": round(float(mat_conf[mask].mean()), 3) if body_px else 0.0,
    }
    if with_regions:
        result["regions"] = region_list
    if with_labels:
        result["labels"] = part_label
    return result


def debug_image(parts, result, labels, scale=4):
    height, width = parts.mask.shape
    sprite = Image.fromarray((np.clip(parts.rgb, 0, 1) * 255).astype(np.uint8))
    sprite.putalpha(Image.fromarray((parts.mask * 255).astype(np.uint8)))
    out = np.zeros((height, width, 3), np.float32) + 0.08
    for value, colour in COLOURS.items():
        out[labels == value] = colour
    out[~parts.mask] = 0.03
    panels = [("sprite", sprite), ("parts", Image.fromarray((np.clip(out, 0, 1) * 255).astype(np.uint8)))]
    canvas = Image.new("RGB", (len(panels) * (width * scale + 6), height * scale + 16), (22, 22, 26))
    draw = ImageDraw.Draw(canvas)
    for i, (name, image) in enumerate(panels):
        big = image.resize((width * scale, height * scale), Image.NEAREST)
        x = i * (width * scale + 6)
        if big.mode == "RGBA":
            canvas.paste(big, (x, 14), big)
        else:
            canvas.paste(big, (x, 14))
        draw.text((x + 1, 2), name, fill=(240, 240, 240))
    return canvas

# ---- The pixel-level paint / detail map ----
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


def extract_paint_layers(parts):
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
    parts_result = analyse(parts, with_labels=True)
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


def map_debug_image(parts, result, scale=4):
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
    for value, colour in COLOURS.items():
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

def main_parts(argv=None):
    parser = argparse.ArgumentParser(prog="carparts.py", description="Per-pixel part map of a car sprite.")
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
            continue
        art, _w, _h = atlas.art_box(sprite)
        parts = spritescan.SpriteParts(art, info, trust_art=vehicle_types.shape_trusts_art(number))
        result = analyse(parts, with_labels=True)
        labels = result.pop("labels")
        debug_image(parts, result, labels, args.scale).save(os.path.join(args.out, "parts_%03d.png" % number))
        report[number] = result
        print("%3d %-9s parts %2d lamps %d details %d" % (
            number, result.get("layout"), len(result.get("classes", {})), len(result.get("lamps", [])),
            len(result.get("details", []))))
    with open(os.path.join(args.out, "parts.json"), "w", encoding="utf-8") as handle:
        json.dump(report, handle, indent=1)
    print("%d cars analysed" % len(report))


def main_map(argv=None):
    parser = argparse.ArgumentParser(prog="carparts.py map", description="Pixel-level paint and detail map of a car sprite.")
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
            continue
        art, _w, _h = atlas.art_box(sprite)
        parts = spritescan.SpriteParts(art, info, trust_art=vehicle_types.shape_trusts_art(number))
        result = extract_paint_layers(parts)
        map_debug_image(parts, result, args.scale).save(os.path.join(args.out, "map_%03d.png" % number))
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


MATERIAL_COLOURS = {
    "paint": (0.72, 0.25, 0.18), "glass": (0.16, 0.38, 0.88), "chrome": (0.92, 0.92, 0.96),
    "trim": (0.55, 0.55, 0.58), "dark": (0.08, 0.08, 0.10),
    "lamp_white": (1.0, 0.95, 0.55), "lamp_warm": (1.0, 0.75, 0.10), "lamp_cool": (0.25, 0.85, 1.0),
}


def _review_notes(number, result):
    """Short flags a reader (or an agent) should look at first on this car."""
    notes = []
    body_px = max(1, int(result.get("body_px", 1)))
    classes = result.get("classes", {})
    mats = result.get("materials", {})
    glass_px = classes.get("glass", 0) + classes.get("side_glass", 0)
    lamp_mat = mats.get("lamp_white", 0) + mats.get("lamp_warm", 0) + mats.get("lamp_cool", 0)
    lamps = result.get("lamps") or []
    if glass_px == 0:
        notes.append("no_glass")
    elif glass_px < 0.004 * body_px:
        notes.append("small_glass(%.1f%%)" % (100.0 * glass_px / body_px))
    elif glass_px > 0.20 * body_px:
        notes.append("large_glass(%.1f%%)" % (100.0 * glass_px / body_px))
    regions = result.get("regions") or []
    if len(regions) > 45:
        notes.append("fragmented(%d regions)" % len(regions))
    weak = [r for r in regions if r.get("conf", 1.0) < 0.35 and r.get("area_frac", 0.0) >= 0.008]
    if weak:
        big_weak = sorted(weak, key=lambda r: -r["area_frac"])[:3]
        notes.append("weak_regions:" + ",".join("%s(%.2f,%.0fpx)" % (r["part"], r["conf"], r["area"])
                                                for r in big_weak))
    if lamp_mat >= max(12, int(0.0015 * body_px)) and not lamps:
        notes.append("lamp_material_without_lamp_blob(%dpx)" % lamp_mat)
    for end in ("front", "rear"):
        if not (result.get("bumpers", {}).get(end) or {}).get("present"):
            notes.append("no_%s_bumper" % end)
    if not (result.get("panels", {}).get("roof") or {}).get("area"):
        notes.append("no_roof_panel")
    trim_px = classes.get("trim", 0)
    if trim_px > 0.12 * body_px:
        notes.append("trim_heavy(%.1f%%)" % (100.0 * trim_px / body_px))
    if result.get("material_confidence", 1.0) < 0.55:
        notes.append("low_pixel_conf(%.2f)" % result.get("material_confidence", 0.0))
    return notes


def _review_image(parts, result, labels, scale=4, materials=None):
    """Sprite | relaxed material map | part map — for looking at the segmentation instead of trusting it."""
    rgb = np.clip(parts.rgb, 0.0, 1.0) * 255.0
    sprite = Image.fromarray(rgb.astype(np.uint8))
    sprite.putalpha(Image.fromarray((parts.mask * 255).astype(np.uint8)))
    mats = materials if materials is not None else sa.material_posterior(parts)
    height, width = parts.mask.shape
    matimg = np.zeros((height, width, 3), np.float32) + 0.03
    for i, name in enumerate(mats["names"]):
        matimg[(mats["labels"] == i) & parts.mask] = MATERIAL_COLOURS[name]
    partimg = np.zeros((height, width, 3), np.float32) + 0.03
    for value, colour in COLOURS.items():
        partimg[labels == value] = colour
    canvas = Image.new("RGB", (width * scale * 3 + 16, height * scale + 16), (22, 22, 26))
    draw = ImageDraw.Draw(canvas)
    for i, (name, image) in enumerate((("sprite", sprite), ("materials", Image.fromarray(
            (np.clip(matimg, 0, 1) * 255).astype(np.uint8))), ("parts", Image.fromarray(
            (np.clip(partimg, 0, 1) * 255).astype(np.uint8))))):
        big = image.resize((width * scale, height * scale), Image.NEAREST)
        x = i * (width * scale + 8)
        if big.mode == "RGBA":
            canvas.paste(big, (x, 14), big)
        else:
            canvas.paste(big, (x, 14))
        draw.text((x + 1, 2), name, fill=(240, 240, 240))
    return canvas


def main_review(argv=None):
    """Writes the per-car analysis report for a reader / agent: `sprite_review.json` (every region, weight and
    alternative) and `sprite_review.md` (compact tables), optionally with the audit PNGs."""
    parser = argparse.ArgumentParser(prog="carparts.py review",
                                     description="Sprite analysis report: per-pixel materials + region evaluation.")
    parser.add_argument("--atlases", required=True)
    parser.add_argument("--cars", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--only", default="")
    parser.add_argument("--render", action="store_true", help="also write audit_<NNN>.png (sprite | materials | parts)")
    parser.add_argument("--scale", type=int, default=4)
    args = parser.parse_args(argv)
    os.makedirs(args.out, exist_ok=True)

    table = {int(car["car"]): car for car in json.load(open(args.cars, encoding="utf-8"))["cars"]}
    sprites = atlas.load_atlas(args.atlases)
    wanted = {int(v) for v in args.only.split(",") if v.strip()} if args.only else None
    report = {}
    md = ["# Car sprite analysis (per-pixel material posterior + region evaluation)", ""]
    for number in sorted(table):
        if wanted is not None and number not in wanted:
            continue
        info = table[number]
        sprite = sprites.get(info["sprite"])
        if sprite is None:
            continue
        art, _w, _h = atlas.art_box(sprite)
        parts = spritescan.SpriteParts(art, info, trust_art=vehicle_types.shape_trusts_art(number))
        result = analyse(parts, with_labels=True, with_regions=True)
        labels = result.pop("labels")
        try:
            name, kind, style = vehicle_types.vehicle(number)
        except Exception:
            name, kind, style = "car %d" % number, "car", ""
        notes = _review_notes(number, result)
        region_list = result.get("regions") or []
        materials = result.get("materials") or {}
        classes = result.get("classes") or {}
        entry = {
            "car": number, "name": name, "kind": kind, "style": style,
            "layout": result.get("layout"), "body_px": result.get("body_px"),
            "art_px": result.get("art_px"), "material_confidence": result.get("material_confidence"),
            "materials": materials, "classes": classes, "panels": result.get("panels"),
            "bumpers": result.get("bumpers"), "grille": result.get("grille"), "mirrors": result.get("mirrors"),
            "lamps": result.get("lamps"), "details": result.get("details"), "doors": result.get("doors"),
            "regions": region_list, "notes": notes,
        }
        report[number] = entry
        md.append("## %d %s — %s / %s — layout %s — %d px" % (
            number, name, kind, style, entry["layout"], entry["body_px"]))
        md.append("materials: " + ", ".join("%s %d" % (k, v) for k, v in sorted(materials.items())))
        md.append("parts: " + ", ".join("%s %d" % (k, v) for k, v in sorted(classes.items())))
        md.append("pixel confidence mean %.2f | regions %d | lamps %d | details %d | notes: %s" % (
            float(result.get("material_confidence", 0.0)), len(region_list), len(result.get("lamps") or []),
            len(result.get("details") or []), ", ".join(notes) if notes else "-"))
        for r in sorted(region_list, key=lambda item: (-item["area"], item["z"])):
            md.append("  - %-11s %-12s area %4d (%4.1f%%) z %.2f-%.2f x %+.2f w %.2f h %.2f | wgt %.2f conf %.2f "
                      "margin %.2f | %s %s" % (
                          r["part"], r.get("detail") or "", r["area"], 100.0 * r["area_frac"],
                          r["z0"], r["z1"], r["x"], r["w"], r["h"], r["weight"], r["conf"], r["margin"],
                          r["material"], r["materials"]))
        md.append("")
        if args.render:
            _review_image(parts, result, labels, args.scale).save(os.path.join(args.out, "audit_%03d.png" % number))
        print("%3d %-16s %-9s materials %2d parts %2d regions %3d lamps %d details %d%s" % (
            number, name[:16], entry["layout"], len(materials), len(classes), len(region_list),
            len(result.get("lamps") or []), len(result.get("details") or []),
            ("  [" + ", ".join(notes) + "]") if notes else ""))
    with open(os.path.join(args.out, "sprite_review.json"), "w", encoding="utf-8") as handle:
        json.dump(report, handle, indent=1)
    with open(os.path.join(args.out, "sprite_review.md"), "w", encoding="utf-8") as handle:
        handle.write("\n".join(md) + "\n")
    print("%d cars reviewed in %s" % (len(report), args.out))


COMMANDS = {"parts": main_parts, "map": main_map, "review": main_review}


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    command = argv[0] if argv and argv[0] in COMMANDS else "parts"
    if argv and argv[0] in COMMANDS:
        argv = argv[1:]
    return COMMANDS[command](argv)


if __name__ == "__main__":
    sys.exit(main())
