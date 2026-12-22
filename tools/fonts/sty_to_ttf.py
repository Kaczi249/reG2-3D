#!/usr/bin/env python3
"""Reconstructs TrueType fonts (.ttf) from the game's .sty bitmap fonts.

The style files' fonts are 8-bit indexed sprites: a glyph is a w x h pixel cell (its width is also its advance,
its height the line spacing) in the glyph table ordered by character code 33..176 (ASCII, then the Western
accented letters through the game's own map in Source/TextTable.cpp). This tool turns a font of a style into a
real TrueType font: the ink's pixel boundary is traced exactly, simplified (Douglas-Peucker, --simplify art pixels,
1.1) so the stair steps become straight lines, and every corner is rounded with a quadratic curve (--corners art
pixels radius, 0.9), so the outline scales smoothly; `--corners 0` keeps the axis-aligned pixel squares of the
first version (turn 475). Turn 544 raised both (0.6 / 0.42 before) so the letters read as a smooth face rather than
the pixel grid. The advance width is the cell width, the space is the game's space width
(GetSpaceCharWidth) and the cmap carries the Unicode code points the game's extended character map gives those
slots. The game writes the same face itself when no file is installed (port/src/font_face.cpp, the same algorithm).

    python3 tools/fonts/sty_to_ttf.py --style fstyle --fonts 4,5 --out /tmp/fonts
    python3 tools/fonts/sty_to_ttf.py --sty /path/to/bil.sty --all --out /tmp/fonts
    python3 tools/fonts/sty_to_ttf.py --style bil --fonts 1 --out /tmp/fonts --outline none --corners 0 --simplify 0

`--outline none` drops the dark outline/shadow pixel layers (pixels whose palette colour is near black) so the
font keeps only the light letter strokes; `all` (the default) keeps the whole visible glyph art, shadow included.
`--install` writes the faces into the style folder's `fonts/` subfolder, where the game looks for them next to the
style file (port/src/glyphs.cpp); the renderer then draws the style's glyphs from these outlines and colours them
with the style's own palette art.
The style file is read from the game folder (see tools/_gamedata.py: $GTA2_DIR, $RECOMPLAUNCHER_DATA or the
per-user reG2 folder); nothing derived from the game is written into the repository unless --out points there.
"""

import argparse
import math
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _gamedata  # noqa: E402

# Latin-1 characters (128..255) to the style font glyph slot the game draws them with (Source/TextTable.cpp
# kExtendedWesternCharMap[ch - 128]). 0 means the game has no glyph for that character there.
EXTENDED_WESTERN = [
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 176, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 175,
    128, 129, 130, 0, 131, 0, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 0, 173, 142, 143, 144, 0,
    145, 0, 0, 146, 147, 148, 149, 0, 0, 150, 151, 152, 153, 0, 154, 0, 155, 156, 157, 158, 159, 160, 161,
    162, 163, 164, 0, 174, 165, 166, 167, 0, 168, 0, 0, 169, 170, 171, 172, 0, 0, 0,
]

# Names of the fonts' roles per style layout, for the TTF family names (gtx_0x106C.cpp InitFontTypes).
FONT_NAMES_14 = ["Message", "KanjiSmall", "KanjiLarge", "Pause", "Normal", "Selected", "Front6", "Small",
                 "Heading", "PlayMenuScore", "Score", "AreaComplete", "Front12", "Title"]
FONT_NAMES_7 = ["Message", "Text", "CarName", "KanjiSmall", "KanjiLarge", "ZoneName", "Pause"]
KANJI_FONTS_14 = (1, 2)
KANJI_FONTS_7 = (3, 4)


class Sty:
    """The chunks of a .sty file this tool needs: font table, sprite offsets, sprite raw pixel pages."""

    def __init__(self, path):
        data = open(path, "rb").read()
        if data[:4] != b"GBST":
            raise SystemExit("%s: not a GBST style file" % path)
        chunks = {}
        pos = 6
        while pos + 8 <= len(data):
            kind = data[pos:pos + 4].decode("latin1")
            size = struct.unpack_from("<I", data, pos + 4)[0]
            chunks[kind] = data[pos + 8:pos + 8 + size]
            pos += 8 + size
        for need in ("FONB", "SPRB", "SPRX", "SPRG", "PALX", "PPAL"):
            if need not in chunks:
                raise SystemExit("%s: no %s chunk" % (path, need))
        self.fonb = list(struct.unpack_from("<%dH" % (len(chunks["FONB"]) // 2), chunks["FONB"]))
        self.sprb = list(struct.unpack_from("<6H", chunks["SPRB"]))
        self.palx = list(struct.unpack_from("<%dH" % (len(chunks["PALX"]) // 2), chunks["PALX"]))
        self.palb = list(struct.unpack_from("<8H", chunks["PALB"])) if "PALB" in chunks else [0] * 8
        self.ppal = chunks["PPAL"]
        self.sprg = chunks["SPRG"]
        self.sprx = [struct.unpack_from("<IBBH", chunks["SPRX"], i * 8) for i in range(len(chunks["SPRX"]) // 8)]

    @staticmethod
    def _virtual_offsets(counts):
        out = [0] * len(counts)
        for i in range(1, len(counts)):
            out[i] = out[i - 1] + counts[i - 1]
        return out

    def font_count(self):
        return self.fonb[0]

    def font_slot_counts(self):
        return self.fonb[1:1 + self.font_count()]

    def font_base(self):
        return self._virtual_offsets(self.font_slot_counts())

    def sprite_base(self):
        return self._virtual_offsets(self.sprb)

    def font_sprite_start(self, font):
        return self.sprite_base()[5] + self.font_base()[font]

    def palette_colour(self, phys, index):
        page = phys // 64
        off = page * 65536 + (index * 64 + phys % 64) * 4
        b, g, r, a = self.ppal[off:off + 4]
        return r, g, b

    def glyph(self, font, slot):
        start = self.font_sprite_start(font)
        ptr, width, height, _ = self.sprx[start + slot]
        page = ptr // 65536
        x0 = ptr % 256
        y0 = (ptr // 256) % 256
        rows = []
        for y in range(height):
            base = page * 65536 + (y0 + y) * 256 + x0
            rows.append(list(self.sprg[base:base + width]))
        return width, height, rows

    def glyph_palette(self, font, slot):
        start = self.font_sprite_start(font)
        vpal = self.palb[0] + start + slot
        phys = self.palx[vpal] if vpal < len(self.palx) else 0
        return phys


def is_near_black(rgb):
    return max(rgb) < 24


def build_glyph_mask(width, height, rows, sty, font, slot, outline):
    """A bool grid of the glyph's opaque pixels (True = ink). outline='none' drops the near-black shadow layer."""
    drop = {}
    if outline == "none":
        phys = sty.glyph_palette(font, slot)
        for v in set(v for row in rows for v in row if v):
            if is_near_black(sty.palette_colour(phys, v)):
                drop[v] = True
    return [[v != 0 and v not in drop for v in row] for row in rows]


def boundary_loops(mask, w, h):
    """The glyph's ink as boundary loops on the pixel-corner lattice (integer corners, y down), the ink on the right
    of every edge: one loop per connected region (diagonal contacts merged by a counter-clockwise turn at the
    shared corner), counters as loops of their own."""
    def ink(x, y):
        return 0 <= x < w and 0 <= y < h and mask[y][x]

    edges = []
    for y in range(h):
        for x in range(w):
            if not ink(x, y):
                continue
            if not ink(x, y - 1):
                edges.append(((x, y), (x + 1, y)))
            if not ink(x + 1, y):
                edges.append(((x + 1, y), (x + 1, y + 1)))
            if not ink(x, y + 1):
                edges.append(((x + 1, y + 1), (x, y + 1)))
            if not ink(x - 1, y):
                edges.append(((x, y + 1), (x, y)))
    following = {}
    for a, b in edges:
        following.setdefault(a, []).append(b)
    used = set()
    loops = []
    for a, b in edges:
        if (a, b) in used:
            continue
        loop = [a]
        prev, cur = a, b
        while True:
            used.add((prev, cur))
            if cur == a:
                break
            loop.append(cur)
            cands = [c for c in following.get(cur, []) if (cur, c) not in used]
            if not cands:
                break
            if len(cands) == 1:
                nxt = cands[0]
            else:
                dx, dy = cur[0] - prev[0], cur[1] - prev[1]
                order = ((dy, -dx), (dx, dy), (-dy, dx), (-dx, -dy))
                nxt = next(c for step in order for c in cands if (c[0] - cur[0], c[1] - cur[1]) == step)
            prev, cur = cur, nxt
        if len(loop) >= 3:
            loops.append(loop)
    return loops


def _dp_open(chain, eps):
    """Douglas-Peucker on an open polyline, iterative."""
    n = len(chain)
    keep = [False] * n
    keep[0] = keep[-1] = True
    stack = [(0, n - 1)]
    while stack:
        lo, hi = stack.pop()
        if hi - lo < 2:
            continue
        ax, ay = chain[lo]
        bx, by = chain[hi]
        dx, dy = bx - ax, by - ay
        length = math.hypot(dx, dy)
        best, best_i = 0.0, -1
        for i in range(lo + 1, hi):
            px, py = chain[i]
            d = abs(dx * (py - ay) - dy * (px - ax)) / length if length > 1e-9 else math.hypot(px - ax, py - ay)
            if d > best:
                best, best_i = d, i
        if best > eps:
            keep[best_i] = True
            stack.append((lo, best_i))
            stack.append((best_i, hi))
    return [p for p, k in zip(chain, keep) if k]


def simplify_closed(points, eps):
    """Douglas-Peucker on a closed loop: split at the two mutually farthest points, simplify both arcs."""
    n = len(points)
    if n < 4 or eps <= 0:
        return list(points)
    cx = sum(p[0] for p in points) / n
    cy = sum(p[1] for p in points) / n
    si = max(range(n), key=lambda i: (points[i][0] - cx) ** 2 + (points[i][1] - cy) ** 2)
    ei = max(range(n), key=lambda i: (points[i][0] - points[si][0]) ** 2 + (points[i][1] - points[si][1]) ** 2)
    if si == ei:
        return list(points)
    arc1 = points[si:ei + 1] if ei > si else points[si:] + points[:ei + 1]
    arc2 = points[ei:si + 1] if si > ei else points[ei:] + points[:si + 1]
    a = _dp_open(arc1, eps)
    b = _dp_open(arc2, eps)
    return a[:-1] + b[:-1]


def _area(points):
    total = 0.0
    n = len(points)
    for i in range(n):
        x0, y0 = points[i]
        x1, y1 = points[(i + 1) % n]
        total += x0 * y1 - x1 * y0
    return total / 2.0


def _inside(point, polygon):
    x, y = point
    inside = False
    n = len(polygon)
    for i in range(n):
        x0, y0 = polygon[i]
        x1, y1 = polygon[(i + 1) % n]
        if (y0 > y) != (y1 > y):
            if x0 + (y - y0) * (x1 - x0) / (y1 - y0) > x:
                inside = not inside
    return inside


def _test_point(polygon):
    """A point a hair inside the polygon: the longest edge's midpoint off to the side its winding says."""
    n = len(polygon)
    best, k = -1.0, 0
    for i in range(n):
        x0, y0 = polygon[i]
        x1, y1 = polygon[(i + 1) % n]
        d = (x1 - x0) ** 2 + (y1 - y0) ** 2
        if d > best:
            best, k = d, i
    x0, y0 = polygon[k]
    x1, y1 = polygon[(k + 1) % n]
    length = math.sqrt(best) or 1.0
    side = 1.0 if _area(polygon) > 0 else -1.0
    return ((x0 + x1) / 2.0 - side * (y1 - y0) / length * 0.02,
            (y0 + y1) / 2.0 + side * (x1 - x0) / length * 0.02)


def glyph_contours(mask, width, height, ascent, units, corner_px=0.9, simplify_px=1.1):
    """The glyph's outline as contours for TTGlyphPen (font units, y up, the cell's bottom edge the baseline).

    corner_px = 0 keeps the pixel-square runs; otherwise the ink's pixel boundary is traced exactly, simplified
    (Douglas-Peucker, simplify_px) so the stair steps become straight lines, and every corner is rounded with a
    quadratic curve (corner_px radius, the corner point as the control point). Outer contours come out clockwise as
    TrueType wants them, counters counter-clockwise, by each loop's nesting depth.
    Each contour is a list of ops: ("move", p), ("line", p), ("qcurve", control, p).
    """
    if corner_px <= 0:
        contours = []
        top = ascent
        for y, x0, x1 in glyph_runs(mask):
            y_top = top - y * units
            y_bot = top - (y + 1) * units
            xa = x0 * units
            xb = x1 * units
            contours.append([("move", (xa, y_bot)), ("line", (xa, y_top)),
                             ("line", (xb, y_top)), ("line", (xb, y_bot))])
        return contours

    polys = []
    for loop in boundary_loops(mask, width, height):
        simple = simplify_closed(loop, simplify_px)
        if len(simple) < 4:
            simple = loop
        # the cell's top edge is the ascent line; y grows upwards in font units
        poly = [(x * units, ascent - y * units) for x, y in simple]
        clean = []
        for p in poly:
            if not clean or abs(p[0] - clean[-1][0]) > 1e-6 or abs(p[1] - clean[-1][1]) > 1e-6:
                clean.append(p)
        if len(clean) >= 3:
            polys.append(clean)
    depth = []
    for i, poly in enumerate(polys):
        probe = _test_point(poly)
        depth.append(sum(1 for j, other in enumerate(polys) if i != j and _inside(probe, other)))
    radius = corner_px * units
    contours = []
    for poly, d in zip(polys, depth):
        outer = d % 2 == 0
        # TrueType: outer clockwise (area < 0 in y-up), counters counter-clockwise
        if (outer and _area(poly) > 0) or (not outer and _area(poly) < 0):
            poly = list(reversed(poly))
        n = len(poly)
        corners = []
        for k in range(n):
            p = poly[k]
            a = poly[k - 1]
            b = poly[(k + 1) % n]
            ax, ay = a[0] - p[0], a[1] - p[1]
            bx, by = b[0] - p[0], b[1] - p[1]
            la = math.hypot(ax, ay)
            lb = math.hypot(bx, by)
            if la > 1e-6 and lb > 1e-6 and abs(ax * by - ay * bx) > 0.02 * la * lb:
                r = min(radius, 0.45 * la, 0.45 * lb)
                corners.append(((p[0] + ax / la * r, p[1] + ay / la * r), p, (p[0] + bx / lb * r, p[1] + by / lb * r)))
            else:
                corners.append((None, p, None))
        first = corners[0]
        ops = [("move", first[0] if first[0] is not None else first[1])]
        for k, (pa, p, pb) in enumerate(corners):
            if pa is not None:
                if k > 0:
                    ops.append(("line", pa))
                ops.append(("qcurve", p, pb))
            elif k > 0:
                ops.append(("line", p))
        contours.append(ops)
    return contours


def glyph_runs(mask):
    """Horizontal runs of ink, top row first: [(y, x0, x1)] with x1 exclusive."""
    runs = []
    for y, row in enumerate(mask):
        x = 0
        while x < len(row):
            if row[x]:
                x0 = x
                while x < len(row) and row[x]:
                    x += 1
                runs.append((y, x0, x))
            else:
                x += 1
    return runs


def build_font(sty, font, out_path, outline="all", corners=0.9, simplify_px=1.1):
    from fontTools.fontBuilder import FontBuilder
    from fontTools.pens.ttGlyphPen import TTGlyphPen

    counts = sty.font_slot_counts()
    slots = counts[font]
    if slots <= 32:
        raise SystemExit("font %d has only %d glyph slots (a kanji placeholder)" % (font, slots))

    # The line spacing (the same cell height the game uses for this font): the height of slot 32 ('A').
    _, font_height, _ = sty.glyph(font, 32)
    units = 64  # 64 font units per art pixel: at a pixel size equal to the cell height one pixel is exactly one pixel
    upem = font_height * units
    ascent = font_height * units

    # Glyph slot for each character the game can show: ASCII 33..126 are slots 0..93 directly; the Western accented
    # letters come through the game's own map (glyph slot = font table code - 33).
    code_slots = {}
    for ch in range(33, 127):
        code_slots[ch] = ch - 33
    for ch in range(128, 256):
        code = EXTENDED_WESTERN[ch - 128]
        if code:
            slot = code - 33
            if 0 <= slot < slots:
                code_slots[ch] = slot

    pen_glyphs = {}
    metrics = {}
    cmap = {}
    glyph_order = [".notdef"]
    pen_glyphs[".notdef"] = TTGlyphPen(None).glyph()
    metrics[".notdef"] = (font_height * units // 2, 0)

    # Space: the game's own space width (GetSpaceCharWidth: the width of font slot 77).
    space_width, _, _ = sty.glyph(font, 77)
    pen_glyphs["space"] = TTGlyphPen(None).glyph()
    metrics["space"] = (space_width * units, 0)
    glyph_order.append("space")
    cmap[0x20] = "space"

    # Which slots carry glyph art (fonts 2 and 5 have no lowercase: those slots are empty).
    slot_ink = {}
    for slot in set(code_slots.values()):
        _, _, rows = sty.glyph(font, slot)
        slot_ink[slot] = any(v != 0 for row in rows for v in row)
    # Slot 77 (character code 110) is the game's space-width slot (GetSpaceCharWidth reads it): in a font without
    # lower case it holds the space marker, not an 'n'. A font has lower case when its slot 64 ('a') carries art.
    has_lower = slot_ink.get(code_slots[ord("a")], False)
    # A character whose slot is empty in this font uses its uppercase letter's glyph when there is one
    # (the car and zone name fonts draw upper case only). Characters left without art are not put in the cmap.
    char_slots = {}
    for ch in sorted(code_slots):
        slot = code_slots[ch]
        if not (chr(ch).islower() and not has_lower) and slot_ink.get(slot, False):
            char_slots[ch] = slot
            continue
        up = chr(ch).upper()
        if len(up) == 1:
            upper = ord(up)
            if upper != ch and upper in code_slots and slot_ink.get(code_slots[upper], False):
                char_slots[ch] = code_slots[upper]

    slot_name = {}
    for ch in sorted(char_slots):
        slot = char_slots[ch]
        if slot in slot_name:
            cmap[ch] = slot_name[slot]
            continue
        width, height, rows = sty.glyph(font, slot)
        mask = build_glyph_mask(width, height, rows, sty, font, slot, outline)
        name = "u%04X" % ch
        pen = TTGlyphPen(None)
        # The sprite's top edge sits at the font's ascent line; y grows upwards in font units.
        for ops in glyph_contours(mask, width, height, ascent, units, corners, simplify_px):
            for op in ops:
                if op[0] == "move":
                    pen.moveTo(op[1])
                elif op[0] == "line":
                    pen.lineTo(op[1])
                else:
                    pen.qCurveTo(op[1], op[2])
            pen.closePath()
        pen_glyphs[name] = pen.glyph()
        metrics[name] = (width * units, 0)
        glyph_order.append(name)
        slot_name[slot] = name
        cmap[ch] = name

    is_14 = sty.font_count() == 14
    role_names = FONT_NAMES_14 if is_14 else FONT_NAMES_7
    role = role_names[font] if font < len(role_names) else "Font%d" % font
    style = os.path.splitext(os.path.basename(sty.path))[0]
    family = "GTA2 %s %s" % (style, role)

    fb = FontBuilder(upem, isTTF=True)
    fb.setupGlyphOrder(glyph_order)
    fb.setupCharacterMap(cmap)
    fb.setupGlyf(pen_glyphs)
    fb.setupHorizontalMetrics(metrics)
    fb.setupHorizontalHeader(ascent=ascent, descent=0, lineGap=0)
    fb.setupNameTable({
        "familyName": family,
        "styleName": "Regular",
        "uniqueFontIdentifier": "%s Regular" % family,
        "fullName": "%s Regular" % family,
        "psName": family.replace(" ", "") + "-Regular",
        "version": "Version 1.0",
    })
    fb.setupOS2(sTypoAscender=ascent, sTypoDescender=0, sTypoLineGap=0, usWinAscent=ascent, usWinDescent=0)
    fb.setupPost()
    fb.save(out_path)
    return family, len(cmap)


def resolve_sty(args):
    if args.sty:
        return args.sty
    folder = _gamedata.game_dir()
    return os.path.join(folder, "data", args.style + ".sty")


def main(argv=None):
    parser = argparse.ArgumentParser(description="Reconstructs TrueType fonts from the game's .sty bitmap fonts.")
    parser.add_argument("--sty", help="the .sty file (default: <game folder>/data/<style>.sty)")
    parser.add_argument("--style", default="fstyle", help="style name for --sty omitted (fstyle, bil, wil, ste)")
    parser.add_argument("--font", type=int, action="append", help="font index of the style file (repeatable)")
    parser.add_argument("--fonts", help="comma separated font indices, e.g. 4,5")
    parser.add_argument("--all", action="store_true", help="every font of the style that has real glyphs")
    parser.add_argument("--out", default=".", help="output folder (default: current folder)")
    parser.add_argument("--install", action="store_true",
                        help="write into <style folder>/fonts (where the game looks for the faces; overrides --out)")
    parser.add_argument("--outline", choices=("all", "none"), default="all",
                        help="all: the whole visible glyph art; none: drops the near-black outline/shadow layer")
    parser.add_argument("--corners", type=float, default=0.9,
                        help="corner radius in art pixels of the rounded outline (0: axis-aligned pixel squares)")
    parser.add_argument("--simplify", type=float, default=1.1,
                        help="Douglas-Peucker tolerance in art pixels (stair steps below it become straight lines)")
    args = parser.parse_args(argv)

    sty_path = resolve_sty(args)
    if not os.path.isfile(sty_path):
        raise SystemExit("no style file: %s (pass --sty or set GTA2_DIR)" % sty_path)
    sty = Sty(sty_path)
    sty.path = sty_path
    count = sty.font_count()
    kanji = KANJI_FONTS_14 if count == 14 else KANJI_FONTS_7
    selected = []
    if args.all:
        counts = sty.font_slot_counts()
        selected = [f for f in range(count) if counts[f] > 32]
    if args.fonts:
        selected += [int(x) for x in args.fonts.split(",") if x.strip()]
    if args.font:
        selected += args.font
    selected = sorted(dict.fromkeys(selected))
    if not selected:
        raise SystemExit("no font selected: pass --all or --font N / --fonts a,b")

    out_dir = args.out
    if args.install:
        out_dir = os.path.join(os.path.dirname(os.path.abspath(sty_path)), "fonts")
    os.makedirs(out_dir, exist_ok=True)
    style = os.path.splitext(os.path.basename(sty_path))[0]
    for font in selected:
        if font < 0 or font >= count:
            raise SystemExit("font %d: the style has fonts 0..%d" % (font, count - 1))
        if font in kanji:
            print("font %d: kanji placeholder skipped" % font)
            continue
        out_path = os.path.join(out_dir, "%s_f%d.ttf" % (style, font))
        family, nchars = build_font(sty, font, out_path, args.outline, args.corners, args.simplify)
        print("%s -> %s (%s, %d characters)" % (font, out_path, family, nchars))


if __name__ == "__main__":
    main()
