"""Every frame of the player's character, laid out on one sheet.

The pedestrian atlas (`ped` / `ped_stand` / `ped_lie`) holds three characters of 158 sprites each: civilians (base 0),
the character block the player is drawn with (`ped_graphic_type::character_1`, base 158) and the cops (base 316).
A character is a list of animations, each a run of consecutive sprites: the run's start is its offset in the block
and the frame is `Char::UpdateAnimState`'s `newId = baseId + offset + mAnimationFrame`. The block carries no
directions — the game draws the sprite rotated by `Sprite::mRotation` — so `index % 8` is the frame inside a run, not
a facing.

The player wears **`ped_remap_player` (25)**, not the block's base palette (remap 0): remap 0 is the same body in a
long-sleeved suit, while look 25 is the hero — black T-shirt, bare arms. The remap is the palette the game swaps in
under the sprites (`Char::UpdateAnimState` -> `SetRemap`), so the frames are read at remap 25.

    python3 tools/atlas/player_atlas.py --sty ste.sty --scale 8 --out tools/atlas/player-atlas
    python3 tools/atlas/player_atlas.py --dump /tmp/gta2-atlas --out tools/atlas/player-atlas
    python3 tools/atlas/player_atlas.py --atlases "$GTA2_DIR/addons/atlases" --out tools/atlas/player-atlas

Output, in --out:

    player_native.png    the 158 sprites at the game's own pixel size on a flat background (rows = groups of eight
                         consecutive indices, columns = frame inside the group, empty cells at the block's ends)
    player_labelled.png  the same at --scale times the size (default 4) with the sprite index and offset under each
                         cell
    player_anims.png     the same art grouped into the game's animations (one row per animation, frames left to right)
    manifest.json        both layouts: per frame its index, offset, animation and pixel rectangle

The art is the game's own: `--sty` reads the sprites and the ped remap palette straight out of a style file
(`ste.sty`/`wil.sty`/`bil.sty` — the three share the sprite pages, the palettes differ in district grade; a bare
name is looked up in the game data folder); `--dump` is the exact pixels of `REG2_3D_DUMPATLAS`; without either the
upscaled `ped_stand` / `ped_lie` pages the model tools read are cropped and scaled back down to the game's pixel
size. `--remap -1` keeps each sprite's own palette instead of a ped remap.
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

# ped_graphic_type::character_1 - the block the player's sprite id is baseId from (Char::UpdateAnimState)
PLAYER_BASE = 158
PLAYER_SPRITES = 158
COLUMNS = 8
PAD = 4
# ped_remap_enum::ped_remap_player: the look the player's ped is given (black T-shirt, bare arms)
PLAYER_REMAP = 25

# The states/animations of the block, read out of `Char::UpdateAnimState` (Source/char.cpp:701-1666) and the
# Char_Anim_state enum (Source/enums.hpp:497, Source/char_anim_state_more.hpp): (offset, frames, name). The game
# draws sprite `baseId + offset + mAnimationFrame` (`newId` in the state's branch). Runs overlap on purpose: one
# run can be borrowed by another state (0..7 is reused while `bDoorOffsetLarge` in the car states; the exit frames
# 33..36 play as 36, 35, 34, 33; the jumping's mAnimationFrame 8 lands on offset 23).
ANIMATIONS = [
    (0, 8, "Walking_0: walk"),
    (8, 8, "Running_1: run"),
    (37, 8, "Walking_0 + weapon_ofs 37"),
    (45, 8, "Running_1 + weapon_ofs 37 + 8"),
    (143, 6, "Walking_0, mCharState == 0"),
    (135, 6, "Running_1, mCharState == 0"),
    (53, 4, "Standing_2"),
    (139, 1, "Standing_2 attacking / Unknown_3"),
    (57, 8, "Standing_2, mCharState Smoking_35"),
    (115, 8, "Punching_4 standing"),
    (123, 8, "Punching_4 moving"),
    (16, 9, "Jumping_5 (frame 8 = landing)"),
    (24, 4, "Carjacking: frames 0..3 (door)"),
    (32, 4, "Carjacking: frames 4..7 (step in)"),
    (28, 4, "Carjacking: frames 9..12 (pull driver) / exit 4..7"),
    (33, 4, "Exiting_Car_7: frames 0..3 (36,35,34,33)"),
    (36, 1, "Getting_pulled_out_of_car_8"),
    (65, 8, "Knocked_Down_Hit_Front_15"),
    (73, 8, "Knocked_Down_Hit_Behind_16"),
    (81, 17, "Normal_Fall_11 / Lethal_Fall_12"),
    (72, 1, "Lying_On_Floor_10 / Lying_Pose_13"),
    (80, 1, "Lying_Pose_14"),
    (156, 1, "Lying_Pose_19"),
    (157, 1, "Lying_Pose_20"),
    (155, 1, "Charred_Corpse_21"),
    (151, 5, "Electrocuted_17"),
]


def used_offsets():
    """Which of the block's 158 frame offsets any run references."""
    used = [False] * PLAYER_SPRITES
    for start, frames, _name in ANIMATIONS:
        for i in range(start, min(start + frames, PLAYER_SPRITES)):
            used[i] = True
    return used


def unused_runs():
    """The runs of the block no `Char_Anim_state` references: (offset, frames, name)."""
    used = used_offsets()
    runs = []
    i = 0
    while i < PLAYER_SPRITES:
        if used[i]:
            i += 1
            continue
        j = i
        while j < PLAYER_SPRITES and not used[j]:
            j += 1
        runs.append((i, j - i, "unused (no state references these frames)"))
        i = j
    return runs


def anim_of(offset):
    """The animation a block offset belongs to: the run that contains it, else the nearest run below it."""
    for start, frames, name in ANIMATIONS:
        if start <= offset < start + frames:
            return start, name
    starts = [row for row in ANIMATIONS if row[0] <= offset]
    return (max(starts)[0], max(starts)[2]) if starts else (-1, "")


def virtual_offsets(counts):
    """gtx_0x106C::ConvertToVirtualOffsets: counts -> the base of each block after the previous blocks."""
    offsets = [0] * len(counts)
    for i in range(len(counts) - 1, 0, -1):
        offsets[i] = counts[i - 1]
    for i in range(1, len(counts)):
        offsets[i] += offsets[i - 1]
    return offsets


def sty_chunks(path):
    """The `GBST` style's chunks: {tag: bytes}."""
    with open(path, "rb") as handle:
        data = handle.read()
    if data[:4] != b"GBST":
        raise SystemExit("%s: not a GBST style file" % path)
    chunks = {}
    pos = 6
    while pos + 8 <= len(data):
        tag = data[pos:pos + 4]
        size = struct.unpack_from("<I", data, pos + 4)[0]
        chunks[tag.decode("latin1")] = data[pos + 8:pos + 8 + size]
        pos += 8 + size
    return chunks


def resolve_style(name):
    """A style file path: as given, else `<game data>/data/<name>` (`ste.sty` when nothing else was passed)."""
    if os.path.isfile(name):
        return name
    import _gamedata
    wanted = name if name.endswith(".sty") else name + ".sty"
    for root in _gamedata.game_roots():
        candidate = os.path.join(root, "data", wanted)
        if os.path.isfile(candidate):
            return candidate
    return None


def load_style(style_path, remap, crops, base=None):
    """Adds a ped block's native pixels straight from a style file (`SPRX`/`SPRG`/`PPAL`/`PALX`).

    The ped blocks sit after the car sprites (`SPRB` mPed base, 77 in the shipped styles) and `PALB` gives the ped
    remap palette base (`mPedRemap`, 3118): the game registers every remapped ped texture with
    `get_phys_pal(GetTruePalette(ped_remaps_4, remap))`, and the sprite's own palette is `sprites_2`'s base + the
    true sprite index. `base` picks the block (0 civilian, 158 character, 316 cop); None keeps `PLAYER_BASE`.
    """
    base = PLAYER_BASE if base is None else base
    chunks = sty_chunks(style_path)
    for tag in ("SPRX", "SPRG", "PPAL", "PALX", "SPRB", "PALB"):
        if tag not in chunks:
            raise SystemExit("%s: no %s chunk" % (style_path, tag))
    sprb = struct.unpack_from("<6H", chunks["SPRB"])
    palb = struct.unpack_from("<8H", chunks["PALB"])
    ped_base = virtual_offsets(sprb)[1]
    sprite_pal_base = virtual_offsets(palb)[1]
    ped_remap_base = virtual_offsets(palb)[3]
    palx = struct.unpack("<%dH" % (len(chunks["PALX"]) // 2), chunks["PALX"])
    ppal = chunks["PPAL"]
    sprg = chunks["SPRG"]
    sprx = [struct.unpack_from("<IBBH", chunks["SPRX"], i * 8) for i in range(len(chunks["SPRX"]) // 8)]

    def colour(phys, idx):
        page = phys // 64
        pos = page * 65536 + (idx * 64 + phys % 64) * 4
        b, g, r = ppal[pos], ppal[pos + 1], ppal[pos + 2]
        return r, g, b, 255

    for index in range(base, base + PLAYER_SPRITES):
        true_idx = ped_base + index
        ptr, width, height, _pad = sprx[true_idx]
        phys = palx[ped_remap_base + remap] if remap >= 0 else palx[sprite_pal_base + true_idx]
        art = Image.new("RGBA", (width, height))
        page = ptr // 65536
        x0 = ptr % 256
        y0 = (ptr // 256) % 256
        for y in range(height):
            for x in range(width):
                value = sprg[page * 65536 + (y0 + y) * 256 + x0 + x]
                if value:
                    art.putpixel((x, y), colour(phys, value))
        crops[index] = art


def load_dump(dump_dir, remap, crops):
    """Adds the native pixels of the atlas dump (`REG2_3D_DUMPATLAS`: `atlas_ped.rgba` + `.json`)."""
    manifest_path = os.path.join(dump_dir, "atlas_ped.json")
    if not os.path.exists(manifest_path):
        return
    with open(manifest_path, "r", encoding="utf-8") as handle:
        manifest = json.load(handle)
    page_path = os.path.join(dump_dir, manifest["page"])
    with open(page_path, "rb") as handle:
        blob = handle.read()
    width, height = struct.unpack("<II", blob[4:12])
    page = Image.frombytes("RGBA", (width, height), blob[12:])
    for entry in manifest["sprites"]:
        parts = entry["name"].split("_")
        if len(parts) != 4 or parts[0] != "ped":
            continue
        try:
            index, palette, entry_remap = int(parts[1]), int(parts[2][1:]), int(parts[3][1:])
        except ValueError:
            continue
        if not (PLAYER_BASE <= index < PLAYER_BASE + PLAYER_SPRITES) or entry_remap != remap or index in crops:
            continue
        box = (entry["x"], entry["y"], entry["x"] + entry["w"], entry["y"] + entry["h"])
        crops[index] = page.crop(box)


def load_run(atlases, run, remap, crops):
    """Adds a run's entries of the player's block to `crops`, scaled back down to the game's own pixel size."""
    manifest_path = os.path.join(atlases, run + ".json")
    if not os.path.exists(manifest_path):
        return
    with open(manifest_path, "r", encoding="utf-8") as handle:
        manifest = json.load(handle)
    scale = max(1, int(manifest.get("scale", 1)))
    pages = {}
    for entry in manifest["sprites"]:
        index = entry["index"]
        if not (PLAYER_BASE <= index < PLAYER_BASE + PLAYER_SPRITES) or index in crops:
            continue
        if entry["remap"] != remap:
            continue
        page = entry["page"]
        if page not in pages:
            name = run + ".png" if page == 0 else "%s_%d.png" % (run, page + 1)
            pages[page] = Image.open(os.path.join(atlases, name)).convert("RGBA")
        art = pages[page].crop((entry["x"], entry["y"], entry["x"] + entry["w"], entry["y"] + entry["h"]))
        if scale != 1:
            art = art.resize((art.width // scale, art.height // scale), Image.NEAREST)
        crops[index] = art


def load_crops(dump_dir, atlases, remap, style_path=None):
    """index -> RGBA image for the player's sprites: the style file's pixels, the dump's, or the packed pages."""
    crops = {}
    if style_path:
        load_style(style_path, remap, crops)
    if dump_dir:
        load_dump(dump_dir, remap, crops)
    if atlases:
        for run in ("ped_stand", "ped_lie", "ped"):
            load_run(atlases, run, remap, crops)
    return crops


def build_sheet(crops, scale, labelled, base=None):
    """Rows are the block's groups of eight (index // 8), columns the frame inside the group (index % 8). Cells are
    the largest sprite's size plus a pad, so no sprite is scaled."""
    base = PLAYER_BASE if base is None else base
    rows = sorted(set(index // 8 for index in crops))
    cell_w = max(art.width for art in crops.values()) + PAD * 2
    cell_h = max(art.height for art in crops.values()) + PAD * 2
    label_h = 16 if labelled else 0
    row_span = cell_h + label_h
    sheet = Image.new("RGB", (COLUMNS * cell_w * scale, len(rows) * row_span * scale), (32, 36, 40))
    draw = ImageDraw.Draw(sheet)
    cells = {}
    for r, group in enumerate(rows):
        for c in range(COLUMNS):
            index = group * 8 + c
            if index not in crops:
                continue
            art = crops[index]
            if scale != 1:
                art = art.resize((art.width * scale, art.height * scale), Image.NEAREST)
            cx = c * cell_w * scale
            cy = r * row_span * scale
            ox = cx + (cell_w * scale - art.width) // 2
            oy = cy + (cell_h * scale - art.height) // 2
            sheet.paste(art, (ox, oy), art)
            offset = index - base
            start, name = anim_of(offset)
            cells[index] = {"x": ox, "y": oy, "w": art.width, "h": art.height, "offset": offset,
                            "row": group, "frame": index % 8, "anim": name,
                            "animOffset": start, "animFrame": offset - start}
            if labelled:
                draw.text((cx + 4, cy + cell_h * scale + 2), "%d  +%d" % (index, offset), fill=(225, 230, 235))
    return sheet, cells


def build_anim_sheet(crops, scale, base=None, extra_runs=()):
    """The same art as the game's animations: one row per run of `ANIMATIONS`, the frames left to right with the
    run's name in a column on the left. A frame shared by two runs (walking and the car exit) is drawn on both.
    `extra_runs` adds more (offset, frames, name) rows (the full ped atlas lists the unused frames there)."""
    base = PLAYER_BASE if base is None else base
    runs = list(ANIMATIONS) + list(extra_runs)
    label_w = 340
    label_h = 14
    cell_w = max(art.width for art in crops.values()) + PAD * 2
    cell_h = max(art.height for art in crops.values()) + PAD * 2
    per_row = max(frames for _start, frames, _name in runs)
    row_span = cell_h * scale + label_h
    sheet = Image.new("RGB", (label_w + per_row * cell_w * scale, len(runs) * row_span), (32, 36, 40))
    draw = ImageDraw.Draw(sheet)
    rows = {}
    for r, (start, frames, name) in enumerate(runs):
        cy = r * row_span
        draw.text((8, cy + (cell_h * scale) // 2 - 4), "%s\n+%d, %d frames" % (name, start, frames),
                  fill=(225, 230, 235))
        frames_cells = []
        for f in range(frames):
            index = base + start + f
            if index not in crops:
                continue
            art = crops[index]
            if scale != 1:
                art = art.resize((art.width * scale, art.height * scale), Image.NEAREST)
            cx = label_w + f * cell_w * scale
            ox = cx + (cell_w * scale - art.width) // 2
            oy = cy + (cell_h * scale - art.height) // 2
            sheet.paste(art, (ox, oy), art)
            draw.text((cx + 4, cy + cell_h * scale + 1), "%d +%d" % (index, start + f), fill=(180, 190, 200))
            frames_cells.append({"index": index, "frame": f, "x": ox, "y": oy, "w": art.width, "h": art.height})
        rows[name] = {"offset": start, "frames": frames, "y": cy, "cells": frames_cells}
    return sheet, rows


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--sty", help="style file (ste.sty/wil.sty/bil.sty or a path): sprites and palettes straight "
                                      "from the game data; default ste.sty when no other source is given")
    parser.add_argument("--dump", help="folder written by REG2_3D_DUMPATLAS (exact game pixels)")
    parser.add_argument("--atlases", help="addons/atlases with ped_stand/ped_lie.json and pages")
    parser.add_argument("--remap", type=int, default=PLAYER_REMAP,
                        help="ped remap (look) of the frames; 25 = ped_remap_player, the player's own (default), "
                             "-1 = each sprite's own palette")
    parser.add_argument("--out", default=os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(
        os.path.abspath(__file__)))), "tools", "atlas", "player-atlas"))
    parser.add_argument("--scale", type=int, default=4, help="scale of the labelled sheets (default 4)")
    args = parser.parse_args()
    style_path = None
    if args.sty or not (args.dump or args.atlases):
        style_path = resolve_style(args.sty or "ste.sty")
        if not style_path:
            parser.error("give --sty (style file or ste/wil/bil), --dump or --atlases")
    if args.remap >= 0 and args.remap > 52:
        parser.error("--remap is 0..52 (ped_remap_enum) or -1")
    os.makedirs(args.out, exist_ok=True)

    crops = load_crops(args.dump, args.atlases, args.remap, style_path)
    missing = [i for i in range(PLAYER_BASE, PLAYER_BASE + PLAYER_SPRITES) if i not in crops]
    if missing:
        print("missing %d player sprites: %s" % (len(missing), missing[:16]))
        return 1

    native, _ = build_sheet(crops, 1, labelled=False)
    native.save(os.path.join(args.out, "player_native.png"))
    labelled, cells = build_sheet(crops, max(1, args.scale), labelled=True)
    labelled.save(os.path.join(args.out, "player_labelled.png"))
    anims, anim_rows = build_anim_sheet(crops, max(1, args.scale))
    anims.save(os.path.join(args.out, "player_anims.png"))

    manifest = {
        "baseId": PLAYER_BASE,
        "graphicType": "character_1",
        "remap": args.remap,
        "look": "ped_remap_player" if args.remap == PLAYER_REMAP else "",
        "source": "dump" if args.dump else ("atlases" if args.atlases else "sty"),
        "style": os.path.basename(style_path) if style_path else "",
        "scale": max(1, args.scale),
        "columns": COLUMNS,
        "animations": {name: {"offset": row["offset"], "frames": row["frames"]} for name, row in anim_rows.items()},
        "frames": {str(index): cells[index] for index in sorted(cells)},
        "animCells": anim_rows,
    }
    with open(os.path.join(args.out, "manifest.json"), "w", encoding="utf-8") as handle:
        json.dump(manifest, handle, indent=1)
    print("player sprites: %d (remap %d) -> %s" % (len(cells), args.remap, args.out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
