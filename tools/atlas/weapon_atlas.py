#!/usr/bin/env python3
"""One atlas of GTA2 weapons and pickups: the HUD icons next to the animated pickup sprites.

The material is the raw sprite cache the game itself draws from, dumped with `REG2_3D_DUMPATLAS=<folder>`:

  atlas_user      (sprite type `user_6`, palette `sprites_2` = `p2_r0`) — the HUD icons:
                    user_085..user_112   weapon_type 0..27 (`DrawAmmo`, Source/Hud.cpp:3258: sprite = ammo_idx + 85)
                    user_141..user_157   power_up_indices 0..16 (`DrawPlayerStatsHelper`, Source/Hud.cpp:3308: sprite =
                                         powerup_idx + 141, drawn for the 17 timers in Hud.cpp:3096)
  atlas_code_obj1 (sprite type `code_obj1_4`, `p2_r0`) — the pickup sprites in the world, objects 200..244:
                    objects 200..210     weapon pickups weapon_type 0..10 (hand weapons), 8 animation frames each
                    objects 215..218     weapon pickups weapon_type 15..18 (car weapons), 8 frames each
                    objects 228..240     powerup pickups power_up_indices 0..12, 8 frames each
                    objects 211..214     weapon_type 11..14 — placeholder letters L M N O, 1 frame
                    objects 219..227     weapon_type 19..27 — placeholder letters E F G H I J K L M, 1 frame
                    objects 241..244     power_up_indices 13..16 (Unused) — placeholder letters N O P Q, 1 frame

The big letters in those sprites are the original DMA placeholder art left in the game's sprite banks for slots
that never got real art (and for some powerups whose HUD icon was never drawn); the engine simply draws whatever
sprite sits under the index. They are skipped from the atlas by default (`--placeholders` draws them together with
the letter cells); the description lists every one of them and what the game does with those slots.

Where the code_obj1 index comes from: `ObjectDefinitions::CreateCodeObjectDefinitions` (Source/ObjectDefinitions.cpp:827)
runs `sprite_base` over `gCodeObjectTemplates` (126 templates, 552 sprites) adding each template's `mNumSprites`, so
every definition gets `mBaseSpriteIdx = sprite_base`, `mNumFrames = mNumSprites`. The pickup definitions 200..244
are cloned by the loop at Source/ObjectDefinitions.cpp:1073. `Ped::HandlePickupCollision` (Source/Ped.cpp:2390)
maps `model - 200` to `weapon_type` (200..227) and `model - 228` to `power_up_indices` (228..244); the frames
advance every `mNextFrameMax` ticks (4 for weapons, 3 for powerups).

    REG2_3D_DUMPATLAS=/tmp/gta2-atlas ./reG23D        # once, dumps atlas_user.* and atlas_code_obj1.*
    python3 tools/atlas/weapon_atlas.py --dump /tmp/gta2-atlas --out /tmp/weapon-atlas

Output in --out: atlas_bron_pickupy.png (the one atlas), atlas_bron_pickupy.md (its description and tables) and
atlas_bron_pickupy.json (every placed rectangle in the atlas + the mapping tables).
"""
import argparse
import json
import os
import struct
import sys

from PIL import Image, ImageDraw, ImageFont

BG = (22, 24, 28)
HEAD = (46, 64, 92)
TXT = (242, 240, 232)
SUB = (190, 196, 205)
DIM = (146, 154, 166)
FOOT = (160, 166, 176)
CYA = (150, 200, 255)
GRN = (150, 222, 150)

PAL = "p2_r0"

# weapon_type (Source/enums.hpp:568), 0..23; 24..27 have no enum name
WEAPON_NAMES = [
    "pistol", "smg", "rocket", "shocker", "molotov", "grenade", "shotgun", "electro_batton", "flamethrower",
    "silence_smg", "dual_pistol", "weapon_11", "weapon_12", "weapon_13", "weapon_14", "car_bomb", "oil_stain",
    "car_mines", "car_smg", "tank_main_gun", "fire_truck_gun", "fire_truck_flamethrower", "army_gun_jeep",
    "weapon_0x17", "weapon_24", "weapon_25", "weapon_26", "weapon_27",
]
# HUD icons / pickups that are placeholder letters (the art itself, not a name in the code)
WEAPON_PLACEHOLDER = {11: "L", 12: "M", 13: "N", 14: "O", 24: "J", 25: "K", 26: "L", 27: "M"}
POWERUP_HUD_LETTER = {0: "A", 1: "B", 2: "C", 5: "F", 10: "K", 12: "M",
                      13: "N", 14: "O", 15: "P", 16: "Q"}

# power_up_indices (Source/Player.hpp:23)
POWERUP_NAMES = [
    "Multiplier_0", "ExtraLife_1", "Health_2", "Armor_3", "JailCard_4", "CopBribe_5", "Invulnerability_6",
    "DoubleDamage_7", "FastReload_8", "Electrofingers_9", "Respect_10", "Invisibility_11", "InstantGang_12",
    "Unused_13", "Unused_14", "Unused_15", "Unused_16",
]

# objects enum names that exist in Source/enums.hpp (objects, 200..244)
OBJECT_NAMES = {
    200: "pistol_weapon_200", 201: "machine_gun_weapon_201", 204: "molotov_weapon_204",
    206: "shotgun_weapon_206", 208: "flamethrower_weapon_208",
    230: "health_powerup_230", 231: "armor_powerup_231", 232: "get_out_jail_powerup_232",
    234: "invulnerability_powerup_234", 239: "invisibility_powerup_239",
}

# gCodeObjectTemplates order (Source/ObjectDefinitions.cpp:45..): definition -> (base sprite, frames, frame max)
PICKUP_OBJECTS = {}
for _i in range(11):                       # 200..210: weapon pickups, weapon_type 0..10
    PICKUP_OBJECTS[200 + _i] = dict(base=18 + 8 * _i, frames=8, frame_max=4, kind="weapon", index=_i)
for _i in range(4):                        # 215..218: weapon pickups, weapon_type 15..18 (car weapons)
    PICKUP_OBJECTS[215 + _i] = dict(base=110 + 8 * _i, frames=8, frame_max=4, kind="weapon", index=15 + _i)
for _i, _o in enumerate((211, 212, 213, 214)):
    PICKUP_OBJECTS[_o] = dict(base=106 + _i, frames=1, frame_max=0, kind="letter", index=11 + _i, letter="LMNO"[_i])
for _i, _o in enumerate(range(219, 228)):
    PICKUP_OBJECTS[_o] = dict(base=142 + _i, frames=1, frame_max=0, kind="letter", index=19 + _i,
                              letter="EFGHIJKLM"[_i])
for _i in range(13):                       # 228..240: powerup pickups, power_up_indices 0..12
    PICKUP_OBJECTS[228 + _i] = dict(base=151 + 8 * _i, frames=8, frame_max=3, kind="powerup", index=_i)
for _i, _o in enumerate((241, 242, 243, 244)):
    PICKUP_OBJECTS[_o] = dict(base=255 + _i, frames=1, frame_max=0, kind="unused", index=13 + _i, letter="NOPQ"[_i])

WEAPON_PICKUPS = [200 + i for i in range(11)] + [215 + i for i in range(4)]
POWERUP_PICKUPS = [228 + i for i in range(13)]
LETTER_PICKUPS = [211, 212, 213, 214] + list(range(219, 228)) + [241, 242, 243, 244]
# weapon HUD icons worth showing: the hand weapons 0..10 and the car weapons 15..23 (11..14, 24..27 are letters)
WEAPON_HUD_REAL = [w for w in range(len(WEAPON_NAMES)) if w not in WEAPON_PLACEHOLDER]
POWERUP_HUD_REAL = [p for p in range(len(POWERUP_NAMES)) if p not in POWERUP_HUD_LETTER]


def _font_paths():
    return ("/usr/share/fonts/liberation/LiberationSans-Regular.ttf",
            "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
            "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
            "C:/Windows/Fonts/arial.ttf")


def _font(size, bold=False):
    paths = list(_font_paths())
    if bold:
        paths = [p.replace("-Regular", "-Bold").replace("arial.ttf", "arialbd.ttf") for p in paths] + paths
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


class Page:
    """One dumped sprite page (`atlas_<name>.rgba` + `.json` from REG2_3D_DUMPATLAS)."""

    def __init__(self, folder, name):
        rgba = os.path.join(folder, "atlas_%s.rgba" % name)
        meta = os.path.join(folder, "atlas_%s.json" % name)
        if not (os.path.exists(rgba) and os.path.exists(meta)):
            raise SystemExit("no atlas_%s.{rgba,json} in %s — dump it with REG2_3D_DUMPATLAS=<folder>" % (name, folder))
        raw = open(rgba, "rb").read()
        if raw[:4] != b"RGBA":
            raise SystemExit("%s: not an RGBA page" % rgba)
        width, height = struct.unpack("<II", raw[4:12])
        self.image = Image.frombytes("RGBA", (width, height), raw[12:12 + width * height * 4])
        self.sprites = {s["name"]: s for s in json.load(open(meta))["sprites"]}

    def has(self, name):
        return name in self.sprites

    def crop(self, name):
        s = self.sprites[name]
        return self.image.crop((s["x"], s["y"], s["x"] + s["w"], s["y"] + s["h"]))

    def size(self, name):
        s = self.sprites[name]
        return s["w"], s["h"]


def user_name(index):
    return "user_%03d_%s" % (index, PAL)


def obj_name(index):
    return "code_obj1_%03d_%s" % (index, PAL)


def weapon_hud_index(weapon):
    return 85 + weapon


def powerup_hud_index(powerup):
    return 141 + powerup


class Sheet:
    def __init__(self, width, fonts, record):
        self.width = width
        self.image = Image.new("RGB", (width, 10000), BG)
        self.draw = ImageDraw.Draw(self.image)
        self.rects = []
        self.record = record
        self.margin = 16
        self.label_w = 440
        self.y = 8
        self.f_title, self.f_sub, self.f_sec, self.f_lab, self.f_note, self.f_tiny = fonts

    def text(self, xy, s, font, fill):
        self.draw.text(xy, s, font=font, fill=fill)

    def section(self, title, subtitle=None):
        m = self.margin
        self.y += 8
        self.draw.rectangle([m, self.y, self.width - m, self.y + 24], fill=HEAD)
        self.text((m + 8, self.y + 3), title, self.f_sec, (238, 242, 250))
        self.y += 28
        if subtitle:
            self.text((m + 2, self.y), _fit(self.draw, subtitle, self.f_sub, self.width - 2 * m), self.f_sub, SUB)
            self.y += 16
        self.y += 4

    def place(self, art, x, y, scale, record=None):
        if scale != 1:
            art = art.resize((art.width * scale, art.height * scale), Image.NEAREST)
        self.image.paste(art, (x, y), art)
        if record is not None:
            r = dict(record)
            r.update(x=x, y=y, w=art.width, h=art.height)
            self.rects.append(r)

    def finish(self, path):
        self.image = self.image.crop((0, 0, self.width, self.y + 8))
        self.image.save(path)
        return self.image.size


def build_sheet(dump_folder, out_png, out_md, out_json, scale=2, placeholders=False):
    user = Page(dump_folder, "user")
    code = Page(dump_folder, "code_obj1")
    fonts = (_font(20, True), _font(11), _font(14, True), _font(12, True), _font(10), _font(8, True))

    m = 16
    label_w = 440
    weapon_icons = [(w, user_name(weapon_hud_index(w)))
                    for w in (range(len(WEAPON_NAMES)) if placeholders else WEAPON_HUD_REAL)]
    for _w, n in weapon_icons:
        if not user.has(n):
            raise SystemExit("missing sprite %s in atlas_user" % n)
    powerup_icons = [(p, user_name(powerup_hud_index(p)))
                     for p in (range(len(POWERUP_NAMES)) if placeholders else POWERUP_HUD_REAL)]
    for _p, n in powerup_icons:
        if not user.has(n):
            raise SystemExit("missing sprite %s in atlas_user" % n)

    def frame_names(obj):
        info = PICKUP_OBJECTS[obj]
        names = [obj_name(info["base"] + f) for f in range(info["frames"])]
        for n in names:
            if not code.has(n):
                raise SystemExit("missing sprite %s in atlas_code_obj1" % n)
        return names

    for obj in PICKUP_OBJECTS:
        frame_names(obj)

    wicons_w = max(user.size(n)[0] for _w, n in weapon_icons)
    wicons_h = max(user.size(n)[1] for _w, n in weapon_icons)
    picon_w = max(user.size(n)[0] for _p, n in powerup_icons)
    picon_h = max(user.size(n)[1] for _p, n in powerup_icons)

    def frames_cell(objs):
        ws = [code.size(obj_name(PICKUP_OBJECTS[o]["base"] + f))[0]
              for o in objs for f in range(PICKUP_OBJECTS[o]["frames"])]
        hs = [code.size(obj_name(PICKUP_OBJECTS[o]["base"] + f))[1]
              for o in objs for f in range(PICKUP_OBJECTS[o]["frames"])]
        return max(ws) * scale + 6, max(hs) * scale + 4

    wcell_w, wcell_h = frames_cell(WEAPON_PICKUPS)
    pcell_w, pcell_h = frames_cell(POWERUP_PICKUPS)
    lcell_w, lcell_h = frames_cell(LETTER_PICKUPS)
    lcell_w = max(lcell_w, 46 * scale)
    lcell_h = max(lcell_h, 44)

    icons_cols = 7
    icon_cell_w = max(wicons_w * scale + 16, 200)
    icon_cell_h = wicons_h * scale + 42
    picon_cols = 7
    picon_cell_w = max(picon_w * scale + 16, 130)
    picon_cell_h = picon_h * scale + 42
    letter_cols = 9
    letter_cell_w = lcell_w + 10
    letter_cell_h = lcell_h + 30

    widths = [m * 2 + icons_cols * icon_cell_w,
              m * 2 + label_w + 8 * wcell_w,
              m * 2 + picon_cols * picon_cell_w,
              m * 2 + label_w + 8 * pcell_w]
    if placeholders:
        widths.append(m * 2 + letter_cols * letter_cell_w)
    width = max(widths)

    def record(group, label, sprite, source):
        return dict(group=group, label=label, sprite=sprite, source=source)

    sheet = Sheet(width, fonts, record)

    # --- header ---
    sheet.text((m, sheet.y), "GTA2 / reG2-3D — ATLAS BRONI I PICKUPÓW: IKONY HUD + ANIMOWANE SPRITE'Y", sheet.f_title,
               TXT)
    sheet.y += 28
    for line in (
            "Źródła: atlas_user (user_6, paleta p2) = ikony HUD; atlas_code_obj1 (code_obj1_4, p2) = sprite'y pickupów "
            "w świecie. Dump: REG2_3D_DUMPATLAS=<folder>.",
            "Ikony HUD: broń user_<85+weapon_type> (DrawAmmo, Source/Hud.cpp:3258), powerupy "
            "user_<141+power_up_indices> (DrawPlayerStatsHelper, Source/Hud.cpp:3308; 17 timerów, Hud.cpp:3096).",
            "Pickupy: object 200..244 → CodeObjectTemplate w gCodeObjectTemplates (Source/ObjectDefinitions.cpp:827) "
            "sumuje mNumSprites → mBaseSpriteIdx; 8 klatek obraca pickup, mNextFrameMax = tempo (4 broń / 3 powerup).",
            "Pominięto literowe placeholdery (weapon_type 11..14, 24..27; powerupy 0..2, 5, 10, 12..16; obiekty "
            "211..214, 219..227, 241..244) — oryginalny art-zaślepka z banku sprite'ów GTA2. Dorysowuje je "
            "--placeholders; opis: atlas_bron_pickupy.md."):
        sheet.text((m, sheet.y), _fit(sheet.draw, line, sheet.f_sub, width - 2 * m), sheet.f_sub, SUB)
        sheet.y += 14
    sheet.y += 8

    def pickup_label(obj):
        info = PICKUP_OBJECTS[obj]
        if info["kind"] == "weapon":
            w = WEAPON_NAMES[info["index"]]
            return "obj %d — %s" % (obj, w), "weapon_type %d `%s`" % (info["index"], w)
        p = POWERUP_NAMES[info["index"]]
        return "obj %d — %s" % (obj, p), "power_up_indices %d `%s`" % (info["index"], p)

    # --- 1. weapon HUD icons ---
    title = "1. BROŃ — IKONY HUD  (user 85..112 = weapon_type 0..27)  •  sprite = user_<85+ammo_idx> (Hud.cpp:3266)"
    if placeholders:
        subtitle = ("Wszystkie 28 slotów: 85..95 bronie ręczne weapon_type 0..10, 100..108 bronie pojazdów 15..23, "
                    "96..99 i 109..112 literowe placeholdery (L M N O / J K L M).")
    else:
        subtitle = ("20 ikon z prawdziwym artem: bronie ręczne weapon_type 0..10 (z nich build_weapon.py czyta wymiary "
                    "modeli 3D) i bronie pojazdów 15..23. Pominięto literowe placeholdery 11..14 (L M N O) i 24..27 "
                    "(J K L M).")
    sheet.section(title, subtitle)
    for i, (weapon, sprite) in enumerate(weapon_icons):
        wname = WEAPON_NAMES[weapon]
        cx = m + (i % icons_cols) * icon_cell_w
        cy = sheet.y + (i // icons_cols) * icon_cell_h
        art = user.crop(sprite)
        w, h = art.size
        sheet.place(art, cx + (icon_cell_w - w * scale) // 2, cy + (wicons_h - h) * scale // 2, scale,
                    record("weapon_hud", "weapon_type %d %s" % (weapon, wname), sprite, "user"))
        sheet.text((cx + 2, cy + wicons_h * scale + 4),
                   _fit(sheet.draw, "wt %d %s" % (weapon, wname), sheet.f_lab, icon_cell_w - 4), sheet.f_lab, TXT)
        note = "user_%03d  %dx%d" % (weapon_hud_index(weapon), w, h)
        if weapon in WEAPON_PLACEHOLDER:
            note += "  (litera %s)" % WEAPON_PLACEHOLDER[weapon]
        sheet.text((cx + 2, cy + wicons_h * scale + 18),
                   _fit(sheet.draw, note, sheet.f_note, icon_cell_w - 4), sheet.f_note, DIM)
    sheet.y += ((len(weapon_icons) + icons_cols - 1) // icons_cols) * icon_cell_h

    # --- 2. weapon pickup sprites ---
    sheet.section("2. BROŃ — SPRITE'Y PICKUPÓW W ŚWIECIE  (code_obj1; obiekty 200..210 i 215..218, 8 klatek obrotu)",
                  "HandlePickupCollision (Source/Ped.cpp:2390): object model 200..227 → weapon_type model - 200. "
                  "200..210 = bronie ręczne 0..10, 215..218 = bronie pojazdów 15..18; każdy to 8 sprite'ów code_obj1.")
    for obj in WEAPON_PICKUPS:
        info = PICKUP_OBJECTS[obj]
        names = frame_names(obj)
        head, note = pickup_label(obj)
        hx = m + label_w
        sheet.text((m + 2, sheet.y + 2), _fit(sheet.draw, head, sheet.f_lab, label_w - 6), sheet.f_lab, TXT)
        second = OBJECT_NAMES.get(obj)
        if second:
            sheet.text((m + 2, sheet.y + 17), "objects::%s" % second, sheet.f_note, GRN)
        sheet.text((m + 2, sheet.y + 29), "code_obj1 %d..%d  (%d kl.)  mNextFrameMax %d" %
                   (info["base"], info["base"] + info["frames"] - 1, info["frames"], info["frame_max"]),
                   sheet.f_note, CYA)
        sheet.text((m + 2, sheet.y + 41), _fit(sheet.draw, "ikona HUD: %s (%s)" %
                                                (user_name(weapon_hud_index(info["index"])), note),
                                                sheet.f_note, label_w - 6), sheet.f_note, DIM)
        for f, n in enumerate(names):
            art = code.crop(n)
            aw, ah = art.size
            cx = hx + f * wcell_w
            sheet.place(art, cx + (wcell_w - aw * scale) // 2, sheet.y + (wcell_h - ah * scale) // 2, scale,
                        record("weapon_pickup", "obj %d wt %d %s frame %d" % (obj, info["index"], note, f), n,
                               "code_obj1"))
            sheet.text((cx + 2, sheet.y + wcell_h + 1), "+%d" % (info["base"] + f), sheet.f_tiny, DIM)
        sheet.y += wcell_h + 16

    # --- 3. powerup HUD icons ---
    title = "3. POWERUPY — IKONY HUD  (user 141..157 = power_up_indices 0..16)  •  sprite = user_<141+powerup_idx>"
    if placeholders:
        subtitle = ("Wszystkie 17 timerów mPowerUpTimers: prawdziwy art 3, 4, 6, 7, 8, 9, 11; litery-placeholdery "
                    "A B C (0..2), F (5), K (10), M (12), N O P Q (13..16).")
    else:
        subtitle = ("7 ikon z prawdziwym artem: Armor_3, JailCard_4, Invulnerability_6, DoubleDamage_7, FastReload_8, "
                    "Electrofingers_9, Invisibility_11. Pominięto literowe placeholdery (0..2 = A B C, 5 = F, "
                    "10 = K, 12 = M, 13..16 = N O P Q).")
    sheet.section(title, subtitle)
    for i, (powerup, sprite) in enumerate(powerup_icons):
        pname = POWERUP_NAMES[powerup]
        cx = m + (i % picon_cols) * picon_cell_w
        cy = sheet.y + (i // picon_cols) * picon_cell_h
        art = user.crop(sprite)
        w, h = art.size
        sheet.place(art, cx + (picon_cell_w - w * scale) // 2, cy + (picon_h - h) * scale // 2, scale,
                    record("powerup_hud", "power_up_indices %d %s" % (powerup, pname), sprite, "user"))
        sheet.text((cx + 2, cy + picon_h * scale + 4),
                   _fit(sheet.draw, "pu %d %s" % (powerup, pname), sheet.f_lab, picon_cell_w - 4), sheet.f_lab, TXT)
        note = "user_%03d  %dx%d" % (powerup_hud_index(powerup), w, h)
        if powerup in POWERUP_HUD_LETTER:
            note += "  (litera %s)" % POWERUP_HUD_LETTER[powerup]
        sheet.text((cx + 2, cy + picon_h * scale + 18),
                   _fit(sheet.draw, note, sheet.f_note, picon_cell_w - 4), sheet.f_note, DIM)
    sheet.y += ((len(powerup_icons) + picon_cols - 1) // picon_cols) * picon_cell_h

    # --- 4. powerup pickup sprites ---
    sheet.section("4. POWERUPY — SPRITE'Y PICKUPÓW W ŚWIECIE  (code_obj1, obiekty 228..240, 8 klatek obrotu)",
                  "CollectPowerUp(model - 228) (Source/Ped.cpp:2418) mapuje object 228..244 na power_up_indices 0..16; "
                  "tu 0..12 (228..240), 8 klatek każdy, animacja co mNextFrameMax 3.")
    for obj in POWERUP_PICKUPS:
        info = PICKUP_OBJECTS[obj]
        names = frame_names(obj)
        head, note = pickup_label(obj)
        hx = m + label_w
        sheet.text((m + 2, sheet.y + 2), _fit(sheet.draw, head, sheet.f_lab, label_w - 6), sheet.f_lab, TXT)
        second = OBJECT_NAMES.get(obj)
        if second:
            sheet.text((m + 2, sheet.y + 17), "objects::%s" % second, sheet.f_note, GRN)
        sheet.text((m + 2, sheet.y + 29), "code_obj1 %d..%d  (%d kl.)  mNextFrameMax %d" %
                   (info["base"], info["base"] + info["frames"] - 1, info["frames"], info["frame_max"]),
                   sheet.f_note, CYA)
        hud_note = "ikona HUD: %s (%s)%s" % (
            user_name(powerup_hud_index(info["index"])), note,
            "" if placeholders or info["index"] not in POWERUP_HUD_LETTER
            else " — litera %s, pominięta w sekcji 3" % POWERUP_HUD_LETTER[info["index"]])
        sheet.text((m + 2, sheet.y + 41), _fit(sheet.draw, hud_note, sheet.f_note, label_w - 6), sheet.f_note, DIM)
        for f, n in enumerate(names):
            art = code.crop(n)
            aw, ah = art.size
            cx = hx + f * pcell_w
            sheet.place(art, cx + (pcell_w - aw * scale) // 2, sheet.y + (pcell_h - ah * scale) // 2, scale,
                        record("powerup_pickup", "obj %d pu %d %s frame %d" % (obj, info["index"], note, f), n,
                               "code_obj1"))
            sheet.text((cx + 2, sheet.y + pcell_h + 1), "+%d" % (info["base"] + f), sheet.f_tiny, DIM)
        sheet.y += pcell_h + 16

    # --- 5. single-frame letter pickups (only with --placeholders) ---
    if placeholders:
        sheet.section("5. JEDNOKLATKOWE LITERY — PLACEHOLDERY  (code_obj1; obiekty 211..214, 219..227, 241..244)",
                      "objects 211..214 = weapon_type 11..14 (L M N O), 219..227 = weapon_type 19..27 (E..M), "
                      "241..244 = power_up_indices 13..16 (N O P Q). Jeden sprite, bez animacji.")
        for i, obj in enumerate(LETTER_PICKUPS):
            info = PICKUP_OBJECTS[obj]
            n = frame_names(obj)[0]
            cx = m + (i % letter_cols) * letter_cell_w
            cy = sheet.y + (i // letter_cols) * letter_cell_h
            art = code.crop(n)
            aw, ah = art.size
            sheet.place(art, cx + (letter_cell_w - aw * scale) // 2, cy + (44 - ah * scale) // 2, scale,
                        record("letter_pickup", "obj %d litera %s" % (obj, info["letter"]), n, "code_obj1"))
            sheet.text((cx + 2, cy + 46), "obj %d %s  L%d" % (obj, info["letter"], info["index"]), sheet.f_note, TXT)
            sheet.text((cx + 2, cy + 58), "code_obj1 %d" % info["base"], sheet.f_tiny, DIM)
        sheet.y += ((len(LETTER_PICKUPS) + letter_cols - 1) // letter_cols) * letter_cell_h

    # --- footer ---
    sheet.y += 6
    foot = [
        "Klatki pickupów: kafel = sprite code_obj1 <base+klatka>; animacja objectu to mNumFrames klatek po kolei "
        "(co mNextFrameMax). Paleta: sprites_2 (p2_r0) — tło sprite'ów jest przezroczyste (kolor 0).",
    ]
    if not placeholders:
        foot.append("Litery (A B C, F, K, M, N O P Q, E..M) to oryginalne placeholdery z banku sprite'ów GTA2 dla "
                    "slotów, które nie dostały prawdziwego artu — pominięte; `--placeholders` je dorysowuje.")
    foot += [
        "Pełne tabele (weapon_type ↔ HUD ↔ object ↔ sprite, power_up_indices ↔ HUD ↔ object ↔ sprite) "
        "w atlas_bron_pickupy.md obok; prostokąty w atlasie i źródła w atlas_bron_pickupy.json.",
        "Generator: tools/atlas/weapon_atlas.py --dump <folder REG2_3D_DUMPATLAS> --out <katalog> [--scale N] "
        "[--placeholders].",
    ]
    for line in foot:
        sheet.text((m, sheet.y), _fit(sheet.draw, line, sheet.f_note, width - 2 * m), sheet.f_note, FOOT)
        sheet.y += 14

    size = sheet.finish(out_png)
    write_description(out_md, placeholders)
    manifest = {
        "image": os.path.basename(out_png), "width": size[0], "height": size[1], "scale": scale,
        "placeholdersShown": placeholders,
        "sources": {"weapon_hud": "user_085..user_112 (p2_r0)", "powerup_hud": "user_141..user_157 (p2_r0)",
                    "pickups": "code_obj1 (p2_r0), objects 200..244"},
        "weaponTypes": [dict(weaponType=i, name=WEAPON_NAMES[i], hudSprite=user_name(weapon_hud_index(i)),
                             hudLetter=WEAPON_PLACEHOLDER.get(i),
                             pickObject=(200 + i) if i < 11 else ((215 + i - 15) if 15 <= i <= 18 else None),
                             pickPickupBase=(PICKUP_OBJECTS[200 + i]["base"] if i < 11 else
                                             (PICKUP_OBJECTS[215 + i - 15]["base"] if 15 <= i <= 18 else None)),
                             pickFrames=(PICKUP_OBJECTS[200 + i]["frames"] if i < 11 else
                                         (PICKUP_OBJECTS[215 + i - 15]["frames"] if 15 <= i <= 18 else None)),
                             placeholderLetter=WEAPON_PLACEHOLDER.get(i)) for i in range(len(WEAPON_NAMES))],
        "powerups": [dict(index=i, name=POWERUP_NAMES[i], hudSprite=user_name(powerup_hud_index(i)),
                          hudLetter=POWERUP_HUD_LETTER.get(i),
                          pickObject=228 + i, pickPickupBase=PICKUP_OBJECTS[228 + i]["base"],
                          pickFrames=PICKUP_OBJECTS[228 + i]["frames"]) for i in range(len(POWERUP_NAMES))],
        "pickupObjects": [dict(object=obj, kind=PICKUP_OBJECTS[obj]["kind"], name=OBJECT_NAMES.get(obj),
                               base=PICKUP_OBJECTS[obj]["base"], frames=PICKUP_OBJECTS[obj]["frames"],
                               frameMax=PICKUP_OBJECTS[obj]["frame_max"],
                               index=PICKUP_OBJECTS[obj].get("index"),
                               letter=PICKUP_OBJECTS[obj].get("letter"))
                          for obj in sorted(PICKUP_OBJECTS)],
        "rects": sheet.rects,
    }
    with open(out_json, "w", encoding="utf-8") as handle:
        json.dump(manifest, handle, indent=1)
    return size


def write_description(md_path, placeholders=False):
    lines = []
    add = lines.append
    add("# Atlas broni i pickupów — ikony HUD + animowane sprite'y (reG2-3D / GTA2)")
    add("")
    add("Źródło pikseli: zrzut sprite'ów gry `REG2_3D_DUMPATLAS=<katalog>` (`atlas_user.rgba/json` — typ `user_6`; "
        "`atlas_code_obj1.rgba/json` — typ `code_obj1_4`), paleta „sprites_2” (`p2_r0`, tło przezroczyste).")
    add("")
    add("W atlasie `atlas_bron_pickupy.png`:")
    add("")
    if placeholders:
        add("1. **Broń — ikony HUD** `user_085..user_112` = `weapon_type` 0..27 — wszystkie 28 slotów: bronie ręczne "
            "0..10, bronie pojazdów 15..23 i litery-placeholdery 11..14 (L M N O) / 24..27 (J K L M).")
        add("2. **Broń — sprite'y pickupów** `code_obj1` obiektów 200..210 (weapon_type 0..10) i 215..218 "
            "(weapon_type 15..18), 8 klatek obrotu każdy.")
        add("3. **Powerupy — ikony HUD** `user_141..user_157` = `power_up_indices` 0..16 — wszystkie 17 timerów: "
            "prawdziwy art 3, 4, 6, 7, 8, 9, 11 i litery-placeholdery 0..2, 5, 10, 12..16.")
        add("4. **Powerupy — sprite'y pickupów** `code_obj1` obiektów 228..240 (8 klatek obrotu każdy).")
        add("5. **Jednoklatkowe litery** `code_obj1` obiektów 211..214, 219..227, 241..244.")
    else:
        add("1. **Broń — ikony HUD** `user_085..user_112` = `weapon_type` 0..27 — pokazane tylko sloty z prawdziwym "
            "artem: bronie ręczne 0..10 i bronie pojazdów 15..23 (20 ikon). Pominięte litery-placeholdery: 11..14 "
            "(`user_096..099` = L M N O) i 24..27 (`user_109..112` = J K L M).")
        add("2. **Broń — sprite'y pickupów** `code_obj1` obiektów 200..210 (weapon_type 0..10) i 215..218 "
            "(weapon_type 15..18 = bronie pojazdów), 8 klatek obrotu każdy.")
        add("3. **Powerupy — ikony HUD** `user_141..user_157` = `power_up_indices` 0..16 — pokazane 7 z prawdziwym "
            "artem: 3 Armor, 4 JailCard, 6 Invulnerability, 7 DoubleDamage, 8 FastReload, 9 Electrofingers, "
            "11 Invisibility. Pominięte litery-placeholdery: 0..2 (A B C), 5 (F), 10 (K), 12 (M), 13..16 (N O P Q).")
        add("4. **Powerupy — sprite'y pickupów** `code_obj1` obiektów 228..240 (8 klatek obrotu każdy).")
    add("")
    add("`--placeholders` dorysowuje wszystkie literowe komórki (HUD i jednoklatkowe pickupy 211..214, 219..227, "
        "241..244). Opis liter: sekcja „Litery-placeholdery” na końcu.")
    add("")
    add("## Skąd się biorą indeksy sprite'ów pickupów")
    add("")
    add("- `ObjectDefinitions::CreateCodeObjectDefinitions` (`Source/ObjectDefinitions.cpp:827`) przechodzi "
        "`gCodeObjectTemplates` (126 szablonów, 552 sprite'y) i nadaje każdemu `ObjectDefinition` "
        "`mBaseSpriteIdx = sprite_base` (suma `mNumSprites` poprzednich szablonów) oraz `mNumFrames = mNumSprites`.")
    add("- Pętla `for (def_idx = 200; def_idx - 200 <= 44; def_idx++)` (`Source/ObjectDefinitions.cpp:1073`) klonuje "
        "definicje 200..244 i ustawia `mBehaviorType`: `pickup_6 → pickup_physics_7`, reszta "
        "`pickup_physics_animated_9`.")
    add("- `Ped::HandlePickupCollision` (`Source/Ped.cpp:2390`): `model - 200` → `AddWeaponWithAmmo(weapon_type, ammo)` "
        "dla objectów 200..227, `model - 228` → `CollectPowerUp(power_up_indices)` dla 228..244. "
        "`Ped::SpawnWeaponOnDeath` (`Source/Ped.cpp:2437`) tworzy obiekty 200..210 dla `weapon_type` 0..10.")
    add("- Kadry animacji: `Object_5C.cpp:1612-1616` przesuwa `mFrameIdx` co `mNextFrameMax` ticków do `mNumFrames` "
        "i zapętla. `mNextFrameMax` = 4 dla broni (200..210, 215..218), 3 dla powerupów (228..240).")
    add("")
    add("## 1. Bronie — ikony HUD (`user` 85..112 = `weapon_type` 0..27)")
    add("")
    add("| weapon_type | nazwa (`Source/enums.hpp:568`) | sprite HUD | uwagi |")
    add("| --- | --- | --- | --- |")
    for i in range(len(WEAPON_NAMES)):
        note = ""
        if i in WEAPON_PLACEHOLDER:
            note = ("litera-placeholder **%s** (nazwa z enum: `%s`) — pominięta w atlasie" %
                    (WEAPON_PLACEHOLDER[i], WEAPON_NAMES[i]))
        elif i >= 24:
            note = "brak w enumie `weapon_type`"
        add("| %d | `%s` | `user_%03d` | %s |" % (i, WEAPON_NAMES[i], weapon_hud_index(i), note))
    add("")
    add("Ikony 85..95 są wzorcem, z którego `tools/models/blender/build_weapon.py` wymierza modele 3D "
        "(`wpn_0..wpn_10.glb`, turny 458–464, 578).")
    add("")
    add("## 2. Bronie — sprite'y pickupów (`code_obj1`, obiekty 200..210 i 215..218, 8 klatek)")
    add("")
    add("| object | nazwa w `objects` | `weapon_type` | sprite code_obj1 | klatek | mNextFrameMax |")
    add("| --- | --- | --- | --- | --- | --- |")
    for obj in WEAPON_PICKUPS:
        info = PICKUP_OBJECTS[obj]
        add("| %d | %s | %d `%s` | %d..%d | %d | %d |" % (
            obj, ("`objects::%s`" % OBJECT_NAMES[obj]) if obj in OBJECT_NAMES else "—",
            info["index"], WEAPON_NAMES[info["index"]], info["base"], info["base"] + info["frames"] - 1,
            info["frames"], info["frame_max"]))
    add("")
    add("Obiekty 215..218 to pickupy broni pojazdów (`weapon_type` 15..18: `car_bomb`, `oil_stain`, `car_mines`, "
        "`car_smg`) — `HandlePickupCollision` liczy `model - 200` = 15..18 (`Ped.cpp:2410`).")
    add("")
    add("## 3. Powerupy — ikony HUD (`user` 141..157 = `power_up_indices` 0..16)")
    add("")
    add("| powerup | nazwa (`Source/Player.hpp:23`) | sprite HUD | pickup object | pickupy code_obj1 | klatek |")
    add("| --- | --- | --- | --- | --- | --- |")
    for i in range(len(POWERUP_NAMES)):
        obj = 228 + i
        info = PICKUP_OBJECTS[obj]
        note = (" **litera %s**" % POWERUP_HUD_LETTER[i]) if i in POWERUP_HUD_LETTER else ""
        add("| %d | `%s` | `user_%03d`%s | %d%s | %d..%d | %d |" % (
            i, POWERUP_NAMES[i], powerup_hud_index(i), note, obj,
            (" (`objects::%s`)" % OBJECT_NAMES[obj]) if obj in OBJECT_NAMES else "",
            info["base"], info["base"] + info["frames"] - 1, info["frames"]))
    add("")
    add("Uwaga: art HUD kilku powerupów to litery-placeholdery (0–2 = A B C, 5 = F, 10 = K, 12 = M, 13–16 = N O P Q) — "
        "tak jest w `atlas_user`, nie jest to błąd zrzutu. `Player.hpp:40`: `Unused_13..16` = „pickups 241–244, "
        "whose HUD and pickup sprites are the placeholder letters N to Q”.")
    add("")
    add("## 4. Powerupy — sprite'y pickupów (`code_obj1`, obiekty 228..240, 8 klatek)")
    add("")
    add("| object | nazwa w `objects` | `power_up_indices` | sprite code_obj1 | klatek | mNextFrameMax |")
    add("| --- | --- | --- | --- | --- | --- |")
    for obj in POWERUP_PICKUPS:
        info = PICKUP_OBJECTS[obj]
        add("| %d | %s | %d `%s` | %d..%d | %d | %d |" % (
            obj, ("`objects::%s`" % OBJECT_NAMES[obj]) if obj in OBJECT_NAMES else "—",
            info["index"], POWERUP_NAMES[info["index"]], info["base"], info["base"] + info["frames"] - 1,
            info["frames"], info["frame_max"]))
    add("")
    add("## Litery-placeholdery — ciekawostka")
    add("")
    add("Duże litery widoczne w zrzucie (`A B C`, `F`, `K`, `M`, `N O P Q`, `E F G H I J K L M`, `L M N O`, `J K L M`) to "
        "**oryginalna grafika-zaślepka z banku sprite'ów GTA2** (DMA Design), a nie błąd zrzutu ani font. Leżą w "
        "`atlas_user` / `atlas_code_obj1` pod indeksami, które kod gry po prostu rysuje:")
    add("")
    add("| gdzie gra to rysuje | co to jest | litery |")
    add("| --- | --- | --- |")
    add("| HUD broni: `user_<85 + ammo_idx>` (`DrawAmmo`, `Hud.cpp:3258-3267`) | ikona aktualnej broni | "
        "`weapon_type` 11..14 → **L M N O** (`user_096..099`), 24..27 → **J K L M** (`user_109..112`) |")
    add("| HUD powerupów: `user_<141 + powerup_idx>` (`DrawPlayerStatsHelper`, `Hud.cpp:3308-3315`, pętla timerów "
        "`Hud.cpp:3096-3102`) | ikona aktywnego timera `mPowerUpTimers[17]` | 0 Multiplier → **A**, 1 ExtraLife → "
        "**B**, 2 Health → **C**, 5 CopBribe → **F**, 10 Respect → **K**, 12 InstantGang → **M**, 13..16 Unused → "
        "**N O P Q** |")
    add("| pickup broni w świecie: `code_obj1` objectów 200..227 (`HandlePickupCollision`, `Ped.cpp:2410`: `model - 200` "
        "= `weapon_type`) | jednoklatkowy sprite pickupu | 211..214 (weapon 11..14) → **L M N O**, 219..227 "
        "(weapon 19..27) → **E F G H I J K L M** |")
    add("| pickup powerupu: `code_obj1` objectów 241..244 (`model - 228` = `power_up_indices` 13..16) | jednoklatkowy "
        "sprite pickupu | **N O P Q** |")
    add("")
    add("**Skąd się wzięły.** `weapon_type` ma 28 slotów (`Player::mWeapons[28]`, `Source/Player.hpp:442`), a "
        "`power_up_indices` 17 timerów (`Player.hpp:23`). Część slotów nigdy nie dostała prawdziwego artu:")
    add("- bronie `weapon_11..14` (luka między `dual_pistol` 10 a broniami pojazdów 15..23) i `weapon_24..27` (koniec "
        "tablicy) — HUD i pickup to litery;")
    add("- powerupy `Unused_13..16` — `Player.hpp:40`: „13-16: pickups 241-244, whose HUD and pickup sprites are the "
        "placeholder letters N to Q”;")
    add("- część zaimplementowanych powerupów też ma w HUD tylko litery (Multiplier 0 = A, ExtraLife 1 = B, Health 2 = "
        "C, CopBribe 5 = F, Respect 10 = K, InstantGang 12 = M) — ich ikona HUD nigdy nie powstała, mimo że "
        "`CollectPowerUp` je obsługuje;")
    add("- pickupy broni 19..23 (`tank_main_gun`..`weapon_0x17`) mają prawdziwe ikony HUD (`user_104..108`), ale ich "
        "pickup na ulicy (obiekty 219..223) to litery **E F G H I**.")
    add("")
    add("**Do czego one służą w grze.** Silnik nie ma o nich żadnej wiedzy — rysuje sprite pod indeksem `85 + ammo_idx`, "
        "`141 + powerup_idx` albo `code_obj1 <base objectu>`. Litera pojawia się, gdy gra trafi w taki slot: skrypt "
        "misji / debug postawi na ulicy obiekt 211..214, 219..227 albo 241..244 (podniesienie woła "
        "`AddWeaponWithAmmo(weapon_type)` albo `CollectPowerUp(powerup_idx)` i tekst `c<model+56>` w "
        "`Hud_PickupText::ShowPickupText`), gracz dostanie przez cheat/debug broń 11..14 lub 24..27, albo timer "
        "powerupu 13..16 (`CollectPowerUp` gałąź `default` ustawia `mPowerUpTimers[idx] = 1`, więc HUD mignie literą "
        "N/O/P/Q). Normalnie w grze `SelectNextOrPrevWeapon` kończy listę broni pieszych na `car_bomb` (15), więc "
        "slotów 11..14 i 24..27 nie da się wybrać — to **relikty po niedokończonych slotach** (art-zaślepka), które "
        "zostały w danych oryginału.")
    add("")
    add("## 5. Jednoklatkowe litery (`code_obj1`)")
    add("")
    add("| object | sprite code_obj1 | litera | co to w kodzie |")
    add("| --- | --- | --- | --- |")
    for obj in LETTER_PICKUPS:
        info = PICKUP_OBJECTS[obj]
        if info["kind"] == "unused":
            what = "`power_up_indices %d` (`%s`, nieużywane)" % (info["index"], POWERUP_NAMES[info["index"]])
        else:
            what = "`weapon_type %d` (`%s`, placeholder)" % (info["index"], WEAPON_NAMES[info["index"]])
        add("| %d | %d | **%s** | %s |" % (obj, info["base"], info["letter"], what))
    add("")
    add("## Kod generujący modele 3D broni")
    add("")
    add("- `tools/models/blender/build_weapon.py` — generator `wpn_0..wpn_10.glb` (Blender 5.3, 11 broni "
        "`weapon_type` 0..10; każda w rest-pose dłoni pieszego, w skali `SCALE = 0.72` względem przestrzeni ikon HUD, "
        "`SUPPORT` = punkt lewej dłoni dla broni dwuręcznych, budżet `BUDGET = 700` trójkątów).")
    add("- `tools/models/weapon_sheet.py` — arkusz kontaktowy: model 3D z boku / z góry / 3/4 obok ikony HUD "
        "(`--atlas <folder dumpa>`).")
    add("- `tools/models/modelsheet.py` — rasteryzer używany przez `weapon_sheet.py`.")
    add("")
    open(md_path, "w", encoding="utf-8").write("\n".join(lines) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--dump", default=os.environ.get("REG2_3D_DUMPATLAS", ""),
                        help="folder with atlas_user.* and atlas_code_obj1.* (REG2_3D_DUMPATLAS output)")
    parser.add_argument("--out", default="weapon-atlas", help="output folder")
    parser.add_argument("--scale", type=int, default=2, help="pixel scale of the sprites in the atlas (default 2)")
    parser.add_argument("--placeholders", action="store_true",
                        help="also draw the placeholder-letter cells (weapon 11..14/24..27, powerup letter icons, "
                             "objects 211..214, 219..227, 241..244)")
    args = parser.parse_args()
    if not args.dump:
        parser.error("--dump <folder> (REG2_3D_DUMPATLAS output) is required (or set REG2_3D_DUMPATLAS)")
    os.makedirs(args.out, exist_ok=True)
    png = os.path.join(args.out, "atlas_bron_pickupy.png")
    md = os.path.join(args.out, "atlas_bron_pickupy.md")
    js = os.path.join(args.out, "atlas_bron_pickupy.json")
    width, height = build_sheet(args.dump, png, md, js, args.scale, args.placeholders)
    print("%s %dx%d" % (png, width, height))
    print("%s" % md)
    print("%s" % js)
    return 0


if __name__ == "__main__":
    sys.exit(main())
