#!/usr/bin/env python3
"""Two vehicle atlases from the game's own car sprites: the default paint and every car's paint variants.

The art is the sprite cache's (`REG2_3D_DUMPATLAS` -> `atlas_car.rgba`/`.json`, sprite type `car_2`). The car table
is the style file's `CARI` chunk (read as `gtx_0x106C::BuildCarInfoContainer`, Source/gtx_0x106C.cpp:355), which also
gives each car's paint variants, and the names come from `tools/cars/vehicle_types.py`:

  atlas_pojazdy.png          every car of the game (83 models) in its **default paint** — the sprite in its own
                             palette (`sprites_2`, the dump's `car_<sprite>_p2_r0`): what the game shows after
                             `Sprite::SetPaletteSprites()` (Source/sprite.hpp:346).
  atlas_pojazdy_lakiery.png only the cars that have paint variants (`car_info::num_remaps > 0`): the default cell
                             first, then every entry of `car_info::remap[]` — the palettes `Car::AssignRandomRemap`
                             (Source/Car.cpp:2228) paints traffic with. A remap indexes the global `car_remaps_3`
                             set (`PALB` set 2: 37 palettes; `GetTruePalette(car_remaps_3, r)` = 3081 + r, the dump's
                             `car_<sprite>_p3081..3117_r<r>`).

Each atlas is written as `<run>.png`, `<run>.md` (description and tables with the code references) and `<run>.json`
(every placed rectangle and the mapping tables).

    python3 tools/atlas/car_atlas.py --dump build/atlas-dump --sty ste.sty --out "/mnt/Storage/Games/GTA 2/tmp/atlas-pojazdy"
    python3 tools/atlas/car_atlas.py --dump "$REG2_3D_DUMPATLAS" --out /tmp/car-atlas --scale 3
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
BASE_PALETTE = 2  # sprites_2 — the sprite's own palette (`p2_r0` in the dump)
CAR_SPRITE_TYPE = "car"


def load_fonts():
    return (wa._font(20, True), wa._font(11), wa._font(14, True), wa._font(11, True), wa._font(10), wa._font(8, True))


# ---- the car table (`CARI`) and the sprite names -----------------------------------------------------------------
def parse_car_table(style_path):
    """The style's `CARI` chunk: one record per car (model -> sprite, table w/h, num_remaps, remap[]).

    `car_info` (Source/gtx_0x106C.hpp:98): 14 bytes of header, then `num_remaps` remap bytes, then `num_doors` and
    `num_doors` two-byte door records — the record's size is what `BuildCarInfoContainer` walks. The raw `sprite`
    byte is a flag (1 = this car starts a new sprite); the sprite index is the running count, exactly as the loader
    computes it (`total_sprite += last; last = sprite; sprite = total_sprite`). Returns (cars, remap_base,
    remap_count).
    """
    chunks = pa.sty_chunks(style_path)
    if "CARI" not in chunks:
        raise SystemExit("%s: no CARI chunk" % style_path)
    palb = struct.unpack_from("<8H", chunks["PALB"])
    remap_base = pa.virtual_offsets(palb)[2]   # mCarRemap: the first palette of car_remaps_3 in the palette index
    data = chunks["CARI"]
    pos = 0
    total_sprite = 0
    last_sprite = 0
    cars = []
    while pos < len(data):
        model, sprite, w, h, num_remaps = struct.unpack_from("<5B", data, pos)
        remaps = list(data[pos + 14:pos + 14 + num_remaps])
        num_doors = data[pos + 14 + num_remaps]
        pos += 14 + num_remaps + 1 + 2 * num_doors
        if sprite:
            total_sprite += last_sprite
            last_sprite = sprite
        cars.append({"model": model, "sprite": total_sprite, "w": w, "h": h,
                     "num_remaps": num_remaps, "remaps": remaps})
    return cars, remap_base, int(palb[2])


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
        "Źródło: atlas_car (typ car_2) ze zrzutu REG2_3D_DUMPATLAS=<katalog>; tabela aut: chunk CARI pliku stylu "
        "(ste/wil/bil.sty — identyczny), nazwy: tools/cars/vehicle_types.py (model → car_model_enum, dane/nyc.gci).",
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
        "Generator: tools/atlas/car_atlas.py --dump <folder REG2_3D_DUMPATLAS> --sty <plik .sty> --out <katalog> "
        "[--scale N].",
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
        "sources": {"sprites": "atlas_car (car_2, sprites_2 p2_r0) from REG2_3D_DUMPATLAS",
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
    add("Piksele: zrzut sprite'ów gry `REG2_3D_DUMPATLAS=<katalog>` (`atlas_car.rgba`/`.json`, typ `car_2`), paleta "
        "własna sprite'a (`sprites_2`, `p2_r0` — w atlasie na ciemnym tle, tło sprite'ów przezroczyste).")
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
        "Źródło: atlas_car (typ car_2; palety p3081..p3117 = car_remaps_3 r0..r36) ze zrzutu REG2_3D_DUMPATLAS; lista "
        "wariantów: car_info::remap[] z chunka CARI pliku stylu (ste/wil/bil.sty — identyczny).",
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
        "Generator: tools/atlas/car_atlas.py --dump <folder REG2_3D_DUMPATLAS> --sty <plik .sty> --out <katalog> "
        "[--scale N].",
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
        "sources": {"sprites": "atlas_car (car_2; car_remaps_3 p3081..p3117) from REG2_3D_DUMPATLAS",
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
    add("Piksele: zrzut sprite'ów gry `REG2_3D_DUMPATLAS=<katalog>` (`atlas_car.rgba`/`.json`, typ `car_2`) — ten sam "
        "sprite w palecie lakieru. Palety lakieru to zestaw `car_remaps_3` (`PALB` set 2: %d palet, `r0..r%d`; "
        "`GetTruePalette(car_remaps_3, r)` = %d + r, czyli `p%d..p%d` w zrzucie). Listy wariantów: `car_info::remap[]` "
        "z chunka `CARI` pliku stylu (`ste/wil/bil.sty` — identyczny we wszystkich trzech)." % (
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
    parser.add_argument("--dump", default=os.environ.get("REG2_3D_DUMPATLAS", ""),
                        help="folder with atlas_car.* (REG2_3D_DUMPATLAS output)")
    parser.add_argument("--sty", default="", help="style file with the CARI car table (default: ste.sty from the data)")
    parser.add_argument("--out", default="car-atlas", help="output folder")
    parser.add_argument("--scale", type=int, default=2, help="pixel scale of the sprites in the atlases (default 2)")
    parser.add_argument("--which", choices=("all", "cars", "variants"), default="all",
                        help="which atlas to build (default: both)")
    args = parser.parse_args()
    if not args.dump:
        parser.error("--dump <folder> (REG2_3D_DUMPATLAS output) is required (or set REG2_3D_DUMPATLAS)")
    style = resolve_sty(args.sty)
    os.makedirs(args.out, exist_ok=True)
    page = wa.Page(args.dump, CAR_SPRITE_TYPE)
    cars, remap_base, remap_count = parse_car_table(style)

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
    return 0


if __name__ == "__main__":
    sys.exit(main())
