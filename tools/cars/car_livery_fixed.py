#!/usr/bin/env python3
"""The shared part of a car's lacquer: the sprite pixels the livery never recolours.

The game paints a car in the engine: a car with paint variants (`car_info::remaps`) gets one of the
`car_remaps_3` palettes (`Car::AssignRandomRemap`, Source/Car.cpp:2228) or its own `sprites_2` palette
(`Sprite::SetPaletteSprites`). Comparing that palette with every remap pixel by pixel says which sprite
pixels change colour with the livery (the lacquer the engine repaints) and which keep their colour in every
livery — the **fixed part**: the G4 Bank Van's grey panels, the Cop Car's white sheets, the SWAT Van's pale
bodywork. That part is paint too, but it is not the livery's lacquer: the runtime scan
(`PortCarLivery::Analyze`, port/3D/car_livery.cpp) must ignore it when it derives the livery colours and
lacquer it as a segment of its own (turn 960).

A pixel is fixed when its palette index holds the same colour in the sprite's own palette and in every remap
palette of the car. With one remap (the lower-bound cars: 4, 11, 46, 22) that is the only colours the game
can give that car; with many remaps the palette changes everywhere and nothing is fixed.

Output: `assets/atlases/car_livery_fixed.bin`, the runtime index the 3D layer reads
(models3d_draw.cpp: CarLiveryFixedTable):

    "LVCM" (4 bytes)  u32 count
    count × { u32 w, u32 h, u64 opaqueHash, u32 offset, u32 length }   (24 bytes each)
    blob: one byte a pixel, 255 = fixed (shared) part, 0 = livery

`offset` is a byte offset from the start of the file. `opaqueHash` is FNV-1a 64 over the opaque mask (one
byte a pixel: 1 opaque, 0 transparent, rows top to bottom, x left to right) — the runtime computes the same
hash from the sprite pixels it is handed, so the table needs no sprite index.

    python3 tools/cars/car_livery_fixed.py                       # -> assets/atlases/car_livery_fixed.bin
    python3 tools/cars/car_livery_fixed.py --sty <bil.sty> --out /tmp/fixed
"""

import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)

import numpy as np

import _gamedata
import car_atlas
import vehicle_types

MAGIC = b"LVCM"
ENTRY = struct.Struct("<IIQII")
FNV_OFFSET = 14695981039346656037
FNV_PRIME = 1099511628211
MASK64 = (1 << 64) - 1


def fnv1a(data):
    h = FNV_OFFSET
    for b in data:
        h ^= b
        h = (h * FNV_PRIME) & MASK64
    return h


def fixed_mask(st, sprite, remaps):
    """One byte a pixel: 255 where the pixel keeps its colour in the own palette and in every remap palette."""
    idx, true_idx, w, h = st.pixels(sprite)
    own = st.lut(st.own_palette(true_idx))
    fixed = np.ones(256, dtype=bool)
    fixed[0] = False
    for r in remaps:
        pal = st.lut(st.remap_palette(r))
        fixed &= np.all(pal[:, :3] == own[:, :3], axis=-1)
    rows = idx[:, :w]
    return np.where(fixed[rows] & (rows != 0), np.uint8(255), np.uint8(0)), w, h


def build(style_path, out_path):
    st = car_atlas.StyleArt(style_path)
    entries = []
    for car in st.cars:
        remaps = car.get("remaps") or []
        if not remaps:
            continue
        mask, w, h = fixed_mask(st, car["sprite"], remaps)
        if int(np.count_nonzero(mask)) == 0:
            continue
        idx, _, _, _ = st.pixels(car["sprite"])
        op = (idx[:, :w] != 0).astype(np.uint8).reshape(-1)
        entries.append({"car": car["model"], "sprite": car["sprite"], "w": w, "h": h, "mask": mask,
                        "hash": fnv1a(op.tobytes()), "remaps": remaps})
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    head = struct.pack("<4sI", MAGIC, len(entries))
    offset = len(head) + len(entries) * ENTRY.size
    index = b""
    blob = b""
    for e in entries:
        data = e["mask"].tobytes()
        index += ENTRY.pack(e["w"], e["h"], e["hash"], offset + len(blob), len(data))
        blob += data
    with open(out_path, "wb") as f:
        f.write(head + index + blob)
    return entries


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--sty", default=None, help="the game's style file (default: <game folder>/data/bil.sty)")
    ap.add_argument("--out", default=None, help="output file (default: assets/atlases/car_livery_fixed.bin)")
    a = ap.parse_args(argv)
    root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    sty = a.sty or os.path.join(_gamedata.game_dir(), "data", "bil.sty")
    out = a.out or os.path.join(root, "assets", "atlases", "car_livery_fixed.bin")
    entries = build(sty, out)
    print("%s: %d sprites" % (out, len(entries)))
    for e in entries:
        entry = vehicle_types.VEHICLES.get(e["car"])
        name = entry[0] if entry else ""
        print("  car %2d %-20s sprite %2d  %3dx%-3d  fixed %5d px  remaps %s" % (
            e["car"], name, e["sprite"], e["w"], e["h"], int(np.count_nonzero(e["mask"])), e["remaps"]))
    return entries


if __name__ == "__main__":
    main()
