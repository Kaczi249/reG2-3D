#!/usr/bin/env python3
"""Every pedestrian of the game: all three sprite bodies, every look (palette) and every state / animation.

GTA2 draws a pedestrian from one of three sprite blocks (`ped_graphic_type`): civilians (`civilian_0`, base 0), the
character block the player shares (`character_1`, base 158) and cops (`cop_2`, base 316), 158 sprites each. A look
is a ped remap palette — `PALX` after `mPedRemap` holds 53 of them: 0..26 are the named `ped_remap_enum` looks
(police, army, rednecks, gangs, ... and the player's 25) and 27..52 the block palettes. The block has no facing
directions: `Char::UpdateAnimState` picks the sprite (`base + offset + mAnimationFrame`) and the engine rotates it.

    python3 tools/atlas/ped_atlas.py --sty ste.sty --out /tmp/ped-atlas

Output in --out:

    hero/        character_1 (158) in remap 25 (ped_remap_player, the player's look), scale 8: hero_native.png,
                 hero_labelled.png, hero_anims.png, manifest.json (the same as tools/atlas/player-atlas)
    civilian/    block 0   (civilian_0): labelled.png + anims.png + native.png + manifest.json at remap 0
    character/   block 158 (character_1)
    cop/         block 316 (cop_2)
    ... and in each block folder:
                 looks/remap_NN.png   all 158 frames in that remap palette (the native 20 x 8 grid)
                 looks_sheet.png      the standing frame of every remap 0..52, labelled with its look name
    manifest.json  the index: blocks, looks, files, animations, frame rectangles
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import argparse
import json
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw

import player_atlas as pa

BLOCKS = [("civilian", 0, "civilian_0"), ("character", 158, "character_1"), ("cop", 316, "cop_2")]
HERO = ("hero", 158, "character_1", 25)
SPRITES = pa.PLAYER_SPRITES
STAND_OFFSET = 53

# ped_remap_enum (Source/enums.hpp): 0..26, then the block palettes 27..52 the game hands out as mRemap values
REMAPPED_NAMES = [
    "blue police", "green police", "red police", "yellow police", "army", "red head redneck",
    "blond head redneck", "yellow scientist", "zaibatsu", "kristna", "russian", "lonny", "elvis", "yakuza",
    "fireman", "green shorts", "medic", "mugger", "blue dummy", "light blue dummy", "tshirt and shorts dummy",
    "short sleeve", "prison uniform", "hulk1 normal", "hulk2 green", "player", "naked dummy",
]


def remap_name(remap):
    if 0 <= remap < len(REMAPPED_NAMES):
        return REMAPPED_NAMES[remap]
    return "block palette %d" % remap


class Style:
    """The GBST style's ped pages and remap palette table, read once (`SPRX`/`SPRG`/`PPAL`/`PALX`)."""

    def __init__(self, style_path):
        self.path = style_path
        chunks = pa.sty_chunks(style_path)
        for tag in ("SPRX", "SPRG", "PPAL", "PALX", "SPRB", "PALB"):
            if tag not in chunks:
                raise SystemExit("%s: no %s chunk" % (style_path, tag))
        sprb = struct.unpack_from("<6H", chunks["SPRB"])
        palb = struct.unpack_from("<8H", chunks["PALB"])
        self.ped_base = pa.virtual_offsets(sprb)[1]
        self.sprite_pal_base = pa.virtual_offsets(palb)[1]
        self.ped_remap_base = pa.virtual_offsets(palb)[3]
        self.ped_remap_count = palb[3]   # PALB carries the count per palette set; the ped remaps are set 3
        self.palx = struct.unpack("<%dH" % (len(chunks["PALX"]) // 2), chunks["PALX"])
        self.ppal = chunks["PPAL"]
        self.sprg = np.frombuffer(chunks["SPRG"], dtype=np.uint8).reshape(-1, 256)
        self.sprx = [struct.unpack_from("<IBBH", chunks["SPRX"], i * 8)
                     for i in range(len(chunks["SPRX"]) // 8)]

    def remap_count(self):
        """How many ped remap palettes the palette table holds after mPedRemap (PALB set 3: 53 in the shipped
        styles: the 27 named ped_remap_enum looks 0..26 and the block palettes 27..52)."""
        return self.ped_remap_count

    def lut(self, phys):
        """A 256 x 4 RGBA table for the physical palette `phys` (`PPAL` is 4 bytes per entry, page 65536)."""
        lut = np.zeros((256, 4), dtype=np.uint8)
        page = phys // 64
        base = page * 65536 + (phys % 64) * 4
        ppal = np.frombuffer(self.ppal, dtype=np.uint8)
        for idx in range(1, 256):   # index 0 is the transparent paper the sprites are drawn on
            pos = base + idx * 64 * 4
            b, g, r = int(ppal[pos]), int(ppal[pos + 1]), int(ppal[pos + 2])
            lut[idx] = (r, g, b, 255)
        return lut

    def remap_lut(self, remap):
        """The palette of one ped look: `palx[mPedRemap + remap]` (remap -1: each sprite's own palette)."""
        return None if remap < 0 else self.lut(self.palx[self.ped_remap_base + remap])

    def read_block(self, base, count=SPRITES):
        """The raw index arrays of one block: index -> (width, height, uint8 array)."""
        out = {}
        for index in range(base, base + count):
            true_idx = self.ped_base + index
            ptr, width, height, _pad = self.sprx[true_idx]
            page = ptr // 65536
            x0 = ptr % 256
            y0 = (ptr // 256) % 256
            out[index] = (width, height, self.sprg[page * 256 + y0:page * 256 + y0 + height, x0:x0 + width].copy(),
                          true_idx)
        return out

    def crops(self, block, remap):
        """index -> RGBA image of one block in one look palette."""
        if remap < 0:
            out = {}
            for index, (width, height, idx, true_idx) in block.items():
                lut = self.lut(self.sprite_pal_base + true_idx)
                out[index] = Image.fromarray(lut[idx], "RGBA")
            return out
        lut = self.remap_lut(remap)
        return {index: Image.fromarray(lut[idx], "RGBA") for index, (width, height, idx, _t) in block.items()}


def looks_sheet(style, block, base, out_path, scale=6):
    """The standing frame of every remap palette 0..N-1 in a labelled grid."""
    remaps = list(range(style.remap_count()))
    art0 = style.crops(block, 0)[base + STAND_OFFSET]
    cell_w = art0.width * scale + 24
    cell_h = art0.height * scale + 30
    cols = 9
    rows = (len(remaps) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * cell_w, rows * cell_h), (32, 36, 40))
    draw = ImageDraw.Draw(sheet)
    for i, remap in enumerate(remaps):
        art = style.crops(block, remap)[base + STAND_OFFSET]
        art = art.resize((art.width * scale, art.height * scale), Image.NEAREST)
        cx = (i % cols) * cell_w
        cy = (i // cols) * cell_h
        sheet.paste(art, (cx + (cell_w - art.width) // 2, cy + 16), art)
        draw.text((cx + 3, cy + 2), "r%d %s" % (remap, remap_name(remap)), fill=(225, 230, 235))
    sheet.save(out_path)
    return {'remaps': remaps, 'file': os.path.basename(out_path), 'sheet': [sheet.width, sheet.height]}


def write_block(style, block, base, out_dir, remap, scale, prefix, graphic_type, sheet_names, include_looks):
    os.makedirs(out_dir, exist_ok=True)
    crops = style.crops(block, remap)
    native, native_cells = pa.build_sheet(crops, 1, labelled=False, base=base)
    labelled, cells = pa.build_sheet(crops, scale, labelled=True, base=base)
    extra = pa.unused_runs()
    anims, anim_rows = pa.build_anim_sheet(crops, scale, base=base, extra_runs=extra)
    native.save(os.path.join(out_dir, "%s_native.png" % prefix))
    labelled.save(os.path.join(out_dir, "%s_labelled.png" % prefix))
    anims.save(os.path.join(out_dir, "%s_anims.png" % prefix))

    looks = None
    if include_looks:
        looks_dir = os.path.join(out_dir, "looks")
        os.makedirs(looks_dir, exist_ok=True)
        look_entries = []
        for r in range(style.remap_count()):
            sheet, _cells = pa.build_sheet(style.crops(block, r), 1, labelled=False, base=base)
            name = "looks/remap_%02d.png" % r
            sheet.save(os.path.join(out_dir, name))
            look_entries.append({"remap": r, "name": remap_name(r), "file": name,
                                 "size": [sheet.width, sheet.height]})
        sheet_info = looks_sheet(style, block, base, os.path.join(out_dir, "looks_sheet.png"))
        looks = {"entries": look_entries, "sheet": sheet_info}

    manifest = {
        "baseId": base,
        "graphicType": graphic_type,
        "remap": remap,
        "look": remap_name(remap) if remap >= 0 else "",
        "source": "sty",
        "style": os.path.basename(style.path),
        "scale": scale,
        "columns": pa.COLUMNS,
        "animations": {name: {"offset": row["offset"], "frames": row["frames"]} for name, row in anim_rows.items()},
        "unusedRuns": [{"offset": s, "frames": f, "name": n} for s, f, n in extra],
        "frames": {str(index): cells[index] for index in sorted(cells)},
        "nativeFrames": {str(index): native_cells[index] for index in sorted(native_cells)},
        "animCells": anim_rows,
        "looks": looks,
    }
    with open(os.path.join(out_dir, "manifest.json"), "w", encoding="utf-8") as handle:
        json.dump(manifest, handle, indent=1)
    return {
        "baseId": base,
        "graphicType": graphic_type,
        "files": {
            "native": "%s_native.png" % prefix,
            "labelled": "%s_labelled.png" % prefix,
            "anims": "%s_anims.png" % prefix,
            "manifest": "manifest.json",
        },
        "remap": remap,
        "look": remap_name(remap) if remap >= 0 else "",
        "frames": len(cells),
        "animations": len(anim_rows),
        "looks": None if looks is None else [e["file"] for e in looks["entries"]],
        "looksSheet": None if looks is None else looks["sheet"]["file"],
    }


# The code-derived grouping of the block's states (Char::UpdateAnimState, Source/char.cpp:701-1666; names from
# Char_Anim_state / Char_B4_state in Source/enums.hpp and Source/char_anim_state_more.hpp). Each entry is
# (label, offset, frames, note); used by the one common atlas image (atlas_ped_all.png) and its description.
ATLAS_SECTIONS = [
    ("CHÓD I BIEG  (Walking_0 / Running_1)", [
        ("Walking_0 — chód, bez broni", 0, 8, "mAnimationFrame 0..7; też 0..7 przy bDoorOffsetLarge (auta)"),
        ("Running_1 — bieg, bez broni", 8, 8, "mAnimationFrame 0..7"),
        ("Walking_0 — chód z bronią", 37, 8, "weapon_ofs = 37 (broń nie-miotana)"),
        ("Running_1 — bieg z bronią", 45, 8, "weapon_ofs 37 + 8"),
        ("Walking_0 — mCharState == 0", 143, 6, "Char_B4_state::Unknown_0 (0), 6 klatek"),
        ("Running_1 — mCharState == 0", 135, 6, "Char_B4_state::Unknown_0 (0), 6 klatek"),
    ]),
    ("STANIE  (Standing_2 / Unknown_3)", [
        ("Standing_2 — stanie", 53, 4, "mAnimationFrame 0..3"),
        ("Standing_2 — bAttacking (celowanie/blok) i Unknown_3", 139, 1, "jedna klatka +139"),
        ("Standing_2 — palenie (mCharState == Smoking_35)", 57, 8, "smoke_ofs = 4: 53 + 4 + mAnimationFrame 0..7"),
    ]),
    ("WALKA  (Punching_4)", [
        ("Punching_4 — cios w miejscu", 115, 8, "mVelocity == 0; też rzut granatem / mołotowem"),
        ("Punching_4 — cios w ruchu", 123, 8, "mVelocity > 0"),
    ]),
    ("SKOK  (Jumping_5)", [
        ("Jumping_5 — skok", 16, 9, "mAnimationFrame 0..8; 8 = lądowanie: sprite +23 i powrót do Standing_2"),
    ]),
    ("POJAZDY  (Entering_Car_6 / Carjacking_9 / Exiting_Car_7 / Getting_pulled_out_of_car_8)", [
        ("Carjacking — frames 0..3 (drzwi)", 24, 4, "newId = 24 + mAnimationFrame"),
        ("Carjacking — frames 4..7 (wsiadanie)", 32, 4, "newId = 28 + mAnimationFrame (4..7)"),
        ("Carjacking — frames 9..12 (wyciąganie kierowcy)", 28, 4, "carjack_pulling_out_9: 19 + mAnimationFrame (9..12)"),
        ("Carjacking / Exit — bDoorOffsetLarge", 0, 8, "klatki chodu 0..7 (newId = baseId + mAnimationFrame)"),
        ("Exiting_Car_7 — frames 0..3 (wysiadanie)", 33, 4, "kolejno 36, 35, 34, 33 dla mAnimationFrame 0..3"),
        ("Exiting_Car_7 — frames 4..7", 28, 4, "newId = 24 + mAnimationFrame (4..7)"),
        ("Getting_pulled_out_of_car_8", 36, 1, "zawsze klatka +36"),
    ]),
    ("UPADEK I ŚMIERĆ", [
        ("Knocked_Down_Hit_Front_15", 65, 8, "Hit_From_Front_33; koniec: Lying_Pose_19 lub 13 (+72)"),
        ("Knocked_Down_Hit_Behind_16", 73, 8, "Hit_From_Behind_34; koniec: Lying_Pose_14 (80), 19 (156), 20 (157)"),
        ("Normal_Fall_11 / Lethal_Fall_12 — upadek", 81, 17, "mAnimationFrame 0..16; Lethal_Fall od 14"),
        ("Lying_On_Floor_10 / Lying_Pose_13", 72, 1, "klatka +72"),
        ("Lying_Pose_14", 80, 1, "klatka +80"),
        ("Lying_Pose_19", 156, 1, "klatka +156"),
        ("Lying_Pose_20", 157, 1, "klatka +157"),
        ("Charred_Corpse_21 — zwęglone zwłoki", 155, 1, "po Electrocuted_17 albo śmierci w ogniu"),
    ]),
    ("PRĄD  (Electrocuted_17)", [
        ("Electrocuted_17 — porażenie prądem", 151, 5, "mAnimationFrame 0..4; 1..4 SetPaletteSprites, klatka 0 bez zmiany palety"),
    ]),
    ("NIEUŻYWANE KLATKI  (żaden stan w Char::UpdateAnimState ich nie wskazuje)", [
        ("—", 98, 17, "luka 98..114"),
        ("—", 131, 4, "luka 131..134"),
        ("—", 141, 2, "luka 141..142"),
        ("—", 149, 2, "luka 149..150"),
    ]),
]


def _font_paths():
    return ("/usr/share/fonts/liberation/LiberationSans-Regular.ttf",
            "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
            "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf")


def _font(size, bold=False):
    from PIL import ImageFont
    paths = list(_font_paths())
    if bold:
        paths = [p.replace("-Regular", "-Bold") for p in paths] + paths
    for path in paths:
        try:
            return ImageFont.truetype(path, size)
        except Exception:
            continue
    return ImageFont.load_default()


def _fit(draw, text, fnt, max_w):
    if draw.textlength(text, font=fnt) <= max_w:
        return text
    while text and draw.textlength(text + "…", font=fnt) > max_w:
        text = text[:-1]
    return text + "…"


def write_common_atlas(style, out_path, md_path, scale=2):
    """ONE atlas for every pedestrian: the three bodies × all 53 looks (standing frame) above the states/animations
    grouped from the game code, every row shown for civilian_0, character_1 and cop_2 side by side."""
    block_data = [(name, base, style.read_block(base)) for name, base, _g in BLOCKS]
    crops0 = {name: style.crops(block, 0) for name, _b, block in block_data}
    max_w = max(art.width for crops in crops0.values() for art in crops.values())
    max_h = max(art.height for crops in crops0.values() for art in crops.values())
    cell_w = (max_w + 2) * scale
    cell_h = (max_h + 2) * scale
    margin = 14
    label_w = 500
    gap = 12
    per_row = max(frames for _t, items in ATLAS_SECTIONS for _l, _o, frames, _n in items)
    block_w = per_row * cell_w
    row_h = cell_h + 10
    sec_h = 24
    header_h = 78
    looks_h = 28 + 3 * (cell_h + 14) + 10
    rows_total = sum(sec_h + len(items) * row_h for _t, items in ATLAS_SECTIONS)
    footer_h = 50
    width = margin * 2 + label_w + 3 * block_w + 2 * gap
    height = header_h + looks_h + rows_total + footer_h + 44
    img = Image.new("RGB", (width, height), (22, 24, 28))
    draw = ImageDraw.Draw(img)
    f_title, f_sub, f_sec = _font(19, True), _font(10), _font(13, True)
    f_lab, f_note, f_tiny = _font(11), _font(9), _font(8, True)

    y = 8
    draw.text((margin, y), "GTA2 / reG2-3D — WSPÓLNY ATLAS PIESZYCH: 3 korpusy × 158 klatek × 53 palety", font=f_title,
              fill=(242, 240, 232))
    y += 27
    draw.text((margin, y), "Klatka = baseId + offset + mAnimationFrame (Char::UpdateAnimState, Source/char.cpp:701-1666); "
                           "baseId 0 = civilian_0, 158 = character_1, 316 = cop_2 (158 klatek każdy).", font=f_sub,
              fill=(190, 196, 205))
    y += 14
    draw.text((margin, y), "Palety (looki) remap 0..52 (PALB zbiór 3 = 53): 0..26 nazwane ped_remap_enum (25 = player), "
                           "27..52 palety blokowe (mRemap 27..52).", font=f_sub, fill=(190, 196, 205))
    y += 20

    # --- looks strip: all 53 palettes x 3 bodies (standing frame +53) ---
    draw.rectangle([margin, y, width - margin, y + 20], fill=(46, 64, 92))
    draw.text((margin + 6, y + 2), "LOOKI — 53 palety (remap 0..52), klatka +53 (Standing_2); żółta ramka = remap 25 "
                                   "(ped_remap_player, bohater)", font=f_sec, fill=(238, 242, 250))
    y += 26
    lcell = cell_w
    for name, base, block in block_data:
        draw.text((margin + 2, y + cell_h // 2 - 6), "%s (%d)" % (name, base), font=f_lab, fill=(228, 232, 238))
        w, h, idx, _t = block[base + STAND_OFFSET]
        for r in range(style.remap_count()):
            lut = style.remap_lut(r)
            art = Image.fromarray(lut[idx], "RGBA")
            if scale != 1:
                art = art.resize((w * scale, h * scale), Image.NEAREST)
            cx = margin + 110 + r * lcell
            img.paste(art, (cx + (lcell - art.width) // 2, y + (cell_h - art.height) // 2), art)
            draw.text((cx + 2, y), str(r), font=f_tiny, fill=(200, 206, 215) if r != 25 else (255, 220, 80))
            if r == 25:
                draw.rectangle([cx, y + 11, cx + lcell - 1, y + cell_h - 1], outline=(255, 210, 70))
        y += cell_h + 14
    y += 6

    # --- grouped states/animations, three bodies side by side ---
    for bi, (name, base, _b) in enumerate(block_data):
        hx = margin + label_w + bi * (block_w + gap)
        draw.text((hx + 4, y), "%s (base %d)" % (name, base), font=_font(11, True), fill=(235, 238, 244))
    y += 16
    for title, items in ATLAS_SECTIONS:
        draw.rectangle([margin, y, width - margin, y + 20], fill=(46, 64, 92))
        draw.text((margin + 6, y + 2), title, font=f_sec, fill=(238, 242, 250))
        y += sec_h
        for label, offset, frames, note in items:
            draw.text((margin + 2, y + 1), _fit(draw, label, f_lab, label_w - 8), font=f_lab, fill=(234, 236, 240))
            draw.text((margin + 2, y + 15), "+%d .. +%d  (%d kl.)" % (offset, offset + frames - 1, frames), font=f_note,
                      fill=(150, 200, 255))
            if note:
                draw.text((margin + 2, y + 27), _fit(draw, note, f_note, label_w - 8), font=f_note, fill=(150, 156, 166))
            for bi, (name, base, _b) in enumerate(block_data):
                x0 = margin + label_w + bi * (block_w + gap)
                crops = crops0[name]
                for f in range(frames):
                    art = crops.get(base + offset + f)
                    if art is None:
                        continue
                    if scale != 1:
                        art = art.resize((art.width * scale, art.height * scale), Image.NEAREST)
                    cx = x0 + f * cell_w
                    img.paste(art, (cx + (cell_w - art.width) // 2, y + (cell_h - art.height) // 2), art)
                    draw.text((cx + 2, y + cell_h - 11), "+%d" % (offset + f), font=f_tiny, fill=(110, 120, 135))
            y += row_h

    # --- footer notes ---
    y += 4
    for line in (
            "Uwagi: weapon_ofs = 37 (chód 37..44, bieg 45..52) tylko dla broni nie-miotanej (broń miotana zostaje na klatkach 0..7 / 8..15). "
            "mCharState == 0 (Char_B4_state::Unknown_0) -> 6-klatkowe 143..148 / 135..140. Smoking_35 -> smoke_ofs 4 (57..64).",
            "bDoorOffsetLarge (duże odsunięcie drzwi) w Entering_Car_6/Carjacking_9/Exiting_Car_7 -> klatki chodu 0..7. "
            "Jumping_5: mAnimationFrame 8 rysuje +23 i wraca do Standing_2. Electrocuted_17: klatka 0 bez SetPaletteSprites.",
            "Luki 98..114, 131..134, 141..142, 149..150 (25 klatek) nie są wskazywane przez żaden stan Char::UpdateAnimState. "
            "Initial_18 nie ma brancha -> newId zostaje 0. Pełny opis: atlas_ped_all.md w tym samym folderze."):
        draw.text((margin, y), _fit(draw, line, f_note, width - 2 * margin), font=f_note, fill=(160, 166, 176))
        y += 14
    img.save(out_path)
    write_atlas_description(style, md_path)
    return width, height


def write_atlas_description(style, md_path):
    """The text description of the common atlas: blocks, the code-derived state table, notes and the look names."""
    lines = []
    add = lines.append
    add("# Pełny atlas pieszych — jeden wspólny arkusz (reG2-3D / GTA2)")
    add("")
    add("Źródło klatek: `ste.sty` (`SPRX/SPRG/PPAL/PALX`, palety z `mPedRemap`). Źródło grupowania: "
        "`Char::UpdateAnimState` (`Source/char.cpp:701-1666`), `Char_Anim_state` (`Source/enums.hpp:497`, "
        "`Source/char_anim_state_more.hpp`), `Char_B4_state` (`Source/enums.hpp:471`, `Source/char_b4_state_more.hpp`).")
    add("")
    add("## Korpusy pieszych (`ped_graphic_type`)")
    add("")
    add("| korpus | baseId | ramki |")
    add("| --- | --- | --- |")
    for name, base, graphic in BLOCKS:
        add("| `%s` (`%s`) | %d | %d..%d (158) |" % (name, graphic, base, base, base + SPRITES - 1))
    add("")
    add("Sprite bieżącej ramki: `sprite = baseId + offset + mAnimationFrame`, gdzie `offset` jest z tabeli "
        "poniżej (stałe w `Char::UpdateAnimState`). Blok nie ma kierunków — obrót robi silnik (`Sprite::mRotation`).")
    add("")
    add("## Stany i animacje (pogrupowane wg kodu)")
    add("")
    for title, items in ATLAS_SECTIONS:
        add("### %s" % title)
        add("")
        add("| stan / opis | offset | klatek | zakres | uwagi z kodu |")
        add("| --- | --- | --- | --- | --- |")
        for label, offset, frames, note in items:
            add("| %s | %d | %d | +%d..+%d | %s |" % (label, offset, frames, offset, offset + frames - 1, note))
        add("")
    add("## Uwagi szczegółowe")
    add("")
    add("- `Walking_0` (0): `mCharState == 0` (`Char_B4_state::Unknown_0`) daje `baseId + 143 + mAnimationFrame` "
        "(0..5); inaczej `baseId + weapon_ofs + mAnimationFrame` (0..7 bez broni, 37..44 z bronią). Broń miotana "
        "(mołotow/granat) nie ustawia `weapon_ofs`.")
    add("- `Running_1` (1): `mCharState == 0` -> `baseId + 135 + mAnimationFrame` (0..5); inaczej "
        "`baseId + weapon_ofs + mAnimationFrame + 8` (8..15 bez broni, 45..52 z bronią).")
    add("- `Standing_2` (2): `bAttacking == 1` -> `baseId + 139`; gdy `mCharState == Smoking_35`, `smoke_ofs = 4` i "
        "`53 + 4 + mAnimationFrame` (57..64, 8 klatek); inaczej 53..56 (4 klatki). `Unknown_3` (3) -> `baseId + 139`.")
    add("- `Punching_4` (4): `mVelocity > 0` -> `123 + mAnimationFrame` (123..130); inaczej `115 + mAnimationFrame` "
        "(115..122). Ten sam stan gra rzut granatem/mołotowem (`bThrowWeapon`).")
    add("- `Jumping_5` (5): `16 + mAnimationFrame` (0..8 -> 16..24). Przy `mAnimationFrame == 8` (lądowanie) ustawia "
        "`landId = baseId + 23`, przechodzi w `Standing_2` i rysuje tę klatkę.")
    add("- `Entering_Car_6` (6) i `Carjacking_9` (9): `mAnimationFrame` 0..3 -> `24 + n` (24..27), 4..7 -> `28 + n` "
        "(32..35), 9..12 (wyciąganie kierowcy, `carjack_pulling_out_9`) -> `19 + n` (28..31). Gdy "
        "`mFlagsBf.bDoorOffsetLarge` (duże odsunięcie drzwi), wszystkie 0..7 rysują `baseId + mAnimationFrame` "
        "(klatki chodu 0..7). `case 8` kończy wsiadanie (stan jazdy, bez sprite'a).")
    add("- `Exiting_Car_7` (7): `mAnimationFrame` 0..3 -> `36, 35, 34, 33` (po jednej klatce, `frame_limit = 3`); "
        "4..7 -> `24 + n` (28..31); z `bDoorOffsetLarge` -> `baseId + mAnimationFrame` (0..7).")
    add("- `Getting_pulled_out_of_car_8` (8): zawsze `baseId + 36`.")
    add("- `Knocked_Down_Hit_Front_15` (15): `65 + mAnimationFrame` (0..7); kończy w `Lying_Pose_19` (156) lub "
        "`Lying_Pose_13` (+72). `Knocked_Down_Hit_Behind_16` (16): `73 + mAnimationFrame` (0..7); kończy w "
        "`Lying_Pose_14` (80), `Lying_Pose_19` (156) lub `Lying_Pose_20` (157).")
    add("- `Normal_Fall_11` (11) / `Lethal_Fall_12` (12): `81 + mAnimationFrame` (0..16 -> 81..97); od klatki 14 stan "
        "przechodzi w `Lethal_Fall_12` (obrażenia co klatkę).")
    add("- `Lying_On_Floor_10` (10) i `Lying_Pose_13` (13) -> +72; `Lying_Pose_14` (14) -> +80; `Lying_Pose_19` (19) "
        "-> +156; `Lying_Pose_20` (20) -> +157; `Charred_Corpse_21` (21) -> +155.")
    add("- `Electrocuted_17` (17): `151 + mAnimationFrame` (0..4 -> 151..155); dla `mAnimationFrame != 0` woła "
        "`SetPaletteSprites()`, klatka 0 zostaje na palecie, jaką ma sprite (renderer czyta look w `ped_remaps_4`).")
    add("- `Initial_18` (18, stan z konstruktora) nie ma `case` w `UpdateAnimState`, więc `newId` zostaje 0.")
    add("- Klatki nieużywane: 98..114 (17), 131..134 (4), 141..142 (2), 149..150 (2) — razem 25.")
    add("")
    add("## Looki (remap 0..52, 53 palety: `PALB` zbiór 3)")
    add("")
    add("| remap | nazwa | remap | nazwa | remap | nazwa |")
    add("| --- | --- | --- | --- | --- | --- |")
    names = [remap_name(r) for r in range(style.remap_count())]
    n = len(names)
    rows = (n + 2) // 3
    for i in range(rows):
        cells = []
        for k in range(3):
            idx = i + k * rows
            cells.append(("r%d `%s`" % (idx, names[idx])) if idx < n else "")
        add("| %s |" % " | ".join(cells))
    add("")
    add("0..26 to nazwane `ped_remap_enum`; 25 = `ped_remap_player` (bohater); 27..52 to palety blokowe, które gra "
        "podaje jako `mRemap` 27..52.")
    add("")
    add("## Arkusz `atlas_ped_all.png`")
    add("")
    add("- Górna sekcja: 53 looki × 3 korpusy, klatka +53 (`Standing_2`), ponumerowane remapy (żółta ramka = 25).")
    add("- Tabela: wiersze = pogrupowane stany/animacje z kodu, w każdej komórce 3 bloki obok siebie: "
        "`civilian_0 (0)`, `character_1 (158)`, `cop_2 (316)`; nad każdą klatką jej offset (`+N`).")
    add("- Kolory klatek: paleta remap 0 (bazowa) dla wszystkich trzech korpusów.")
    add("")
    add("Generator (samodzielny): `04_ped_atlas.py --sty ste.sty --out <katalog>` — pisze ten arkusz, opis oraz "
        "dodatkowo pełne arkusze per korpus i `looks/remap_00..52.png` (158 klatek w każdej palecie).")
    add("")
    open(md_path, "w", encoding="utf-8").write("\n".join(lines) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--sty", default="ste.sty", help="style file (ste.sty/wil.sty/bil.sty or a path)")
    parser.add_argument("--out", required=True, help="output folder for the whole ped atlas")
    parser.add_argument("--scale", type=int, default=4, help="scale of the block labelled/anims sheets (default 4)")
    parser.add_argument("--hero-scale", type=int, default=8, help="scale of the hero sheets (default 8)")
    args = parser.parse_args()
    style_path = pa.resolve_style(args.sty)
    if not style_path:
        parser.error("style file not found: %s" % args.sty)
    style = Style(style_path)
    os.makedirs(args.out, exist_ok=True)

    summary = {"style": os.path.basename(style_path), "remapCount": style.remap_count(),
               "looks": {str(r): remap_name(r) for r in range(style.remap_count())}, "blocks": {}}

    name, base, graphic, remap = HERO
    hero_dir = os.path.join(args.out, name)
    summary["blocks"][name] = write_block(style, style.read_block(base), base, hero_dir, remap, args.hero_scale,
                                          "hero", graphic, None, include_looks=False)
    print("hero: %d frames, remap %d -> %s" % (summary["blocks"][name]["frames"], remap, hero_dir))

    for name, base, graphic in BLOCKS:
        block = style.read_block(base)
        out_dir = os.path.join(args.out, name)
        summary["blocks"][name] = write_block(style, block, base, out_dir, 0, args.scale, name, graphic, None,
                                              include_looks=True)
        print("%s: %d frames, %d looks -> %s" % (name, summary["blocks"][name]["frames"],
                                                style.remap_count(), out_dir))

    common = write_common_atlas(style, os.path.join(args.out, "atlas_ped_all.png"),
                                os.path.join(args.out, "atlas_ped_all.md"), scale=2)
    print("common atlas: atlas_ped_all.png %dx%d + atlas_ped_all.md" % common)
    summary["commonAtlas"] = {"image": "atlas_ped_all.png", "description": "atlas_ped_all.md",
                              "sections": [{"title": t, "rows": [{"label": l, "offset": o, "frames": f, "note": n}
                                                                  for l, o, f, n in items]}
                                           for t, items in ATLAS_SECTIONS]}
    summary["animations"] = [{"offset": s, "frames": f, "name": n} for s, f, n in pa.ANIMATIONS]
    summary["unusedRuns"] = [{"offset": s, "frames": f, "name": n} for s, f, n in pa.unused_runs()]
    summary["framesPerBlock"] = SPRITES
    with open(os.path.join(args.out, "manifest.json"), "w", encoding="utf-8") as handle:
        json.dump(summary, handle, indent=1)
    print("manifest -> %s" % os.path.join(args.out, "manifest.json"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
