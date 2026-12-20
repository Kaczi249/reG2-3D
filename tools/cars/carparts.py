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

`analyze(parts)` is the pixel-level paint and detail map: the sprite is drawn already lit (brighter on the roof, darker
in the shade, chrome/glass/lamps baked into the same pixels), so this separates the layers for the renderer — it
estimates the body paint from the largest chromaticity cluster in the body interior, marks a pixel as paint when its
chromaticity matches the paint and its brightness is a plausible shaded/brightened variant of it, keeps the small
paint details (a vent, a panel line) with a local high-pass luminance, and leaves every non-paint pixel (livery,
chrome, glass, lamps, tyres) as its own art. The same rules are in the runtime C++ analyser.

    python3 tools/cars/carparts.py --atlases ... --cars assets/specs/cars/cars.json --out /tmp/carparts [--only 50]
    python3 tools/cars/carparts.py map --atlases ... --cars assets/specs/cars/cars.json --out /tmp/carmaps --only 70,12,37

The audit PNG of either command paints every class/label in its own colour next to the sprite, so the segmentation can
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


def analyse(parts, with_labels=False):
    """Label every opaque pixel of `parts` with the car part it draws and return a JSON-safe summary.

    The pixel roles come from the rebuilt palette model (`parts.palette`, tools/cars/spriteanalysis.py): the paint's
    own model, the glass / chrome / warm / dark / trim masks and the local-contrast map. The lamps are the blobs the
    rebuilt recogniser kept (`parts.lamp_mask`): split, measured and colour-classified components. A lamp is labelled
    from the end it sits on (not the half-way line) so a lamp on a long bonnet stays a headlamp."""
    rgb = np.clip(parts.rgb, 0.0, 1.0).astype(np.float32)
    mask = parts.mask & parts.body_mask
    height, width = mask.shape
    ys, xs = np.nonzero(mask)
    if not len(ys):
        empty = {"classes": {}, "details": [], "lamps": [], "body_px": 0}
        if with_labels:
            empty["labels"] = np.full(mask.shape, -1, np.int32)
        return empty
    y_first, y_last = int(ys.min()), int(ys.max())
    x_first, x_last = int(xs.min()), int(xs.max())
    length = max(1, y_last - y_first + 1)
    body_width = max(1, x_last - x_first + 1)
    centre_x = (x_first + x_last) * 0.5
    columns = np.arange(width)[None, :]
    rows = np.arange(height)[:, None]
    body_px = int(mask.sum())

    dist = spritescan.distance_inside(parts.mask)
    outline = dist <= 1.01
    pal = getattr(parts, "palette", None) or spritescan.Palette(rgb, mask, outline)
    paint_like = pal.paint & mask
    glass_like = pal.glass_like & mask
    paint_lum = max(0.08, float(pal.paint_lum))
    lum = pal.lum
    sat = pal.sat

    # The body's half width on every row, so a part's x can be normalised against the body it sits on.
    row_half = np.ones(height, np.float32)
    row_left = np.full(height, x_first, np.int32)
    row_right = np.full(height, x_last, np.int32)
    for y in range(y_first, y_last + 1):
        rx = np.nonzero(mask[y])[0]
        if len(rx):
            row_left[y], row_right[y] = int(rx.min()), int(rx.max())
            row_half[y] = max(1.0, (row_right[y] - row_left[y] + 1) * 0.5)

    def x_norm(x, y):
        return float(np.clip((x - centre_x) / max(1.0, row_half[int(y)]), -1.2, 1.2))

    def z_frac(y):
        return float(np.clip((y - y_first) / float(max(1, length - 1)), 0.0, 1.0))

    def profile_of(comp, max_rows=10):
        """The component as per-row spans [z, x_left, x_right] (normalised) — a contour, not a rectangle."""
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

    # Summary of the panels: extents and widths (fractions of the body), not just the row bands.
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

    # The sections the sprite is built from (bonnet, screens, roof, boot/tail).
    cut = spritescan.sections(parts) or {}
    bands = {s["name"]: (int(s["row0"]), int(s["row1"])) for s in cut.get("sections", [])}
    layout = cut.get("layout", "plain")
    nose_rows = _span_rows(bands.get("nose"))
    ws_rows = _span_rows(bands.get("windscreen"))
    roof_rows = _span_rows(bands.get("roof"))
    rear_rows = _span_rows(bands.get("rear_window"))
    tail_rows = _span_rows(bands.get("tail"))
    body_rows = _span_rows(bands.get("body"))
    cabin_bands = [b for b in (ws_rows, roof_rows, rear_rows) if b is not None]
    cabin_rows = _row_band(cabin_bands, height)
    if not cabin_bands and body_rows is not None:
        cabin_rows[:] = False
    panel_rows = {
        "hood": _row_band([nose_rows], height) if nose_rows else np.zeros(height, bool),
        "roof": _row_band([roof_rows], height) if roof_rows else np.zeros(height, bool),
        "trunk": _row_band([tail_rows], height) if tail_rows else np.zeros(height, bool),
    }

    label = np.full(mask.shape, -1, np.int32)
    label[mask] = BODY

    # Tyres and wheel rims, from the wheel blobs the scan found.
    tyre = parts.tyre_mask & mask
    label[tyre] = TYRE
    rim = np.zeros(mask.shape, bool)
    for wheel in parts.wheels:
        x0 = int(round(wheel["x"] - wheel["rx"]))
        x1 = int(round(wheel["x"] + wheel["rx"]))
        y0 = int(round(wheel["y"] - wheel["ry"]))
        y1 = int(round(wheel["y"] + wheel["ry"]))
        box = np.zeros(mask.shape, bool)
        box[max(0, y0):min(height, y1 + 1), max(0, x0):min(width, x1 + 1)] = True
        rim |= box & mask & ~tyre & (parts.bright_mask | (lum > paint_lum * 1.25))
    label[rim] = RIM

    # Lamps: connected components of the lamp mask, split by which end of the car they sit on.
    lamps = []
    lamp_labels, lamp_count = _components(parts.lamp_mask & mask)
    for i in range(1, lamp_count + 1):
        comp = lamp_labels == i
        bb = _bbox(comp)
        if bb is None:
            continue
        bx0, by0, bx1, by1 = bb
        cy = (by0 + by1) * 0.5
        front = cy - y_first < (y_last - cy)
        typ = LAMP_FRONT if front else LAMP_REAR
        label[comp] = typ
        cw_px, ch_px = bx1 - bx0 + 1, by1 - by0 + 1
        fill = float(comp.sum()) / float(max(1, cw_px * ch_px))
        # The lamp's own shape: a round lamp fills its bounding box like a disc and has a square box, a strip lamp is
        # much longer than it is tall, and anything else is a rectangular cluster. The builder puts a dome on a round
        # lamp and follows the outline on the rest.
        if fill >= 0.70 and abs(cw_px - ch_px) <= 0.30 * max(cw_px, ch_px):
            shape = "round"
        elif cw_px >= 2.2 * ch_px:
            shape = "bar"
        else:
            shape = "rect"
        colour = _mean_colour(rgb, comp)
        lamps.append({
            "front": bool(front),
            "x": round(x_norm((bx0 + bx1) * 0.5, cy), 3),
            "z": round(z_frac(cy), 3),
            "w": round(cw_px / float(body_width), 3),
            "h": round(ch_px / float(length), 3),
            "area": int(comp.sum()),
            "shape": shape,
            "fill": round(fill, 3),
            # What the lens is: a white/cream light, an amber/yellow one or a red tail lamp — from the blob's own
            # mean colour (the sprite paints the lens; the model only has to place it).
            "kind": ("red" if colour[0] - colour[2] > 0.20 and colour[1] < 0.62 * colour[0]
                     else "amber" if colour[0] - colour[2] > 0.08 and colour[1] > colour[2] else "white"),
            "colour": colour,
            "profile": profile_of(comp),
        })
    lamps.sort(key=lambda item: (-item["front"], -item["area"]))

    # Glass: the measured glass mask plus low-saturation, non-paint pixels inside the cabin. The screens are the
    # centre rows of the windscreen/rear bands; glass in the roof rows near the flanks is the side glass.
    glass = (parts.glass_mask & mask & ~tyre & ~lamp_labels.astype(bool)) | (
        glass_like & mask & ~outline & ~paint_like & ~tyre & ~(lamp_labels > 0) & ~(label == LAMP_FRONT) &
        ~(label == LAMP_REAR))
    glass &= ~(label == TYRE) & ~(label == RIM)
    if cabin_bands:
        glass &= cabin_rows[:, None]
    else:
        glass &= (lum < paint_lum * 1.45)
    glass |= parts.glass_mask & mask
    # A glass pixel in the windscreen or rear band is a screen; one in the roof band is a side window unless the
    # car is a declared canopy whose whole roof is glass.
    canopy = bool((parts.cabin or {}).get("canopy"))
    side_glass = np.zeros(mask.shape, bool)
    screen_glass = np.zeros(mask.shape, bool)
    for y in range(y_first, y_last + 1):
        r = np.nonzero(glass[y])[0]
        if not len(r):
            continue
        in_ws = ws_rows is not None and ws_rows[0] <= y <= ws_rows[1]
        in_rw = rear_rows is not None and rear_rows[0] <= y <= rear_rows[1]
        in_roof = roof_rows is not None and roof_rows[0] <= y <= roof_rows[1]
        if canopy and in_roof:
            screen_glass[y, r] = True
            continue
        if in_ws or in_rw:
            keep = np.abs(r - centre_x) <= row_half[y] * 0.72
            screen_glass[y, r[keep]] = True
            side_glass[y, r[~keep]] = True
        elif in_roof:
            side_glass[y, r] = True
        else:
            screen_glass[y, r] = True
    label[screen_glass] = GLASS
    label[side_glass] = SIDE_GLASS
    glass_all = screen_glass | side_glass

    # Roof paint (everything in the roof band that is not glass/tyre/lamp/rim).
    roof = parts.roof_mask & mask & ~glass_all & ~tyre & ~(label == RIM) & ~(label == LAMP_FRONT) & \
           ~(label == LAMP_REAR)
    label[roof] = ROOF

    # Bonnet and boot/cargo deck: the rows outside the cabin. A body with no measured roof keeps a plain body.
    assigned = label >= 0
    reserved = (label == TYRE) | (label == RIM) | (label == LAMP_FRONT) | (label == LAMP_REAR) | glass_all | roof
    hood = mask & panel_rows["hood"][:, None] & ~reserved & ~outline
    label[hood] = HOOD
    trunk = mask & panel_rows["trunk"][:, None] & ~reserved & ~outline
    label[trunk] = TRUNK

    # Doors: the body flanks beside the cabin, split left and right. The roof/door pillars stay paint, only the
    # painted flank panels are doors; the side glass is already labelled above.
    door_rows = np.zeros(height, bool)
    for band in (ws_rows, roof_rows, rear_rows):
        if band is not None:
            door_rows[band[0]:band[1] + 1] = True
    if not door_rows.any():
        door_rows[y_first:y_last + 1] = True
    flank = mask & door_rows[:, None] & ~glass_all & ~reserved & ~outline & (label == BODY)
    left_flank = flank & (columns < centre_x - row_half[:, None] * 0.42)
    right_flank = flank & (columns > centre_x + row_half[:, None] * 0.42)
    label[left_flank] = DOOR_L
    label[right_flank] = DOOR_R

    # Bumpers: the trim/chrome/dark bands at the two ends, as connected components, never a rectangle. Every end
    # keeps at least its outermost two rows (the dark outline the sprite draws all round the car) as the bumper.
    def end_zone(front):
        depth = max(3, int(round(length * 0.11)))
        z = np.zeros(mask.shape, bool)
        if front:
            z[y_first:min(y_last, y_first + depth - 1) + 1, :] = True
        else:
            z[max(y_first, y_last - depth + 1):y_last + 1, :] = True
        return z

    bumper_metrics = {}
    bright_ref = parts.bright_mask | pal.chrome
    for front, name, typ in ((True, "front", BUMPER_FRONT), (False, "rear", BUMPER_REAR)):
        zone = end_zone(front)
        # Trim/chrome/dark pixels of the end, excluding lamps, tyres and glass; the outline is the outer ring of
        # the bumper and included.
        cand = mask & zone & ~reserved & ~glass_all & (outline | ~paint_like)
        comps, n = _components(cand)
        chosen = np.zeros(mask.shape, bool)
        for i in range(1, n + 1):
            comp = comps == i
            bb = _bbox(comp)
            if bb is None:
                continue
            bx0, by0, bx1, by1 = bb
            cw, ch = bx1 - bx0 + 1, by1 - by0 + 1
            area = int(comp.sum())
            # A bumper is a piece that spans a meaningful part of the end and is not a vertical grille/mirror blob.
            if area >= max(3, int(0.0012 * body_px)) and cw >= max(3, int(0.16 * body_width)) and \
                    ch <= max(3, int(0.16 * length)):
                chosen |= comp
        outer = mask & ~reserved & ~glass_all & (
            (rows <= y_first + 1) if front else (rows >= y_last - 1))
        chosen |= outer
        # Whatever is still labelled HOOD/TRUNK/DOOR/BODY inside the chosen bumper mask becomes bumper.
        overwrite = chosen & ~(reserved | glass_all | roof)
        label[overwrite] = typ
        bb = _bbox(chosen)
        bumper_metrics[name] = {
            "present": bool(chosen.any()),
            "rows": [int(bb[1]), int(bb[3])] if bb else None,
            "width": round((bb[2] - bb[0] + 1) / float(body_width), 3) if bb else 0.0,
            "height": round((bb[3] - bb[1] + 1) / float(length), 3) if bb else 0.0,
            "area": int(chosen.sum()),
            "material": "chrome" if (chosen & bright_ref).sum() > chosen.sum() * 0.35 else "trim",
        }

    # Grille: the dark/chrome bar in the centre of the front end, in front of the bonnet.
    grille = np.zeros(mask.shape, bool)
    if nose_rows is not None:
        gzone = mask & (rows >= y_first) & (rows <= y_first + max(2, int(round(length * 0.09)))) & \
                (np.abs(columns - centre_x) <= row_half[:, None] * 0.48)
        gzone &= ~reserved & ~glass_all & ~paint_like & ~outline
        gzone &= ~((label == BUMPER_FRONT) & (rows > y_first + max(1, int(round(length * 0.04)))))
        gcomps, gn = _components(gzone)
        best_area = 0
        for i in range(1, gn + 1):
            comp = gcomps == i
            bb = _bbox(comp)
            if bb is None:
                continue
            cw, ch = bb[2] - bb[0] + 1, bb[3] - bb[1] + 1
            area = int(comp.sum())
            if cw >= max(2, int(0.14 * body_width)) and ch <= max(2, int(0.10 * length)) and area > best_area:
                best_area = area
                grille = comp
    label[grille] = GRILLE
    grille_record = panel_record(grille) if grille.any() else None
    if grille_record is not None:
        grille_record["material"] = "chrome" if (grille & bright_ref).sum() > grille.sum() * 0.35 else "trim"
        grille_record["profile"] = profile_of(grille)

    # Mirrors: small blobs at the sides of the windscreen, close to the silhouette, not lamps/glass/tyres.
    mirrors = np.zeros(mask.shape, bool)
    if ws_rows is not None or roof_rows is not None:
        m_lo = (ws_rows[0] if ws_rows else roof_rows[0]) - max(2, int(round(length * 0.03)))
        m_hi = (roof_rows[0] if roof_rows else ws_rows[1]) + max(2, int(round(length * 0.04)))
        m_lo, m_hi = max(y_first, m_lo), min(y_last, m_hi)
        near_edge = np.zeros(mask.shape, bool)
        for y in range(m_lo, m_hi + 1):
            if not row_half[y] > 1.0:
                continue
            near_edge[y, row_left[y]:row_left[y] + 3] = True
            near_edge[y, row_right[y] - 2:row_right[y] + 1] = True
        mcand = mask & near_edge & ~reserved & ~glass_all & ~outline & ~grille & (label == BODY) & ~paint_like
        mcomps, mn = _components(mcand)
        for i in range(1, mn + 1):
            comp = mcomps == i
            bb = _bbox(comp)
            if bb is None:
                continue
            cw, ch = bb[2] - bb[0] + 1, bb[3] - bb[1] + 1
            area = int(comp.sum())
            if max(2, int(0.0004 * body_px)) <= area <= max(8, int(0.02 * body_px)) and \
                    cw <= max(4, int(0.18 * body_width)) and ch <= max(4, int(0.08 * length)):
                mirrors |= comp
    label[mirrors] = MIRROR

    # Details and ornaments on the top surfaces (bonnet, roof, boot): bright/chrome ornaments and dark wide vents.
    details = []

    def add_details(cand_mask, kind, material, panel_filter):
        comps, n = _components(cand_mask)
        found = []
        for i in range(1, n + 1):
            comp = comps == i
            bb = _bbox(comp)
            if bb is None:
                continue
            bx0, by0, bx1, by1 = bb
            cxx, cyy = (bx0 + bx1) * 0.5, (by0 + by1) * 0.5
            cw, ch = bx1 - bx0 + 1, by1 - by0 + 1
            area = int(comp.sum())
            if area < max(2, int(0.0003 * body_px)) or area > max(12, int(0.040 * body_px)):
                continue
            if cw > body_width * 0.55 or ch > length * 0.22:
                continue
            panel = panel_filter(cyy)
            if panel is None:
                continue
            # A long thin line (seam/stripe) is not a detail object; a vent is wider than tall, an ornament compact.
            if kind == "vent" and cw < ch * 1.25:
                continue
            if kind == "ornament" and cw > ch * 6.0 and ch <= 2:
                continue
            found.append((area, comp, {
                "kind": kind,
                "panel": panel,
                "x": round(x_norm(cxx, cyy), 3),
                "z": round(z_frac(cyy), 3),
                "w": round(cw / float(body_width), 3),
                "h": round(ch / float(length), 3),
                "area": int(area),
                "material": material,
                "colour": _mean_colour(rgb, comp),
                "profile": profile_of(comp),
            }))
        found.sort(key=lambda item: -item[0])
        for _area, comp, rec in found[:5]:
            label[comp] = DETAIL
            details.append(rec)

    top_mask = mask & ~reserved & ~glass_all & ~roof & ~hood & ~trunk
    top_mask |= mask & (roof | hood | trunk) & ~glass_all & ~reserved
    top_mask &= ~(label == TYRE) & ~(label == RIM) & ~(label == LAMP_FRONT) & ~(label == LAMP_REAR) & \
                ~(label == BUMPER_FRONT) & ~(label == BUMPER_REAR) & ~(label == GRILLE) & ~(label == MIRROR) & \
                ~glass_all & ~outline

    def panel_of(y):
        yi = max(0, min(height - 1, int(round(y))))
        if panel_rows["hood"][yi]:
            return "hood"
        if panel_rows["roof"][yi]:
            return "roof"
        if panel_rows["trunk"][yi]:
            return "trunk"
        return "body"

    # The rebuilt palette model separates a lit ornament from the panel it lies on: a chrome or warm badge has
    # local contrast against its surroundings; a flat lit roof panel does not (`Palette.contrast`).
    bright_detail = top_mask & ~paint_like & (
        (pal.chrome & (pal.contrast >= 0.10))
        | (pal.warm & (pal.contrast >= 0.10))
        | ((lum > paint_lum * 1.35) & (sat < 0.32) & (pal.contrast >= 0.08)))
    add_details(bright_detail, "ornament", "chrome", panel_of)
    dark_detail = top_mask & ~bright_detail & (pal.dark | ((lum < paint_lum * 0.55) & (sat < 0.45)))
    add_details(dark_detail, "vent", "trim", panel_of)

    # Anything still unpainted/neutral that is not a painted panel is trim.
    leftover = mask & (label == BODY) & ~paint_like & (sat < 0.35)
    label[leftover] = TRIM

    classes = {}
    for value, name in enumerate(NAMES):
        count = int((label == value).sum())
        if count:
            classes[name] = count

    result = {
        "layout": layout,
        "body_px": body_px,
        "art_px": [int(width), int(height)],
        "classes": classes,
        "panels": {
            "hood": panel_record(label == HOOD),
            "roof": panel_record(label == ROOF),
            "trunk": panel_record(label == TRUNK),
            "glass": panel_record(screen_glass),
            "side_glass": panel_record(side_glass),
        },
        "bumpers": bumper_metrics,
        "grille": grille_record,
        "mirrors": (dict(panel_record(mirrors), profile=profile_of(mirrors)) if mirrors.any() else None),
        "lamps": lamps,
        "details": details,
        "doors": {
            "left_px": int((label == DOOR_L).sum()),
            "right_px": int((label == DOOR_R).sum()),
            "rows": [int(min(np.nonzero(door_rows)[0])), int(max(np.nonzero(door_rows)[0]))]
            if door_rows.any() else None,
        },
    }
    if with_labels:
        result["labels"] = label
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
        parts = spritescan.SpriteParts(art, info, trust_art=bool(vehicle_types.body_shape(number)))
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
        parts = spritescan.SpriteParts(art, info, trust_art=bool(vehicle_types.body_shape(number)))
        result = analyze(parts)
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


COMMANDS = {"parts": main_parts, "map": main_map}


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    command = argv[0] if argv and argv[0] in COMMANDS else "parts"
    if argv and argv[0] in COMMANDS:
        argv = argv[1:]
    return COMMANDS[command](argv)


if __name__ == "__main__":
    sys.exit(main())
