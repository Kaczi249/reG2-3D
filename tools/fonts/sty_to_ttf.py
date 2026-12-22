#!/usr/bin/env python3
"""Reconstructs TrueType fonts (.ttf) from the game's .sty bitmap fonts.

The style files' fonts are 8-bit indexed sprites: a glyph is a w x h pixel cell (its width is also its advance,
its height the line spacing) in the glyph table ordered by character code 33..176 (ASCII, then the Western
accented letters through the game's own map in Source/TextTable.cpp). This tool turns a font of a style into a
real TrueType font: every opaque pixel of the glyph art becomes an axis-aligned square contour (the pixel shape
kept exactly), the advance width is the cell width, the space is the game's space width (GetSpaceCharWidth) and
the cmap carries the Unicode code points the game's extended character map gives those slots.

    python3 tools/fonts/sty_to_ttf.py --style fstyle --fonts 4,5 --out /tmp/fonts
    python3 tools/fonts/sty_to_ttf.py --sty /path/to/bil.sty --all --out /tmp/fonts
    python3 tools/fonts/sty_to_ttf.py --style bil --fonts 1 --out /tmp/fonts --outline none

`--outline none` drops the dark outline/shadow pixel layers (pixels whose palette colour is near black) so the
font keeps only the light letter strokes; `all` (the default) keeps the whole visible glyph art, shadow included.
`--install` writes the faces into the style folder's `fonts/` subfolder, where the game looks for them next to the
style file (port/src/glyphs.cpp); the renderer then draws the style's glyphs from these outlines and colours them
with the style's own palette art.
The style file is read from the game folder (see tools/_gamedata.py: $GTA2_DIR, $RECOMPLAUNCHER_DATA or the
per-user reG2 folder); nothing derived from the game is written into the repository unless --out points there.
"""

import argparse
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


def build_font(sty, font, out_path, outline="all"):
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
        top = ascent
        for y, x0, x1 in glyph_runs(mask):
            y_top = top - y * units
            y_bot = top - (y + 1) * units
            xa = x0 * units
            xb = x1 * units
            # Clockwise square (TrueType's outer contour direction).
            pen.moveTo((xa, y_bot))
            pen.lineTo((xa, y_top))
            pen.lineTo((xb, y_top))
            pen.lineTo((xb, y_bot))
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
        family, nchars = build_font(sty, font, out_path, args.outline)
        print("%s -> %s (%s, %d characters)" % (font, out_path, family, nchars))


if __name__ == "__main__":
    main()
