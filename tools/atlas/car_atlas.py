#!/usr/bin/env python3
"""Four vehicle atlases from the game's own car sprites: the default paint, the paint variants, the doors and the damage.

The art is read straight from the game's style file (`ste.sty`; `wil.sty` and `bil.sty` carry the same sprite pages
and differ only in the district palettes): `SPRX`/`SPRG` (the car sprites' pixel indices), `PPAL`/`PALX`/`SPRB`/`PALB`
(the palettes and the `sprites_2` / `car_remaps_3` bases), `DELX`/`DELS` (the sprite deltas the game patches over a
car sprite) and `CARI` (the car table, read as `gtx_0x106C::BuildCarInfoContainer`, Source/gtx_0x106C.cpp:355). Every
base sprite and every door frame the tool draws is byte-identical to the running game's own dump
(`REG2_3D_DUMPATLAS`: `atlas_car.*`, `atlas_car_open.*`), which is how the reader was checked. Names come from
`tools/cars/vehicle_types.py`:

  atlas_pojazdy.png             every car of the game (83 models) in its **default paint** — the sprite in its own
                                palette (`sprites_2`, `car_<sprite>_p2_r0`): what `Sprite::SetPaletteSprites()`
                                (Source/sprite.hpp:346) shows.
  atlas_pojazdy_lakiery.png     only the cars that have paint variants (`car_info::num_remaps > 0`): the default cell
                                first, then every entry of `car_info::remap[]` — the palettes `Car::AssignRandomRemap`
                                (Source/Car.cpp:2228) paints traffic with. A remap indexes `car_remaps_3` (`PALB` set 2:
                                37 palettes; `GetTruePalette(car_remaps_3, r)` = 3081 + r =
                                `car_<sprite>_p3081..3117_r<r>`).
  atlas_pojazdy_drzwi.png       every car with doors (68 models, 170 doors): frame 0 = the closed body, frames 1..4 =
                                the door-opening frames `Car_Door::AnimateOpening` sets — bit `kDoorFirstDeltaIdx[d] +
                                f - 1` of `CarDeltaBitsEnum` (`kDoorFirstDeltaIdx = {7, 24, 11, 28}` for doors 0..3,
                                Source/Car_10.cpp); doors 1 and 3 are the mirrored art of doors 0 and 2 (bits 22..31
                                apply slot bit-17 mirrored, `DamageAreaFlags::ApplyDamageDeltas`).
  atlas_pojazdy_uszkodzenia.png the 72 cars whose sprite carries damage deltas: the base, the five damage bits
                                (`CarDeltaBitsEnum` 0..4 = delta slots 0..4: bits 0..3 the four body corners, 4 the
                                windscreen) and all five at once (mask 0x1F, applied in ascending order as the game does).

Each atlas is written as `<run>.png`, `<run>.md` (description and tables with the code references) and `<run>.json`
(every placed rectangle and the mapping tables).

    python3 tools/atlas/car_atlas.py --sty ste.sty --out "/mnt/Storage/Games/GTA 2/tmp/atlas-pojazdy"
    python3 tools/atlas/car_atlas.py --sty ste.sty --out /tmp/car-atlas --scale 3 --which doors
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import argparse
import json
import os
import re
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import argparse
import json
import os
import struct
import sys

from PIL import Image, ImageDraw

import player_atlas as pa
import vehicle_types
import weapon_atlas as wa

BG = wa.BG
HEAD = wa.HEAD
TXT = wa.TXT
SUB = wa.SUB
DIM = wa.DIM
FOOT = wa.FOOT
CYA = wa.CYA
GRN = wa.GRN

MARGIN = 16
ROW_GAP = 8
GAP_X = 10
TARGET_WIDTH = 1440
DEFAULT_ATLAS = "atlas_pojazdy"
VARIANTS_ATLAS = "atlas_pojazdy_lakiery"
DOORS_ATLAS = "atlas_pojazdy_drzwi"
DAMAGE_ATLAS = "atlas_pojazdy_uszkodzenia"
BASE_PALETTE = 2  # sprites_2 — the sprite's own palette (`p2_r0` in the dump)
DOORS_SPEC = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))),
                          "tools", "specs", "cars", "doors.json")
WARN = (235, 140, 120)

# Car_Door::AnimateOpening (Source/Car_10.cpp): kDoorFirstDeltaIdx_61A808 for doors 0..3, four frames each.
DOOR_FIRST_BITS = (7, 24, 11, 28)
DOOR_FRAME_COUNT = 4
MIRRORED_BIT = 22   # mask bits 22..31 apply delta slot bit - 17 mirrored (DamageAreaFlags::ApplyDamageDeltas)
MIRROR_OFFSET = 17
# Car_Door::Service: frame 1 shows on tick 5, then every 3 ticks (8, 11, 14).
DOOR_FRAME_TICKS = (5, 8, 11, 14)
DOOR_SIDE_PL = {"right": "prawa", "left": "lewa", "rear": "tył"}
DOOR_KIND_PL = {"swing": "uchylne", "lift": "podnoszone", "slide": "przesuwne", "rear-swing": "tylne 2 skrzydła",
                "ramp": "rampa", "hatch": "właz", "none": "brak artu"}
# CarDeltaBitsEnum 0..4 (Source/enums.hpp:7-11) — the damage bits, delta slot = bit (bits 0..21 are not mirrored).
# The sprite's front is at the bottom: the top rows are the rear, the picture's left half the car's right side.
DAMAGE_BITS = (
    (0, "tył-prawy", "TopLeftDamage_0"),
    (1, "tył-lewy", "TopRightDamage_1"),
    (2, "przód-lewy", "BottomRightDamage_2"),
    (3, "przód-prawy", "BottomLeftDamage_3"),
    (4, "szyba", "WindshieldDamage_4"),
)


def load_fonts():
    return (wa._font(20, True), wa._font(11), wa._font(14, True), wa._font(11, True), wa._font(10), wa._font(8, True))


# ---- the car art straight from the style file -------------------------------------------------------------------
def _read_deltas(delx, dels):
    """The `DELX`/`DELS` chunks: true sprite index -> (slot count, slot lengths, (store offset, length) per slot).

    `delta_entry` (Source/gtx_0x106C.hpp:63): s16 which sprite, u8 slot count, pad, s16 length per slot. The lengths
    are `sprite_delta::mLen` and accumulate into the `DELS` store (`gtx_0x106C::load_delx`,
    Source/gtx_0x106C.cpp:419) — `get_delta(sprite, slot)` returns the bytes at that offset when the length is not 0.
    """
    table = {}
    pos = 0
    total = 0
    while pos < len(delx):
        which, count, _pad = struct.unpack_from("<hBB", delx, pos)
        lens = struct.unpack_from("<%dh" % count, delx, pos + 4)
        slots = []
        off = total
        for length in lens:
            slots.append((off, length))
            off += length
        table[which] = (count, lens, slots)
        total += sum(lens)
        pos += 4 + 2 * count
    return table


def _parse_cars(cari):
    """The style's `CARI` chunk: one record per car (model -> sprite, table w/h, num_remaps, remap[], doors).

    `car_info` (Source/gtx_0x106C.hpp:98): 14 bytes of header, then `num_remaps` remap bytes, then `num_doors` and
    `num_doors` `door_info {rx, ry}` records — the record's size is what `BuildCarInfoContainer`
    (Source/gtx_0x106C.cpp:355) walks. The raw `sprite` byte is a flag (1 = this car starts a new sprite); the sprite
    index is the running count, exactly as the loader computes it (`total_sprite += last; last = sprite; sprite =
    total_sprite`).
    """
    pos = 0
    total_sprite = 0
    last_sprite = 0
    cars = []
    while pos < len(cari):
        model, sprite, w, h, num_remaps = struct.unpack_from("<5B", cari, pos)
        remaps = list(cari[pos + 14:pos + 14 + num_remaps])
        num_doors = cari[pos + 14 + num_remaps]
        doors = []
        for d in range(num_doors):
            rx, ry = struct.unpack_from("<bb", cari, pos + 15 + num_remaps + 2 * d)
            doors.append((rx, ry))
        pos += 14 + num_remaps + 1 + 2 * num_doors
        if sprite:
            total_sprite += last_sprite
            last_sprite = sprite
        cars.append({"model": model, "sprite": total_sprite, "w": w, "h": h,
                     "num_remaps": num_remaps, "remaps": remaps, "doors": doors})
    return cars


class StyleArt:
    """The car art from a GBST style file: sprite pixels (`SPRX`/`SPRG`), palettes (`PPAL`/`PALX`/`SPRB`/`PALB`),
    the sprite deltas (`DELX`/`DELS`) and the car table (`CARI`).

    `car_base` / `sprite_pal_base` / `remap_base` are the `virtual_offsets` bases (Source/gtx_0x106C.cpp:126): the
    car bank starts at true sprite `car_base`, the sprite's own palette (`sprites_2`) is `sprite_pal_base` + the true
    sprite index, and the paint remaps (`car_remaps_3`, `remap_count` palettes) start at `remap_base`.
    """

    def __init__(self, style_path):
        self.path = style_path
        chunks = pa.sty_chunks(style_path)
        for tag in ("SPRX", "SPRG", "PPAL", "PALX", "SPRB", "PALB", "DELX", "DELS", "CARI"):
            if tag not in chunks:
                raise SystemExit("%s: no %s chunk" % (style_path, tag))
        sprb = struct.unpack_from("<6H", chunks["SPRB"])
        palb = struct.unpack_from("<8H", chunks["PALB"])
        spr_bases = pa.virtual_offsets(sprb)
        pal_bases = pa.virtual_offsets(palb)
        self.car_base = spr_bases[0]
        self.car_count = int(sprb[0])
        self.sprite_pal_base = pal_bases[1]
        self.remap_base = pal_bases[2]
        self.remap_count = int(palb[2])
        self.palx = struct.unpack("<%dH" % (len(chunks["PALX"]) // 2), chunks["PALX"])
        self.ppal = chunks["PPAL"]
        self.sprg = np.frombuffer(chunks["SPRG"], dtype=np.uint8)
        self.sprx = [struct.unpack_from("<IBBH", chunks["SPRX"], i * 8)
                     for i in range(len(chunks["SPRX"]) // 8)]
        self.dels = chunks["DELS"]
        self.delta_table = _read_deltas(chunks["DELX"], self.dels)
        self.cars = _parse_cars(chunks["CARI"])
        self._luts = {}
        self._pixels = {}
        self._rendered = {}

    def lut(self, phys):
        """256 x 4 RGBA table of a physical palette: `PPAL` holds 64 palettes a 64 KB page, 4 bytes an entry, and
        index 0 is the transparent paper the sprites are drawn on."""
        if phys not in self._luts:
            base = (phys // 64) * 65536 + (phys % 64) * 4
            out = np.zeros((256, 4), dtype=np.uint8)
            ppal = self.ppal
            for i in range(1, 256):
                pos = base + i * 64 * 4
                out[i] = (ppal[pos + 2], ppal[pos + 1], ppal[pos], 255)
            self._luts[phys] = out
        return self._luts[phys]

    def own_palette(self, true_idx):
        return self.palx[self.sprite_pal_base + true_idx]

    def remap_palette(self, remap):
        return self.palx[self.remap_base + remap]

    def pixels(self, sprite):
        """The car sprite's raw 8-bit indices in 256-byte rows (`SPRX` entry: pointer, width, height), its true
        index, width and height (`pa.load_style` reads the ped pages the same way)."""
        if sprite not in self._pixels:
            true_idx = self.car_base + sprite
            ptr, width, height, _pad = self.sprx[true_idx]
            page = ptr // 65536
            x0 = ptr % 256
            y0 = (ptr // 256) % 256
            rows = self.sprg[page * 65536:(page + 1) * 65536].reshape(256, 256)
            idx = np.zeros((height, 256), dtype=np.uint8)
            idx[:, :width] = rows[y0:y0 + height, x0:x0 + width]
            self._pixels[sprite] = (idx, true_idx, width, height)
        return self._pixels[sprite]

    def delta(self, true_idx, slot):
        """The delta store bytes of one slot (None when the sprite has no such slot or the slot is empty)."""
        entry = self.delta_table.get(true_idx)
        if not entry or slot < 0 or slot >= entry[0]:
            return None
        off, length = entry[2][slot]
        return None if length == 0 else self.dels[off:off + length]

    @staticmethod
    def apply_delta(flat, data, width, mirrored=False):
        """`sprite_delta::ApplyToPixels` / `ApplyMirroredToPixels` (Source/gtx_0x106C.cpp:1193 / 1237): each run is a
        u16 offset from the end of the previous run, a u8 length and that many index bytes. The mirrored form walks
        the row from the right (`pDst = pArray - 1 + width`), counting the low offset byte twice with a 0x200 wrap."""
        p = 0
        pos = -1 + width if mirrored else 0
        while p < len(data):
            off = data[p] | (data[p + 1] << 8)
            length = data[p + 2]
            if mirrored:
                col2 = (off & 0xFF) << 1
                pos += (off - col2) + (0x200 if col2 >= 0x100 else 0)
                p += 3
                for _ in range(length):
                    flat[pos] = data[p]
                    p += 1
                    pos -= 1
            else:
                pos += off
                flat[pos:pos + length] = np.frombuffer(data, dtype=np.uint8, count=length, offset=p + 3)
                pos += length
                p += 3 + length
        return flat

    def render(self, sprite, palette, deltas=()):
        """The car sprite as an RGBA crop: its index rows through `palette` (a physical palette index — own_palette
        or remap_palette) after each `(slot, mirrored)` delta was patched in, in order — the way
        `DamageAreaFlags::ApplyDamageDeltas` (Source/sprite.cpp:360) walks the mask bits."""
        idx, true_idx, width, height = self.pixels(sprite)
        flat = idx.reshape(-1).copy()
        for slot, mirrored in deltas:
            data = self.delta(true_idx, slot)
            if data is not None:
                self.apply_delta(flat, data, width, mirrored)
        out = self.lut(palette)[flat.reshape(height, 256)]
        out[:, width:] = 0
        return Image.fromarray(out, "RGBA").crop((0, 0, width, height))


class CarPage:
    """The `car_<sprite>_p<pal>_r<remap>` names the first two atlases are written in, drawn from the style:
    `p2_r0` is the sprite's own palette (`sprites_2`) and `p3081+r` the `car_remaps_3` palette r — the names the
    running game's dump uses (`atlas_car`: `car_2` page, `p2_r0` base sprites and `p3081..p3117` remapped ones)."""

    NAME = re.compile(r"^car_(\d+)_p(\d+)_r(\d+)$")

    def __init__(self, art):
        self.art = art
        self._crops = {}

    def _parse(self, name):
        m = self.NAME.match(name)
        if not m:
            raise ValueError(name)
        sprite, palette, remap = int(m.group(1)), int(m.group(2)), int(m.group(3))
        if sprite >= self.art.car_count:
            raise ValueError("%s: the car bank has %d sprites" % (name, self.art.car_count))
        if palette == BASE_PALETTE:
            phys = self.art.own_palette(self.art.car_base + sprite)
        elif palette == self.art.remap_base + remap:
            phys = self.art.remap_palette(remap)
        else:
            raise ValueError("%s: palette %d is neither sprites_2 nor car_remaps_3" % (name, palette))
        return sprite, phys

    def has(self, name):
        try:
            self._parse(name)
        except ValueError:
            return False
        return True

    def crop(self, name):
        if name not in self._crops:
            sprite, phys = self._parse(name)
            self._crops[name] = self.art.render(sprite, phys)
        return self._crops[name]

    def size(self, name):
        sprite, _phys = self._parse(name)
        return self.art.pixels(sprite)[2], self.art.pixels(sprite)[3]


def car_name(model):
    entry = vehicle_types.VEHICLES.get(model)
    return entry[0] if entry else ("car_%d" % model)


def base_sprite_name(sprite):
    return "car_%03d_p%d_r0" % (sprite, BASE_PALETTE)


def remap_sprite_name(sprite, remap_base, remap):
    return "car_%03d_p%d_r%d" % (sprite, remap_base + remap, remap)


# ---- the sheet ---------------------------------------------------------------------------------------------------
class Sheet:
    def __init__(self, width, height, fonts):
        self.width = width
        self.image = Image.new("RGB", (width, height), BG)
        self.draw = ImageDraw.Draw(self.image)
        self.rects = []
        (self.f_title, self.f_sub, self.f_sec, self.f_lab, self.f_note, self.f_tiny) = fonts

    def text(self, xy, s, font, fill, max_w=None):
        if max_w is not None:
            s = wa._fit(self.draw, s, font, max_w)
        self.draw.text(xy, s, font=font, fill=fill)

    def centered(self, cx, y, s, font, fill):
        self.draw.text((cx - self.draw.textlength(s, font=font) / 2.0, y), s, font=font, fill=fill)

    def place(self, art, x, y, scale, record):
        if scale != 1:
            art = art.resize((art.width * scale, art.height * scale), Image.NEAREST)
        self.image.paste(art, (x, y), art)
        r = dict(record)
        r.update(x=x, y=y, w=art.width, h=art.height)
        self.rects.append(r)


def header_height(lines, subtitle=True):
    return 8 + 28 + len(lines) * 14 + 8 + 28 + (16 if subtitle else 0) + 4


def draw_header(sheet, title, lines, section_title, section_sub=None):
    m = MARGIN
    y = 8
    sheet.text((m, y), title, sheet.f_title, TXT, max_w=sheet.width - 2 * m)
    y += 28
    for line in lines:
        sheet.text((m, y), line, sheet.f_sub, SUB, max_w=sheet.width - 2 * m)
        y += 14
    y += 8
    sheet.draw.rectangle([m, y, sheet.width - m, y + 24], fill=HEAD)
    sheet.text((m + 8, y + 3), section_title, sheet.f_sec, (238, 242, 250), max_w=sheet.width - 2 * m - 16)
    y += 28
    if section_sub:
        sheet.text((m + 2, y), section_sub, sheet.f_sub, SUB, max_w=sheet.width - 2 * m - 4)
        y += 16
    return y + 4


def draw_footer(sheet, lines, y):
    for line in lines:
        sheet.text((MARGIN, y), line, sheet.f_note, FOOT, max_w=sheet.width - 2 * MARGIN)
        y += 14
    return y


def shared_sprites(cars):
    """Sprites used by more than one car model: sprite -> [model ids]."""
    groups = {}
    for car in cars:
        groups.setdefault(car["sprite"], []).append(car["model"])
    return {sprite: models for sprite, models in sorted(groups.items()) if len(models) > 1}


# ---- atlas 1: every car, default paint ---------------------------------------------------------------------------
def build_default_atlas(page, cars, out_png, scale):
    fonts = load_fonts()
    names = [base_sprite_name(c["sprite"]) for c in cars]
    missing = [n for n in names if not page.has(n)]
    if missing:
        raise SystemExit("missing sprite(s) in atlas_car: %s" % ", ".join(missing[:10]))
    max_w = max(page.size(n)[0] for n in names)
    cell_w = max_w * scale + GAP_X
    cols = max(1, (TARGET_WIDTH - 2 * MARGIN + GAP_X) // cell_w)
    rows = [cars[i:i + cols] for i in range(0, len(cars), cols)]
    label_h = 38
    row_art_h = [max(page.size(base_sprite_name(c["sprite"]))[1] for c in row) * scale for row in rows]

    n_shared = len(shared_sprites(cars))
    title = "GTA2 / reG2-3D — ATLAS POJAZDÓW: WSZYSTKIE AUTA, DOMYŚLNY LAKIER"
    lines = [
        "Źródło: plik stylu (SPRG/SPRX = piksele, PPAL/PALX = palety, CARI = tabela aut; wil/bil.sty mają te same "
        "sprite'y) — te same piksele co zrzut REG2_3D_DUMPATLAS; nazwy: tools/cars/vehicle_types.py (model → enum, "
        "nyc.gci).",
        "Domyślny lakier = paleta własna sprite'a (sprites_2, p2_r0) — to, co gra pokazuje po Sprite::SetPaletteSprites() "
        "(Source/sprite.hpp:346); warianty lakieru każdego auta są w atlas_pojazdy_lakiery.png.",
        "Numer przy nazwie = indeks modelu w tabeli aut gry (car_model_enum; sloty 9, 15, 20, 43 nieużywane). "
        "Auta dzielące sprite (%d grupy: Eddy / Special Agent Car, Hot Dog Van + Hot Dog Dummy 1..4, TV Van / Van) "
        "mają ten sam obraz." % n_shared,
    ]
    section_title = ("1. WSZYSTKIE POJAZDY — %d MODELI, DOMYŚLNY LAKIER: paleta własna sprite'a (p2_r0)"
                     % len(cars))
    section_sub = ("Pod obrazem: numer i nazwa modelu, indeks sprite'a w banku car_2 (car_<sprite>) i rozmiar w tabeli "
                   "car_info (px); 20 wariantów = liczba wariantów lakieru (car_info::num_remaps).")
    footer = [
        "Sprite'y 77..511 banku car_2 to drobny art (18×16, 20×24…), którego tabela car_info nie używa — żaden "
        "z 83 modeli nie ma sprite'u spoza 0..76. Tło sprite'ów jest przezroczyste (indeks 0 palety).",
        "Pełna tabela (model ↔ nazwa ↔ sprite ↔ rozmiar ↔ liczba wariantów) w atlas_pojazdy.md obok; prostokąty "
        "w atlasie i źródła w atlas_pojazdy.json.",
        "Generator: tools/atlas/car_atlas.py --sty <plik .sty> --out <katalog> [--scale N] [--which "
        "cars|variants|doors|damage].",
    ]
    width = 2 * MARGIN + cols * cell_w
    height = (header_height(lines, True)
              + sum(h + label_h + ROW_GAP for h in row_art_h)
              + 6 + len(footer) * 14 + 8)
    sheet = Sheet(width, height, fonts)
    y = draw_header(sheet, title, lines, section_title, section_sub)

    for r, row in enumerate(rows):
        art_h = row_art_h[r]
        for i, car in enumerate(row):
            x = MARGIN + i * cell_w
            sprite_name = base_sprite_name(car["sprite"])
            art = page.crop(sprite_name)
            aw, ah = art.size
            px = x + (cell_w - GAP_X - aw * scale) // 2
            py = y + (art_h - ah * scale) // 2
            sheet.place(art, px, py, scale, {
                "group": "car_default", "car": car["model"], "name": car_name(car["model"]),
                "sprite": car["sprite"], "sprite_name": sprite_name,
                "table_px": [car["w"], car["h"]], "art_px": [aw, ah],
                "palette": BASE_PALETTE, "remap": 0})
            ly = y + art_h + 4
            sheet.text((x + 2, ly), "#%d %s" % (car["model"], car_name(car["model"])), sheet.f_lab, TXT,
                       max_w=cell_w - 6)
            sheet.text((x + 2, ly + 16), "sprite %d · %d×%d px" % (car["sprite"], car["w"], car["h"]),
                       sheet.f_note, DIM, max_w=cell_w - 6)
        y += art_h + label_h + ROW_GAP

    draw_footer(sheet, footer, y + 6)
    sheet.image.save(out_png)
    manifest = {
        "image": os.path.basename(out_png), "width": width, "height": height, "scale": scale,
        "sources": {"sprites": "style file SPRG/SPRX + PPAL/PALX (sprites_2 p2_r0 as the dump's atlas_car)",
                    "carTable": "CARI chunk of the style file; names tools/cars/vehicle_types.py"},
        "carCount": len(cars),
        "sharedSprites": [{"sprite": s, "cars": models} for s, models in shared_sprites(cars).items()],
        "cars": [dict(car=c["model"], name=car_name(c["model"]), sprite=c["sprite"], table_px=[c["w"], c["h"]],
                      spriteName=base_sprite_name(c["sprite"]), variantCount=c["num_remaps"])
                 for c in cars],
        "rects": sheet.rects,
    }
    with open(out_png[:-4] + ".json", "w", encoding="utf-8") as handle:
        json.dump(manifest, handle, indent=1)
    return width, height


def write_default_description(md_path, page, cars):
    lines = []
    add = lines.append
    add("# Atlas pojazdów — wszystkie auta w domyślnym lakierze (reG2-3D / GTA2)")
    add("")
    add("Piksele: plik stylu gry (`ste/wil/bil.sty` mają identyczne strony sprite'ów, różnią się paletami dzielnic; "
        "domyślnie `ste.sty`): `SPRG`/`SPRX` = indeksy pikseli, `PPAL`/`PALX` = palety — dokładnie te same piksele co "
        "zrzut `REG2_3D_DUMPATLAS` (`atlas_car.rgba`/`.json`, typ `car_2`). Paleta własna sprite'a (`sprites_2`, "
        "`p2_r0`); w atlasie sprite'y są na ciemnym tle, tło sprite'ów jest przezroczyste.")
    add("")
    add("Tabela aut: chunk `CARI` pliku stylu (`ste/wil/bil.sty` — identyczny we wszystkich trzech), czytany jak "
        "`gtx_0x106C::BuildCarInfoContainer` (`Source/gtx_0x106C.cpp:355`); nazwy modeli: `tools/cars/vehicle_types.py` "
        "(model → `car_model_enum` z `Source/enums.hpp`, nazwy z `data/nyc.gci`).")
    add("")
    add("**Domyślny lakier** to paleta własna sprite'a (`sprites_2`, `p2_r0` w zrzucie) — wygląd po "
        "`Sprite::SetPaletteSprites()` (`Source/sprite.hpp:346`), czyli baza sprite'a z banku `car_2` przed nałożeniem "
        "palety lakieru. Warianty lakieru każdego auta są w `atlas_pojazdy_lakiery.png`.")
    add("")
    add("W atlasie `atlas_pojazdy.png` (%d modeli, `car_model_enum`):" % len(cars))
    add("")
    add("| model | nazwa | sprite | tabela (px) | sprite w atlasie (px) | warianty lakieru |")
    add("| --- | --- | --- | --- | --- | --- |")
    for c in cars:
        aw, ah = page.size(base_sprite_name(c["sprite"]))
        add("| %d | %s | %d (`car_%03d`) | %d×%d | %d×%d | %d |" % (
            c["model"], car_name(c["model"]), c["sprite"], c["sprite"], c["w"], c["h"], aw, ah, c["num_remaps"]))
    add("")
    add("- `model` — indeks w tabeli aut (`car_model_enum`; sloty 9, 15, 20, 43 nieużywane);")
    add("- `sprite` — indeks w banku `car_2`; tabela aut używa sprite'ów 0..76, sprite'y 77..511 nie należą do żadnego "
        "auta;")
    add("- `tabela (px)` — `car_info::w`/`h` (rozmiar auta w pikselach sprite'a, 64 px = 1 komórka); "
        "`sprite w atlasie` — rozmiar canvasu sprite'a w zrzucie;")
    add("- `warianty lakieru` — `car_info::num_remaps` (lista `car_info::remap[]` i palety: `atlas_pojazdy_lakiery.md`).")
    add("")
    shared = shared_sprites(cars)
    if shared:
        add("## Auta dzielące sprite")
        add("")
        add("Te modele mają w tabeli `car_info::sprite = 0`, czyli wskaźnik na sprite poprzedniego auta "
            "(`BuildCarInfoContainer`):")
        add("")
        add("| sprite | modele |")
        add("| --- | --- |")
        for sprite, models in shared.items():
            add("| %d | %s |" % (sprite, ", ".join("#%d %s" % (m, car_name(m)) for m in models)))
        add("")
        add("Grupa sprite'a 20 to **nie warianty Hot Dog Vana**: `Hot Dog Dummy 1..4` (24, 25, 26, 85 = "
            "`car_model_enum::HOTDOG_D1..D4`) to wpisy fizyki. `Car::GetCarModelForPhysics` (`Source/Car.cpp:2249`) "
            "podstawia je zamiast modelu auta, żeby wybrać profil `car_info` i `nyc.gci` "
            "(`CarPhysics::SetCurrentCarInfoAndModelPhysics`, `Source/CarPhysics.cpp:3671`): D1 = auto AI w ruchu "
            "i pościgu, D2 = SWAT Van / Gun Jeep / Cop Car / Edsel FBI / Jeep, D3 = auto przeskalowane w dół "
            "(`mScale < 1`), D4 = tank (`IsTank()`). Dummy mają `sprite = 0` w `CARI` (dziedziczą sprite "
            "poprzedniego auta = 20), `num_remaps = 0` (zero wariantów lakieru), własny rozmiar w tabeli "
            "(44×86, 44×86, 30×58, 46×81) i własny handling — ich sprite'a gra nigdy nie rysuje.")
        add("")
    add("## Skąd się biorą nazwy")
    add("")
    add("- `car_model_enum` (`Source/enums.hpp`) numeruje modele 0..86 z lukami na 9, 15, 20, 43 — tabela `CARI` ma "
        "83 rekordy;")
    add("- nazwy (`Romero`, `Wellard`, `Aniston BD4`, ...) to nagłówki `{Name}` bloków aut z `data/nyc.gci` "
        "(`tools/cars/vehicle_types.py`, `VEHICLES`; 4 wersje Hot Dog Dummy i Karma Bus to osobne modele).")
    add("")
    with open(md_path, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")


# ---- atlas 2: the cars with paint variants -----------------------------------------------------------------------
def build_variants_atlas(page, cars, remap_base, out_png, scale):
    fonts = load_fonts()
    variant_cars = [c for c in cars if c["num_remaps"] > 0]
    if not variant_cars:
        raise SystemExit("no car in the table has paint variants")
    missing = []
    for c in variant_cars:
        if not page.has(base_sprite_name(c["sprite"])):
            missing.append(base_sprite_name(c["sprite"]))
        for r in c["remaps"]:
            if not page.has(remap_sprite_name(c["sprite"], remap_base, r)):
                missing.append(remap_sprite_name(c["sprite"], remap_base, r))
    if missing:
        raise SystemExit("missing sprite(s) in atlas_car: %s" % ", ".join(missing[:10]))

    max_w = max(max(page.size(base_sprite_name(c["sprite"]))[0] for c in variant_cars), 0)
    cell_w = max_w * scale + 8
    cell_label_h = 26
    label_w = 430
    max_cells = 1 + max(c["num_remaps"] for c in variant_cars)  # the default cell + the remap list
    cell_text = "max %d komórek w wierszu (domyślny + %d wariantów)" % (max_cells, max_cells - 1)
    n_variants = sum(c["num_remaps"] for c in variant_cars)

    title = "GTA2 / reG2-3D — ATLAS POJAZDÓW: AUTA Z WARIANTAMI LAKIERU"
    lines = [
        "Źródło: plik stylu (SPRG/SPRX = piksele; PPAL/PALX: p2_r0 = sprites_2, p3081..p3117 = car_remaps_3 "
        "r0..r36; CARI = car_info::remap[], tabela jak w zrzucie REG2_3D_DUMPATLAS).",
        "Tylko auta z wariantami lakieru: %d z %d modeli (car_info::num_remaps > 0; %d wariantów + %d domyślnych = %d "
        "komórek). %d aut z num_remaps = 0 (pociągi, cysterny, tank, wozy strażackie itd.) są w atlas_pojazdy.png." % (
            len(variant_cars), len(cars), n_variants, len(variant_cars), n_variants + len(variant_cars),
            len(cars) - len(variant_cars)),
        "Domyślny = paleta własna sprite'a (sprites_2, p2_r0; SetPaletteSprites); rN = car_remaps_3 N "
        "(p3081+N). AssignRandomRemap (Source/Car.cpp:2228): rng %% (num_remaps + 1); remap_idx == num_remaps → "
        "domyślny, inaczej SetRemap(remap[remap_idx]).",
    ]
    section_title = ("1. AUTA Z WARIANTAMI LAKIERU — %d MODELI, %d WARIANTÓW + %d DOMYŚLNYCH (%d KOMÓREK); %s"
                     % (len(variant_cars), n_variants, len(variant_cars), n_variants + len(variant_cars),
                        cell_text))
    section_sub = ("Wiersz = jedno auto. Pierwsza komórka: domyślny lakier (p2_r0); dalej warianty w kolejności "
                   "car_info::remap[] (etykieta rN = indeks palety car_remaps_3, pod nią p3081+N = prawdziwa paleta "
                   "zrzutu).")
    footer = [
        "Kolejność rN w wierszu = kolejność listy car_info::remap[] (to, co losuje AssignRandomRemap); num_remaps = "
        "liczba wariantów auta. Warsztat (Car::ResprayOrCleanPlates, Source/Car.cpp:6470) ustawia lakier z wartości "
        "field_26 obiektu car_shop_130 podanej przez skrypt (253 = zmiana tablic; inne wartości = remap), "
        "a SetCarRemap działa tylko gdy car_info::has_remaps() (num_remaps > 1).",
        "Pełne tabele (auto → sprite → remap[] → palety; ile aut używa każdego remapu) w atlas_pojazdy_lakiery.md "
        "obok; prostokąty w atlasie i źródła w atlas_pojazdy_lakiery.json.",
        "Generator: tools/atlas/car_atlas.py --sty <plik .sty> --out <katalog> [--scale N] [--which "
        "cars|variants|doors|damage].",
    ]
    width = 2 * MARGIN + label_w + max_cells * cell_w
    row_art = [page.size(base_sprite_name(c["sprite"]))[1] * scale for c in variant_cars]
    height = (header_height(lines, True)
              + sum(h + 4 + cell_label_h + ROW_GAP for h in row_art)
              + 6 + len(footer) * 14 + 8)
    sheet = Sheet(width, height, fonts)
    y = draw_header(sheet, title, lines, section_title, section_sub)

    for car, art_h in zip(variant_cars, row_art):
        sprite = car["sprite"]
        art = page.crop(base_sprite_name(sprite))
        aw, ah = art.size
        # the row's own labels on the left
        sheet.text((MARGIN + 2, y + 2), "#%d %s" % (car["model"], car_name(car["model"])), sheet.f_lab, TXT,
                   max_w=label_w - 8)
        sheet.text((MARGIN + 2, y + 17), "sprite %d · tabela %d×%d px · %d wariantów + domyślny" % (
            sprite, car["w"], car["h"], car["num_remaps"]), sheet.f_note, DIM, max_w=label_w - 8)
        sheet.text((MARGIN + 2, y + 31), "car_info.remap[]: %s" % " ".join(str(r) for r in car["remaps"]),
                   sheet.f_tiny, CYA, max_w=label_w - 8)
        cells = [("default", BASE_PALETTE, 0, base_sprite_name(sprite))] + [
            (r, remap_base + r, r, remap_sprite_name(sprite, remap_base, r)) for r in car["remaps"]]
        for i, (variant, palette, remap, sprite_name) in enumerate(cells):
            if i == 0:
                cell_art = art
            else:
                cell_art = page.crop(sprite_name)
            cx0 = MARGIN + label_w + i * cell_w
            px = cx0 + (cell_w - aw * scale) // 2
            py = y + (art_h - ah * scale) // 2
            record = {"group": "car_variant", "car": car["model"], "name": car_name(car["model"]),
                      "sprite": sprite, "sprite_name": sprite_name, "table_px": [car["w"], car["h"]],
                      "art_px": [aw, ah], "palette": palette, "remap": remap}
            if variant != "default":
                record["variant"] = remap
            sheet.place(cell_art, px, py, scale, record)
            mid = cx0 + (cell_w - 4) // 2
            if variant == "default":
                sheet.centered(mid, y + art_h + 4, "domyślny", sheet.f_note, GRN)
                sheet.centered(mid, y + art_h + 15, "p2_r0", sheet.f_tiny, DIM)
            else:
                sheet.centered(mid, y + art_h + 4, "r%d" % remap, sheet.f_note, TXT)
                sheet.centered(mid, y + art_h + 15, "p%d" % palette, sheet.f_tiny, DIM)
        y += art_h + 4 + cell_label_h + ROW_GAP

    draw_footer(sheet, footer, y + 6)
    sheet.image.save(out_png)
    manifest = {
        "image": os.path.basename(out_png), "width": width, "height": height, "scale": scale,
        "sources": {"sprites": "style file SPRG/SPRX + PPAL/PALX (car_remaps_3 p3081..p3117 as the dump's atlas_car)",
                    "carTable": "CARI chunk of the style file: num_remaps, remap[]"},
        "remapBase": remap_base,
        "carCount": len(variant_cars),
        "variantCount": n_variants,
        "defaultCells": len(variant_cars),
        "cars": [dict(car=c["model"], name=car_name(c["model"]), sprite=c["sprite"], table_px=[c["w"], c["h"]],
                      spriteName=base_sprite_name(c["sprite"]), remaps=c["remaps"])
                 for c in variant_cars],
        "carsWithoutVariants": [dict(car=c["model"], name=car_name(c["model"]), sprite=c["sprite"])
                                for c in cars if c["num_remaps"] == 0],
        "rects": sheet.rects,
    }
    with open(out_png[:-4] + ".json", "w", encoding="utf-8") as handle:
        json.dump(manifest, handle, indent=1)
    return width, height


def write_variants_description(md_path, page, cars, remap_base, remap_count):
    variant_cars = [c for c in cars if c["num_remaps"] > 0]
    skipped = [c for c in cars if c["num_remaps"] == 0]
    n_variants = sum(c["num_remaps"] for c in variant_cars)
    lines = []
    add = lines.append
    add("# Atlas pojazdów — auta ze wszystkimi wariantami lakieru (reG2-3D / GTA2)")
    add("")
    add("Piksele: plik stylu gry (`SPRG`/`SPRX` = indeksy pikseli, `PPAL`/`PALX` = palety; `ste/wil/bil.sty` mają "
        "identyczne strony sprite'ów) — ten sam sprite w palecie lakieru, te same piksele co zrzut "
        "`REG2_3D_DUMPATLAS` (`atlas_car`). Palety lakieru to zestaw `car_remaps_3` (`PALB` set 2: %d palet, "
        "`r0..r%d`; `GetTruePalette(car_remaps_3, r)` = %d + r, czyli `p%d..p%d` w zrzucie). Listy wariantów: "
        "`car_info::remap[]` z chunka `CARI`." % (
            remap_count, remap_count - 1, remap_base, remap_base, remap_base + remap_count - 1))
    add("")
    add("W atlasie `atlas_pojazdy_lakiery.png` (%d aut, %d wariantów + %d domyślnych = %d komórek):" % (
        len(variant_cars), n_variants, len(variant_cars), n_variants + len(variant_cars)))
    add("")
    add("- **domyślny** (`p2_r0`) — paleta własna sprite'a (`sprites_2`), to, co gra pokazuje po "
        "`Sprite::SetPaletteSprites()` (`Source/sprite.hpp:346`); pierwsza komórka każdego wiersza;")
    add("- **rN** (`p3081+N`) — paleta `car_remaps_3` o indeksie N z listy `car_info::remap[]` auta; kolejność "
        "komórek w wierszu = kolejność listy. Różnice palet dają kolor lakieru (te same piksele sprite'a, inna "
        "paleta).")
    add("")
    add("## Jak gra wybiera lakier")
    add("")
    add("- **Ruch** — `Car::AssignRandomRemap` (`Source/Car.cpp:2228`), wołany dla nowego auta ruchu spoza służb "
        "(`Car.cpp:7813`): `remap_idx = rng % (num_remaps + 1)`; gdy `remap_idx == num_remaps` → "
        "`mCarSprite->SetPaletteSprites()` (domyślny), inaczej `SetRemap(remap[remap_idx])`. Czyli domyślny wypada z "
        "szansą `1/(num_remaps+1)`, a każdy wpis listy z szansą `1/(num_remaps+1)`.")
    add("- **Paleta** — `Sprite::SetRemap` (`Source/sprite.cpp:960`) ustawia typ palety `car_remaps_3` i remap; "
        "tekstura to ta sama sprite'a rozszerzona paletą `GetTruePalette(car_remaps_3, remap)` (`gtx_0x106C.cpp:157`).")
    add("- **Auta gangów** — `pGang->mGangCarRemap` (ustawiany skryptem): `0xFF` = domyślny (`SetPaletteSprites`), "
        "inaczej `SetRemap(gang_car_remap)` (`Car.cpp:7799-7806`); ten remap nie musi być na liście `remap[]` auta.")
    add("- **Warsztat lakierniczy** — `Car::ResprayOrCleanPlates(remap)` (`Source/Car.cpp:6470`) dostaje remap z "
        "`field_26` obiektu `car_shop_130` (skrypt): `253` = zmiana tablic (`change_plates_253`), `250..252`/`254` = "
        "bronie auta; inna wartość = remap lakieru wołany przez `SetCarRemap`, ale tylko gdy "
        "`car_info::has_remaps()` (`num_remaps > 1`, `gtx_0x106C.hpp:122`) — auto z jednym wpisem (G4 Bank Van, "
        "Cop Car: `r36`) nie da się przemalować.")
    add("")
    add("## %d aut z wariantami lakieru (`car_info::num_remaps > 0`)" % len(variant_cars))
    add("")
    add("| model | nazwa | sprite | tabela (px) | wariantów | `car_info.remap[]` | palety |")
    add("| --- | --- | --- | --- | --- | --- | --- |")
    for c in variant_cars:
        add("| %d | %s | %d (`car_%03d`) | %d×%d | %d | %s | %s |" % (
            c["model"], car_name(c["model"]), c["sprite"], c["sprite"], c["w"], c["h"], c["num_remaps"],
            " ".join(str(r) for r in c["remaps"]),
            "p%d..p%d" % (remap_base, remap_base + remap_count - 1)))
    add("")
    add("## Które remapy są używane (ile aut ma dany wpis na liście)")
    add("")
    counts = {}
    for c in variant_cars:
        for r in c["remaps"]:
            counts[r] = counts.get(r, 0) + 1
    add("| remap `rN` | paleta | aut |")
    add("| --- | --- | --- |")
    for r in range(remap_count):
        add("| r%d | p%d | %d |" % (r, remap_base + r, counts.get(r, 0)))
    add("")
    add("## %d aut bez wariantów lakieru (`car_info::num_remaps = 0`) — pominięte w tym atlasie" % len(skipped))
    add("")
    add("| model | nazwa | sprite | tabela (px) |")
    add("| --- | --- | --- | --- |")
    for c in skipped:
        add("| %d | %s | %d | %d×%d |" % (c["model"], car_name(c["model"]), c["sprite"], c["w"], c["h"]))
    add("")
    add("Te auta mają tylko domyślny lakier (paleta własna sprite'a) — ich obrazy są w `atlas_pojazdy.png`; "
        "w warsztacie nie da się ich przemalować (`has_remaps()` wymaga `num_remaps > 1`).")
    add("")
    add("`Hot Dog Dummy 1..4` (24, 25, 26, 85) to nie warianty Hot Dog Vana, tylko wpisy fizyki "
        "(`car_model_enum::HOTDOG_D1..D4`, `Car::GetCarModelForPhysics`, `Source/Car.cpp:2249`) — dzielą jego "
        "sprite 20, mają `num_remaps = 0` i nigdy nie są rysowane.")
    add("")
    with open(md_path, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")


# ---- atlas 3: the door-opening frames ----------------------------------------------------------------------------
def load_door_measure(path):
    """`tools/specs/cars/doors.json` (`tools/cars/spritescan.py doors`): model -> {door: measured record}. The side,
    kind of opening and hinge measured from the frames label the cells; without the file the cells say `dN` only."""
    if not path or not os.path.isfile(path):
        return {}
    with open(path, "r", encoding="utf-8") as handle:
        data = json.load(handle)
    out = {}
    for model, records in (data.get("doors") or {}).items():
        out[int(model)] = {int(r["door"]): r for r in records}
    return out


def door_slot(bit):
    """(delta slot, mirrored) for a `CarDeltaBitsEnum` bit: bits 22..31 apply slot bit - 17 mirrored
    (`DamageAreaFlags::ApplyDamageDeltas`, Source/sprite.cpp:360)."""
    if bit >= MIRRORED_BIT:
        return bit - MIRROR_OFFSET, True
    return bit, False


def door_bits(door):
    return [DOOR_FIRST_BITS[door] + f for f in range(DOOR_FRAME_COUNT)]


def door_label(door, rec):
    parts = ["d%d" % door]
    if rec:
        if rec.get("side"):
            parts.append(DOOR_SIDE_PL.get(rec["side"], rec["side"]))
        if rec.get("kind"):
            parts.append(DOOR_KIND_PL.get(rec["kind"], rec["kind"]))
        if rec.get("kind") == "swing" and rec.get("hinge_end"):
            parts.append("zawias " + ("przód" if rec["hinge_end"] == "front" else "tył"))
    return " · ".join(parts)


def door_has_art(art, car, door):
    """True when at least one of the door's four delta frames exists on the car's sprite."""
    true_idx = art.pixels(car["sprite"])[1]
    slot, _mirrored = door_slot(DOOR_FIRST_BITS[door])
    return any(art.delta(true_idx, slot + f) is not None for f in range(DOOR_FRAME_COUNT))


def build_doors_atlas(art, cars, out_png, scale, measure):
    fonts = load_fonts()
    rows = [c for c in cars if c["doors"]]
    no_doors = [c for c in cars if not c["doors"]]
    if not rows:
        raise SystemExit("no car in the table has doors")
    max_w = max(art.pixels(c["sprite"])[2] for c in rows)
    cell_w = max_w * scale + 8
    label_w = 430
    per_door = 1 + DOOR_FRAME_COUNT          # f0 (closed body) + f1..f4
    cells = max(len(c["doors"]) for c in rows) * per_door
    n_doors = sum(len(c["doors"]) for c in rows)
    n_art = sum(1 for c in rows for d in range(len(c["doors"])) if door_has_art(art, c, d))

    title = "GTA2 / reG2-3D — ATLAS POJAZDÓW: KLATKI ANIMACJI DRZWI"
    lines = [
        "Źródło: plik stylu (SPRG/SPRX = piksele, PPAL/PALX = palety, DELX/DELS = delty sprite_delta, CARI = tabela "
        "drzwi); te same klatki co zrzut REG2_3D_DUMPATLAS (atlas_car_open). Nazwy: tools/cars/vehicle_types.py.",
        "Klatka f0 = zamknięta karoseria (p2_r0); f1..f4 = klatki otwierania: bit maski CarDeltaBitsEnum = "
        "kDoorFirstDeltaIdx[d] + f - 1, kDoorFirstDeltaIdx = {7, 24, 11, 28} (Car_Door::AnimateOpening, "
        "Source/Car_10.cpp); drzwi 1 i 3 to lustro drzwi 0 i 2 (bity 22..31 → slot bit-17, ApplyMirroredToPixels).",
        "Klatki nie są kumulatywne — w każdej ustawiony jest jeden bit (poprzedni czyszczony). Drzwi 0 = przód-prawy, "
        "1 = przód-lewy, 2 = tył-prawy, 3 = tył-lewy (car_info door_info {rx, ry}). Tick, na którym gra pokazuje "
        "klatkę (Car_Door::Service): f1 = 5, f2 = 8, f3 = 11, f4 = 14.",
    ]
    section_title = ("1. KLATKI ANIMACJI DRZWI — %d MODELI, %d DRZWI (%d Z ARTEM), %d KLATEK + %d ZAMKNIĘTYCH"
                     % (len(rows), n_doors, n_art, n_art * DOOR_FRAME_COUNT, n_art))
    section_sub = ("Wiersz = auto; kolumny = drzwi d0..d3 × (f0 zamknięte + f1..f4). Nad grupą: drzwi, strona i rodzaj "
                   "otwarcia (pomiar tools/cars/spritescan.py doors); pod klatką: klatka i tick, na którym się "
                   "pojawia.")
    footer = [
        "Drzwi bez artu: #42 A-Type d2/d3 (w tabeli 4 drzwi; sloty delta 11..14 puste) — komórki „brak artu”. "
        "Bez drzwi (%d modeli, brak wiersza): %s." % (len(no_doors), ", ".join("#%d" % c["model"] for c in no_doors)),
        "Pełna tabela w atlas_pojazdy_drzwi.md; prostokąty i źródła w atlas_pojazdy_drzwi.json. Tło sprite'ów jest "
        "przezroczyste (indeks 0 palety).",
        "Generator: tools/atlas/car_atlas.py --sty <plik .sty> --out <katalog> [--scale N] [--which "
        "cars|variants|doors|damage].",
    ]
    width = 2 * MARGIN + label_w + cells * cell_w
    group_h = 14
    lab_h = 24
    row_h = [group_h + art.pixels(c["sprite"])[3] * scale + lab_h + ROW_GAP for c in rows]
    height = (header_height(lines, True) + sum(row_h) + 6 + len(footer) * 14 + 8)
    sheet = Sheet(width, height, fonts)
    y = draw_header(sheet, title, lines, section_title, section_sub)

    for c, rh in zip(rows, row_h):
        sprite = c["sprite"]
        _idx, true_idx, w, h = art.pixels(sprite)
        palette = art.own_palette(true_idx)
        art_h = h * scale
        y_art = y + group_h
        y_lab = y_art + art_h + 2
        sheet.text((MARGIN + 2, y + 2), "#%d %s" % (c["model"], car_name(c["model"])), sheet.f_lab, TXT,
                   max_w=label_w - 8)
        sheet.text((MARGIN + 2, y + 17), "sprite %d · %d drzwi · %d×%d px" % (sprite, len(c["doors"]), w, h),
                   sheet.f_note, DIM, max_w=label_w - 8)
        sheet.text((MARGIN + 2, y + 31), "car_info: " + " ".join("[%d,%d]" % d for d in c["doors"]),
                   sheet.f_tiny, CYA, max_w=label_w - 8)
        for d in range(len(c["doors"])):
            cx0 = MARGIN + label_w + d * per_door * cell_w
            rec = measure.get(c["model"], {}).get(d)
            sheet.text((cx0 + 2, y), door_label(d, rec), sheet.f_note, CYA, max_w=per_door * cell_w - 6)
            bit0 = DOOR_FIRST_BITS[d]
            for f in range(per_door):
                cell = cx0 + f * cell_w
                mid = cell + (cell_w - 4) // 2.0
                if f == 0:
                    cell_art = art.render(sprite, palette)
                    record = {"group": "car_door", "car": c["model"], "name": car_name(c["model"]),
                              "sprite": sprite, "door": d, "frame": 0,
                              "spriteName": base_sprite_name(sprite), "side": rec and rec.get("side"),
                              "kind": rec and rec.get("kind")}
                else:
                    bit = bit0 + f - 1
                    slot, mirrored = door_slot(bit)
                    if art.delta(true_idx, slot) is None:
                        sheet.centered(mid, y_art + art_h // 2 - 6, "brak artu", sheet.f_note, WARN)
                        sheet.centered(mid, y_lab + 2, "f%d" % f, sheet.f_note, DIM)
                        sheet.centered(mid, y_lab + 13, "slot %d" % slot, sheet.f_tiny, DIM)
                        continue
                    cell_art = art.render(sprite, palette, [(slot, mirrored)])
                    record = {"group": "car_door", "car": c["model"], "name": car_name(c["model"]),
                              "sprite": sprite, "door": d, "frame": f,
                              "spriteName": "open_%03d_d%d_f%d" % (c["model"], d, f),
                              "side": rec and rec.get("side"), "kind": rec and rec.get("kind"),
                              "bit": bit, "deltaSlot": slot, "mirrored": mirrored}
                px = cell + (cell_w - 8 - w * scale) // 2
                py = y_art + (art_h - h * scale) // 2
                sheet.place(cell_art, px, py, scale, record)
                if f == 0:
                    sheet.centered(mid, y_lab, "f0", sheet.f_note, GRN)
                    sheet.centered(mid, y_lab + 11, "zamknięte", sheet.f_tiny, DIM)
                else:
                    sheet.centered(mid, y_lab, "f%d" % f, sheet.f_note, TXT)
                    sheet.centered(mid, y_lab + 11, "tick %d" % DOOR_FRAME_TICKS[f - 1], sheet.f_tiny, DIM)
        y += rh

    draw_footer(sheet, footer, y + 6)
    sheet.image.save(out_png)
    manifest = {
        "image": os.path.basename(out_png), "width": width, "height": height, "scale": scale,
        "sources": {"sprites": "style file SPRG/SPRX + PPAL/PALX (sprites_2 p2_r0 as the dump's atlas_car)",
                    "deltas": "style file DELX/DELS (sprite_delta), patched as DamageAreaFlags::ApplyDamageDeltas",
                    "doors": "CARI door_info; side/kind from tools/specs/cars/doors.json when present"},
        "modelCount": len(rows), "doorCount": n_doors, "doorsWithArt": n_art,
        "framesPerDoor": DOOR_FRAME_COUNT, "doorFirstBits": list(DOOR_FIRST_BITS),
        "frameTicks": list(DOOR_FRAME_TICKS),
        "models": [dict(car=c["model"], name=car_name(c["model"]), sprite=c["sprite"],
                        doors=[dict(door=d, side=(measure.get(c["model"], {}).get(d) or {}).get("side"),
                                    kind=(measure.get(c["model"], {}).get(d) or {}).get("kind"),
                                    deltaBits=door_bits(d))
                               for d in range(len(c["doors"]))])
                   for c in rows],
        "modelsWithoutDoors": [dict(car=c["model"], name=car_name(c["model"]), sprite=c["sprite"]) for c in no_doors],
        "rects": sheet.rects,
    }
    with open(out_png[:-4] + ".json", "w", encoding="utf-8") as handle:
        json.dump(manifest, handle, indent=1)
    return width, height


def write_doors_description(md_path, art, cars, measure):
    rows = [c for c in cars if c["doors"]]
    no_doors = [c for c in cars if not c["doors"]]
    lines = []
    add = lines.append
    add("# Atlas pojazdów — klatki animacji drzwi (reG2-3D / GTA2)")
    add("")
    add("Piksele: plik stylu gry (`SPRG`/`SPRX` = indeksy pikseli, `PPAL`/`PALX` = palety; `ste/wil/bil.sty` mają "
        "identyczne strony sprite'ów), delty: `DELX`/`DELS` — te same klatki co zrzut `REG2_3D_DUMPATLAS` "
        "(`atlas_car_open.*`, nazwy `open_<model>_d<drzwi>_f<klatka>`). Tabela drzwi: `CARI` (`car_info::num_doors` + "
        "`door_info {rx, ry}`); strona i rodzaj otwarcia: `tools/specs/cars/doors.json` "
        "(`tools/cars/spritescan.py doors`).")
    add("")
    n_doors = sum(len(c["doors"]) for c in rows)
    n_art = sum(1 for c in rows for d in range(len(c["doors"])) if door_has_art(art, c, d))
    add("W atlasie `atlas_pojazdy_drzwi.png` (%d modeli z drzwiami, %d drzwi: %d z artem, %d klatek + %d zamkniętych):"
        % (len(rows), n_doors, n_art, n_art * DOOR_FRAME_COUNT, n_art))
    add("")
    add("- **f0** — zamknięta karoseria (domyślny lakier, `p2_r0`);")
    add("- **f1..f4** — cztery klatki otwierania drzwi: `Car_Door::AnimateOpening` ustawia bit maski `mDamagedAreas` "
        "= `kDoorFirstDeltaIdx[d] + f - 1`, `kDoorFirstDeltaIdx = {7, 24, 11, 28}` dla drzwi 0..3 "
        "(`Source/Car_10.cpp`); `DamageAreaFlags::ApplyDamageDeltas` (`Source/sprite.cpp:360`) patchuje tę klatkę na "
        "kopii zamkniętej karoserii (`sprite_delta::ApplyToPixels`, `Source/gtx_0x106C.cpp:1193`).")
    add("")
    add("## Jak to działa w grze")
    add("")
    add("- **Drzwi** — `car_info::num_doors` (0..4) i `door_info {rx, ry}`: piksele od środka auta, `+x` = prawa strona "
        "sprite'a, `+y` = przód. Kolejność w tabeli: 0 = przód-prawy, 1 = przód-lewy, 2 = tył-prawy, 3 = tył-lewy "
        "(`rx == 0` po zawinięciu = drzwi w tylnej ścianie: `Car::GetDoorWorldPosition`).")
    add("- **Bity i lustro** — drzwi 0 i 2 używają slotów delta 7..10 i 11..14 wprost; drzwi 1 i 3 ustawiają bity "
        "24..27 i 28..31, a `ApplyDamageDeltas` liczy dla bitów ≥ 22 slot `bit - 17` i rysuje go **lustrzanie** "
        "(`ApplyMirroredToPixels`). Dlatego drzwi 1 to odbicie drzwi 0, a 3 — drzwi 2, na asymetrycznej karoserii "
        "drugiej strony.")
    add("- **Klatki nie są kumulatywne** — `Car_Door::AnimateOpening` w każdej klatce ustawia jeden bit i czyści "
        "poprzedni, a `ApplyDamageDeltas` nakłada każdy ustawiony bit na kopię **zamkniętej** karoserii. Każda "
        "komórka f1..f4 to więc zamknięta karoseria + jedna klatka.")
    add("- **Czas (`Car_Door::Service`, ticki logiki)** — `Open()`: `mFrameDelay = 4`, **klatka 1 na ticku 5**, potem "
        "co 3 ticki: **f2 = 8, f3 = 11, f4 = 14** (`open_1` od ticku 14, drzwi otwarte 50 ticków). `Close()`: f3, f2, "
        "f1 co tick (ticki 3, 4, 5), zamknięte na ticku 6.")
    add("")
    counts = {}
    for c in rows:
        for d in range(len(c["doors"])):
            kind = (measure.get(c["model"], {}).get(d) or {}).get("kind") or "?"
            counts[kind] = counts.get(kind, 0) + 1
    add("Rodzaje otwarcia (pomiar z klatek):")
    add("")
    add("| rodzaj | drzwi |")
    add("| --- | --- |")
    for kind in ("swing", "slide", "lift", "rear-swing", "ramp", "hatch", "none", "?"):
        if kind in counts:
            add("| `%s` — %s | %d |" % (kind, DOOR_KIND_PL.get(kind, "brak pomiaru"), counts[kind]))
    add("")
    add("## Klatki drzwi — %d modeli" % len(rows))
    add("")
    add("| model | nazwa | sprite | drzwi | drzwi w tabeli (strona, rodzaj, bity delta) |")
    add("| --- | --- | --- | --- | --- |")
    for c in rows:
        parts = []
        for d in range(len(c["doors"])):
            rec = measure.get(c["model"], {}).get(d) or {}
            bits = door_bits(d)
            text = "d%d %s — %s%s [bity %d-%d%s]" % (
                d, DOOR_SIDE_PL.get(rec.get("side"), rec.get("side") or "?"),
                DOOR_KIND_PL.get(rec.get("kind"), rec.get("kind") or "?"),
                "" if door_has_art(art, c, d) else " (BRAK ARTU)", bits[0], bits[-1],
                ", lustro" if bits[0] >= MIRRORED_BIT else "")
            parts.append(text)
        add("| %d | %s | %d | %d | %s |" % (c["model"], car_name(c["model"]), c["sprite"], len(c["doors"]),
                                          "; ".join(parts)))
    add("")
    add("## Drzwi w tabeli bez artu")
    add("")
    found = False
    for c in rows:
        for d in range(len(c["doors"])):
            if not door_has_art(art, c, d):
                found = True
                bits = door_bits(d)
                add("- #%d %s, drzwi d%d: bity %d..%d (sloty %d..%d) puste — gra ustawia bit, ale delta nic nie "
                    "zmienia (drzwi w sprite otwierają się tylko wtedy, gdy jest art)." % (
                        c["model"], car_name(c["model"]), d, bits[0], bits[-1],
                        door_slot(bits[0])[0], door_slot(bits[0])[0] + DOOR_FRAME_COUNT - 1))
    if not found:
        add("Brak.")
    add("")
    add("## %d aut bez drzwi (`car_info::num_doors = 0`) — brak wiersza w atlasie" % len(no_doors))
    add("")
    add("| model | nazwa | sprite |")
    add("| --- | --- | --- |")
    for c in no_doors:
        add("| %d | %s | %d |" % (c["model"], car_name(c["model"]), c["sprite"]))
    add("")
    add("## Nazwy klatek w zrzucie")
    add("")
    add("`REG2_3D_DUMPATLAS` zapisuje te klatki jako `atlas_car_open.*`: `open_<model>_d<drzwi>_f<klatka>` "
        "(klatki 1..4; klatka 0 = zamknięta karoseria w `atlas_car`, `car_<sprite>_p2_r0`). `atlas_car_deltas.json` "
        "podaje długości slotów delta każdego sprite'a (0 = brak artu).")
    add("")
    with open(md_path, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")


# ---- atlas 4: the damage frames ----------------------------------------------------------------------------------
def draw_damage_block(sheet, art, car, present, x0, y, scale, cell_w, label_w):
    """One car's damage row: the model label, the base cell, the five damage-bit cells and the all-bits cell."""
    sprite = car["sprite"]
    _idx, true_idx, w, h = art.pixels(sprite)
    palette = art.own_palette(true_idx)
    art_h = h * scale
    n_bits = len(DAMAGE_BITS)
    sheet.text((x0 + 2, y + 2), "#%d %s" % (car["model"], car_name(car["model"])), sheet.f_lab, TXT,
               max_w=label_w - 8)
    sheet.text((x0 + 2, y + 17), "sprite %d · tabela %d×%d px · %d z %d bitów" % (
        sprite, car["w"], car["h"], sum(1 for p in present if p), n_bits), sheet.f_note, DIM, max_w=label_w - 8)
    sheet.text((x0 + 2, y + 31), "sloty delta 0..4: " + " ".join(
        "%d" % len(art.delta(true_idx, i) or b"") for i in range(n_bits)),
        sheet.f_tiny, CYA, max_w=label_w - 8)
    states = [("base", "baza", "p2_r0", (), 0, True)]
    for i, (bit, name_pl, _enum) in enumerate(DAMAGE_BITS):
        slots = [(bit, False)] if present[i] else ()
        states.append(("bit%d" % bit, name_pl, "bit %d" % bit, slots, 1 << bit, present[i]))
    all_slots = [(bit, False) for (bit, _n, _e) in DAMAGE_BITS if present[bit]]
    states.append(("all", "wszystkie", "bity 0-4", all_slots, (1 << n_bits) - 1, True))
    for i, (state, name_pl, sub, slots, bits, has_art) in enumerate(states):
        cx0 = x0 + label_w + i * cell_w
        cell_art = art.render(sprite, palette, slots)
        record = {"group": "car_damage", "car": car["model"], "name": car_name(car["model"]), "sprite": sprite,
                  "state": state, "bits": bits, "deltaSlots": [s for s, _m in slots],
                  "spriteName": "car_%03d_p2_r0" % sprite if state == "base" else "damage_%03d_%s" % (
                      car["model"], state),
                  "art": has_art}
        if state.startswith("bit"):
            record["bit"] = int(state[3:])
            record["enum"] = DAMAGE_BITS[int(state[3:])][2]
        px = cx0 + (cell_w - 8 - w * scale) // 2
        py = y + (art_h - h * scale) // 2
        sheet.place(cell_art, px, py, scale, record)
        mid = cx0 + (cell_w - 4) / 2.0
        colour = GRN if state == "base" else (TXT if has_art else WARN)
        label = name_pl if has_art else name_pl + " — brak artu"
        sheet.centered(mid, y + art_h + 4, label, sheet.f_note, colour)
        sheet.centered(mid, y + art_h + 15, sub, sheet.f_tiny, DIM)


def build_damage_atlas(art, cars, out_png, scale):
    fonts = load_fonts()
    rows = []
    for c in cars:
        _idx, true_idx, w, h = art.pixels(c["sprite"])
        present = [art.delta(true_idx, bit) is not None for bit, _name, _enum in DAMAGE_BITS]
        if any(present):
            rows.append((c, present))
    if not rows:
        raise SystemExit("no car in the table has damage deltas")
    no_damage = [c for c in cars if c not in [r[0] for r in rows]]
    max_w = max(art.pixels(c["sprite"])[2] for c, _p in rows)
    cell_w = max_w * scale + 8
    label_w = 430
    n_bits = len(DAMAGE_BITS)
    n_cells = 1 + n_bits + 1                   # base + the five bits + all at once
    n_with_art = [sum(1 for p in present if p) for _c, present in rows]
    no_windshield = [c["model"] for c, present in rows if not present[4]]

    title = "GTA2 / reG2-3D — ATLAS POJAZDÓW: USZKODZENIA (KLATKI DELTA)"
    lines = [
        "Źródło: plik stylu (SPRG/SPRX = piksele, PPAL/PALX = palety, DELX/DELS = delty uszkodzeń, CARI = tabela "
        "aut) — te same obrazy co w grze (DamageAreaFlags::GetOrBuildDamageMask); nazwy: tools/cars/vehicle_types.py.",
        "Bity CarDeltaBitsEnum 0..4 (= sloty delta 0..4): 0 tył-prawy, 1 tył-lewy, 2 przód-lewy, 3 przód-prawy, "
        "4 szyba (enumy w .md). Maska auta mDamagedAreas → ApplyDamageDeltas (Source/sprite.cpp:360).",
        "Przód auta jest na dole sprite'a (górne wiersze = tył, lewa połowa obrazu = prawa strona auta). Delty działają "
        "na indeksach palety, więc każdy lakier ma te same uszkodzenia. %d modeli z artem, %d bez (lista w .md)." % (
            len(rows), len(no_damage)),
    ]
    section_title = ("1. USZKODZENIA — %d MODELI × (baza + 5 bitów + wszystkie 0x1F = %d komórek)"
                     % (len(rows), len(rows) * n_cells))
    section_sub = ("Blok = auto (dwa auta w wierszu); kolumny: baza (p2_r0), bit 0..bit 4 pojedynczo, na końcu wszystkie "
                   "bity 0..4 naraz (maska 0x1F, w kolejności rosnącej — jak w ApplyDamageDeltas).")
    footer = [
        "Bit 4 (szyba) nie ma artu w %d autach (%s) — komórka powtarza bazę z dopiskiem „brak artu”; gra wtedy nic "
        "nie zmienia. Te same bity Models3D wgłębia w modelu 3D (uDent) i łamie szybę (uCrack) — REFERENCE-3D, „Car "
        "damage and wreck on the model”." % (len(no_windshield), ", ".join("#%d" % m for m in no_windshield)),
        "Auta bez artu uszkodzeń (%d, brak wiersza): %s — 10 wraków (sprite to już wrak) i Tank." % (
            len(no_damage), ", ".join("#%d" % c["model"] for c in no_damage)),
        "Pełna tabela w atlas_pojazdy_uszkodzenia.md. Generator: tools/atlas/car_atlas.py --sty <plik .sty> --out "
        "<katalog> [--scale N] [--which cars|variants|doors|damage].",
    ]
    block_w = label_w + n_cells * cell_w
    per_row = 2
    gap = 24
    chunks = [rows[i:i + per_row] for i in range(0, len(rows), per_row)]
    lab_h = 26
    row_h = [max(art.pixels(c["sprite"])[3] for c, _p in chunk) * scale + 4 + lab_h + ROW_GAP for chunk in chunks]
    width = 2 * MARGIN + per_row * block_w + (per_row - 1) * gap
    height = (header_height(lines, True) + sum(row_h) + 6 + len(footer) * 14 + 8)
    sheet = Sheet(width, height, fonts)
    y = draw_header(sheet, title, lines, section_title, section_sub)

    for chunk, rh in zip(chunks, row_h):
        for j, (c, present) in enumerate(chunk):
            draw_damage_block(sheet, art, c, present, MARGIN + j * (block_w + gap), y, scale, cell_w, label_w)
        y += rh

    draw_footer(sheet, footer, y + 6)
    sheet.image.save(out_png)
    manifest = {
        "image": os.path.basename(out_png), "width": width, "height": height, "scale": scale,
        "sources": {"sprites": "style file SPRG/SPRX + PPAL/PALX (sprites_2 p2_r0 as the dump's atlas_car)",
                    "deltas": "style file DELX/DELS (sprite_delta), patched as DamageAreaFlags::ApplyDamageDeltas",
                    "carTable": "CARI chunk of the style file"},
        "damageBits": [dict(bit=bit, name=name_pl, enum=enum, deltaSlot=bit) for bit, name_pl, enum in DAMAGE_BITS],
        "allBitsMask": (1 << n_bits) - 1,
        "modelCount": len(rows),
        "cars": [dict(car=c["model"], name=car_name(c["model"]), sprite=c["sprite"], table_px=[c["w"], c["h"]],
                      artBits=[bit for bit, present in zip(range(n_bits), present_list) if present])
                 for c, present_list in rows],
        "carsWithoutDamage": [dict(car=c["model"], name=car_name(c["model"]), sprite=c["sprite"]) for c in no_damage],
        "rects": sheet.rects,
    }
    with open(out_png[:-4] + ".json", "w", encoding="utf-8") as handle:
        json.dump(manifest, handle, indent=1)
    return width, height


def write_damage_description(md_path, art, cars):
    rows = []
    for c in cars:
        true_idx = art.pixels(c["sprite"])[1]
        present = [art.delta(true_idx, bit) is not None for bit, _n, _e in DAMAGE_BITS]
        if any(present):
            rows.append((c, present))
    no_damage = [c for c in cars if c not in [r[0] for r in rows]]
    lines = []
    add = lines.append
    add("# Atlas pojazdów — uszkodzenia (reG2-3D / GTA2)")
    add("")
    add("Piksele: plik stylu gry (`SPRG`/`SPRX` = indeksy pikseli, `PPAL`/`PALX` = palety; `ste/wil/bil.sty` mają "
        "identyczne strony sprite'ów), delty uszkodzeń: `DELX`/`DELS` — te same obrazy, które gra rysuje jako "
        "uszkodzoną karoserię (`DamageAreaFlags::GetOrBuildDamageMask`, `Source/sprite.cpp:396`, na masce "
        "`Car::mDamagedAreas`). Tabela aut: `CARI`.")
    add("")
    add("W atlasie `atlas_pojazdy_uszkodzenia.png` (%d modeli):" % len(rows))
    add("")
    add("- **baza** — domyślny lakier (`p2_r0`), bez uszkodzeń;")
    add("- **bity 0..4** — po jednej klatce na bit uszkodzenia (`CarDeltaBitsEnum 0..4` == sloty delta 0..4) "
        "nałożonej na kopię bazy (`sprite_delta::ApplyToPixels`);")
    add("- **wszystkie** — bity 0..4 naraz (maska `0x1F`) w kolejności rosnącej, jak `ApplyDamageDeltas`.")
    add("")
    add("## Co robi każdy bit")
    add("")
    add("| bit | slot delta | enum (`Source/enums.hpp:7-11`) | gdzie na sprite | `Car::DamageArea` |")
    add("| --- | --- | --- | --- | --- |")
    add("| 0 | 0 | `TopLeftDamage_0` | tył-prawy (górne wiersze, lewa połowa obrazu) | `DamageArea(3)` — zderzenie "
        "tył-prawy (`TryDamageArea` 0 → 3) |")
    add("| 1 | 1 | `TopRightDamage_1` | tył-lewy | `DamageArea(2)` |")
    add("| 2 | 2 | `BottomRightDamage_2` | przód-lewy (dolne wiersze, prawa połowa obrazu) | `DamageArea(0)` |")
    add("| 3 | 3 | `BottomLeftDamage_3` | przód-prawy | `DamageArea(1)` |")
    add("| 4 | 4 | `WindshieldDamage_4` | szyba (środek) | `DamageArea(4)` (także skrypt: `damage_area` 4) |")
    add("")
    add("- **Orientacja sprite'a**: przód auta jest na dole obrazu (dolne wiersze), więc górne wiersze to tył; lewa "
        "połowa obrazu to prawa strona auta. Dlatego `TopLeftDamage_0` to tył-prawy, a `BottomRightDamage_2` to "
        "przód-lewy (REFERENCE-3D, „Car damage and wreck on the model”).")
    add("- **Kumulatywne**: `Car::DamageArea` tylko ustawia bity (i gasi światła/roof lighty wg `HasPopupHeadlights()`); "
        "`Car::RepairDamage` / warsztat (`ResprayOrChangePlates`) czyści wszystkie pięć. Wartości: `TryDamageArea` "
        "mapuje strefę kolizji 0..3 na `DamageArea(3..0)`, `IsAreaDamaged` czyta bit strefy.")
    add("- **Paleta**: delty nadpisują **indeksy** pikseli, a dopiero paleta nadaje kolor — dlatego uszkodzenia są te "
        "same w każdym lakierze (`p2_r0` i `r0..r36`).")
    add("- **3D**: te same bity wgłębiają narożnik modelu (`uDent`), a bit 4 łamie szybę (`uCrack`) — REFERENCE-3D, "
        "„Car damage and wreck on the model” (turn 249).")
    add("")
    add("## %d modeli z artem uszkodzeń" % len(rows))
    add("")
    add("| model | nazwa | sprite | tabela (px) | sloty delta 0-4 (B) | brakujące bity |")
    add("| --- | --- | --- | --- | --- | --- |")
    for c, present in rows:
        true_idx = art.pixels(c["sprite"])[1]
        lens = [len(art.delta(true_idx, i) or b"") for i in range(len(DAMAGE_BITS))]
        missing = [str(i) for i, p in enumerate(present) if not p]
        add("| %d | %s | %d (`car_%03d`) | %d×%d | %s | %s |" % (
            c["model"], car_name(c["model"]), c["sprite"], c["sprite"], c["w"], c["h"],
            "/".join(str(n) for n in lens), ", ".join(missing) if missing else "—"))
    add("")
    add("## %d aut bez artu uszkodzeń (`num_remaps` nie ma tu nic do rzeczy — brak slotów delta 0..4)" % len(no_damage))
    add("")
    add("| model | nazwa | sprite |")
    add("| --- | --- | --- |")
    for c in no_damage:
        add("| %d | %s | %d |" % (c["model"], car_name(c["model"]), c["sprite"]))
    add("")
    add("10 wraków (72..81) — ich sprite to już wrak, uszkodzeń się nie nakłada; Tank (54) — ma tylko sloty drzwi.")
    add("")
    with open(md_path, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")


# ---- entry point -------------------------------------------------------------------------------------------------
def resolve_sty(explicit):
    if explicit:
        if os.path.isfile(explicit):
            return explicit
        found = pa.resolve_style(explicit)
        if found:
            return found
        raise SystemExit("%s: no such style file" % explicit)
    found = pa.resolve_style("ste.sty")
    if not found:
        raise SystemExit("no ste.sty in the game data folder — pass --sty <ste.sty>")
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--sty", default="", help="style file with the car sprites and CARI (default: ste.sty from the data)")
    parser.add_argument("--out", default="car-atlas", help="output folder")
    parser.add_argument("--scale", type=int, default=2, help="pixel scale of the sprites in the atlases (default 2)")
    parser.add_argument("--which", choices=("all", "cars", "variants", "doors", "damage"), default="all",
                        help="which atlas to build (default: all four)")
    parser.add_argument("--doors", default=DOORS_SPEC,
                        help="doors.json with the measured door kinds (default: tools/specs/cars/doors.json)")
    args = parser.parse_args()
    style = resolve_sty(args.sty)
    os.makedirs(args.out, exist_ok=True)
    art = StyleArt(style)
    page = CarPage(art)
    cars = art.cars
    remap_base, remap_count = art.remap_base, art.remap_count

    if args.which in ("all", "cars"):
        png = os.path.join(args.out, DEFAULT_ATLAS + ".png")
        width, height = build_default_atlas(page, cars, png, args.scale)
        write_default_description(os.path.join(args.out, DEFAULT_ATLAS + ".md"), page, cars)
        print("%s %dx%d" % (png, width, height))
    if args.which in ("all", "variants"):
        png = os.path.join(args.out, VARIANTS_ATLAS + ".png")
        width, height = build_variants_atlas(page, cars, remap_base, png, args.scale)
        write_variants_description(os.path.join(args.out, VARIANTS_ATLAS + ".md"), page, cars, remap_base,
                                   remap_count)
        print("%s %dx%d" % (png, width, height))
    if args.which in ("all", "doors"):
        png = os.path.join(args.out, DOORS_ATLAS + ".png")
        measure = load_door_measure(args.doors)
        width, height = build_doors_atlas(art, cars, png, args.scale, measure)
        write_doors_description(os.path.join(args.out, DOORS_ATLAS + ".md"), art, cars, measure)
        print("%s %dx%d" % (png, width, height))
    if args.which in ("all", "damage"):
        png = os.path.join(args.out, DAMAGE_ATLAS + ".png")
        width, height = build_damage_atlas(art, cars, png, args.scale)
        write_damage_description(os.path.join(args.out, DAMAGE_ATLAS + ".md"), art, cars)
        print("%s %dx%d" % (png, width, height))
    return 0


if __name__ == "__main__":
    sys.exit(main())
