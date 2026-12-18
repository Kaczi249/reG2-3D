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

    python3 tools/atlas/player_atlas.py --dump /tmp/gta2-atlas --out assets/player-atlas
    python3 tools/atlas/player_atlas.py --atlases "GTA2 DATA/addons/atlases" --out assets/player-atlas

Output, in --out:

    player_native.png    the 158 sprites at the game's own pixel size on a flat background (rows = groups of eight
                         consecutive indices, columns = frame inside the group, empty cells at the block's ends)
    player_labelled.png  the same at four times the size with the sprite index and offset under each cell
    player_anims.png     the same art grouped into the game's animations (one row per animation, frames left to right)
    manifest.json        both layouts: per frame its index, offset, animation and pixel rectangle

The art is the game's own: with `--dump` it is the exact pixels of `REG2_3D_DUMPATLAS`; without it the upscaled
`ped_stand` / `ped_lie` pages the model tools read are cropped and scaled back down to the game's pixel size.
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

# The animations of the block: (offset, frames, name), read out of `Char::UpdateAnimState`
# (`newId = baseId + offset + mAnimationFrame`, the frame counter of each state's branch). A run the game drives
# only while `mCharState == 0` (the two six-frame pairs) is marked as such; a few offsets are shared, because a state
# borrows another's frames (walking reuses the car-exit art, the jump reuses the carjack art).
ANIMATIONS = [
    (0, 8, "walking"),
    (8, 8, "running"),
    (16, 9, "jump"),
    (19, 8, "carjacking A"),
    (24, 8, "carjacking B"),
    (33, 4, "exiting car, last frames"),
    (37, 8, "walking with a weapon"),
    (45, 8, "running with a weapon"),
    (53, 4, "standing"),
    (57, 8, "smoking"),
    (65, 8, "knocked down, hit from the front"),
    (73, 8, "knocked down, hit from behind"),
    (81, 17, "falling"),
    (115, 8, "punching, standing"),
    (123, 8, "punching, moving"),
    (135, 6, "running (mCharState 0)"),
    (143, 6, "walking (mCharState 0)"),
    (139, 1, "standing, blocking"),
    (151, 5, "electrocuted"),
    (72, 1, "lying on the floor"),
    (80, 1, "lying pose 14"),
    (155, 1, "charred corpse"),
    (156, 1, "lying pose 19"),
    (157, 1, "lying pose 20"),
]

def anim_of(offset):
    """The animation a block offset belongs to: the run that contains it, else the nearest run below it."""
    for start, frames, name in ANIMATIONS:
        if start <= offset < start + frames:
            return start, name
    starts = [row for row in ANIMATIONS if row[0] <= offset]
    return (max(starts)[0], max(starts)[2]) if starts else (-1, "")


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


def load_crops(dump_dir, atlases, remap):
    """index -> RGBA image for the player's sprites: the dump's own pixels when there is one, else the packed pages."""
    crops = {}
    if dump_dir:
        load_dump(dump_dir, remap, crops)
    if atlases:
        for run in ("ped_stand", "ped_lie", "ped"):
            load_run(atlases, run, remap, crops)
    return crops


def build_sheet(crops, scale, labelled):
    """Rows are the block's groups of eight (index // 8), columns the frame inside the group (index % 8). Cells are
    the largest sprite's size plus a pad, so no sprite is scaled."""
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
            offset = index - PLAYER_BASE
            start, name = anim_of(offset)
            cells[index] = {"x": ox, "y": oy, "w": art.width, "h": art.height, "offset": offset,
                            "row": group, "frame": index % 8, "anim": name,
                            "animOffset": start, "animFrame": offset - start}
            if labelled:
                draw.text((cx + 4, cy + cell_h * scale + 2), "%d  +%d" % (index, offset), fill=(225, 230, 235))
    return sheet, cells


def build_anim_sheet(crops, scale):
    """The same art as the game's animations: one row per run of `ANIMATIONS`, the frames left to right with the
    run's name in a column on the left. A frame shared by two runs (walking and the car exit) is drawn on both."""
    label_w = 210
    label_h = 14
    cell_w = max(art.width for art in crops.values()) + PAD * 2
    cell_h = max(art.height for art in crops.values()) + PAD * 2
    per_row = max(frames for _start, frames, _name in ANIMATIONS)
    row_span = cell_h * scale + label_h
    sheet = Image.new("RGB", (label_w + per_row * cell_w * scale, len(ANIMATIONS) * row_span), (32, 36, 40))
    draw = ImageDraw.Draw(sheet)
    rows = {}
    for r, (start, frames, name) in enumerate(ANIMATIONS):
        cy = r * row_span
        draw.text((8, cy + (cell_h * scale) // 2 - 4), "%s\n+%d, %d frames" % (name, start, frames),
                  fill=(225, 230, 235))
        frames_cells = []
        for f in range(frames):
            index = PLAYER_BASE + start + f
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
    parser.add_argument("--dump", help="folder written by REG2_3D_DUMPATLAS (exact game pixels)")
    parser.add_argument("--atlases", help="addons/atlases with ped_stand/ped_lie.json and pages")
    parser.add_argument("--remap", type=int, default=PLAYER_REMAP,
                        help="ped remap (look) of the frames; 25 = ped_remap_player, the player's own (default)")
    parser.add_argument("--out", default=os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                                                      "assets", "player-atlas"))
    parser.add_argument("--scale", type=int, default=4, help="scale of the labelled sheets (default 4)")
    args = parser.parse_args()
    if not args.dump and not args.atlases:
        parser.error("give --dump (native pixels) or --atlases (packed pages)")
    os.makedirs(args.out, exist_ok=True)

    crops = load_crops(args.dump, args.atlases, args.remap)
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
        "source": "dump" if args.dump else "atlases",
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
