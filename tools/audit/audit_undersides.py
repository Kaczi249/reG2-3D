"""Offline audit of the underside pass (`world3d_bake.cpp`) over every district map.

The 3D view gives every lid an inverted copy of itself at the block's own bottom: the map stores only the top and
the four walls, so a hole in a ceiling is a lid the bake gave no underside to. This script reads the .gmp maps
directly (the DMAP chunk) and replays the bake's underside rule block by block, listing the lids that get an
underside.

    python3 tools/audit/audit_undersides.py                       # bil, wil, ste from the per-user data folder
    python3 tools/audit/audit_undersides.py --maps wil --csv /tmp/undersides.csv

Reported per map: the full-cell ceilings, the partial shapes (the underside is the shape's own rectangle) and the
diagonal shapes (the block's lid is a triangle of half a cell, and so is its underside — turn 555). The pixel-based
exclusions of the bake (`tileIsObject`, `lidIsObject`, foliage) are not evaluated here; they can only remove rows.
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (adds tools/atlas, tools/cars, tools/models and tools/audit to sys.path)
import _gamedata
import argparse
import struct

WALL = 0x400  # block_face::wall
TILE_MASK = 0x3FF  # block_face::tile_idx_mask
DIAGONAL_WALL_UP_LEFT = 0xB4
PARTIAL_BLOCK_LEFT = 0xD4
PARTIAL_CENTRE_BLOCK = 0xF4


def load_gmp(path):
    """The DMAP chunk of a .gmp as a block reader get(x, y, z) -> (L, R, T, B, lid, arrows, slope) or None."""
    data = open(path, "rb").read()
    if data[:4] != b"GBMP":
        raise ValueError("%s: not a GMP map" % path)
    off = 6
    dmap = None
    while off + 8 <= len(data):
        kind = data[off:off + 4]
        size = struct.unpack_from("<i", data, off + 4)[0]
        if size <= 0 or off + 8 + size > len(data):
            break
        if kind == b"DMAP":
            dmap = data[off + 8:off + 8 + size]
            break
        off += 8 + size
    if dmap is None:
        raise ValueError("%s: no DMAP chunk" % path)

    col_words = struct.unpack_from("<i", dmap, 0x40000)[0]
    cols = dmap[0x40004:0x40004 + col_words * 4]
    pos = 0x40004 + col_words * 4
    num_blocks = struct.unpack_from("<i", dmap, pos)[0]
    blocks = dmap[pos + 4:pos + 4 + num_blocks * 12]
    base = struct.unpack_from("<65536I", dmap, 0)

    def get(x, y, z):
        if x < 0 or y < 0 or x > 255 or y > 255 or z < 0 or z > 7:
            return None
        word = base[y * 256 + x]
        col = struct.unpack_from("<I", cols, word * 4)[0]
        height = col & 0xFF
        offset = (col >> 8) & 0xFF
        if z >= height or z < offset:
            return None
        idx = struct.unpack_from("<I", cols, (word + 1 + z - offset) * 4)[0]
        return struct.unpack_from("<5HBB", blocks, idx * 12)

    return get


def slope_bits(block):
    return block[6] & 0xFC


def is_gradient(block):
    return block is not None and 0 < slope_bits(block) < DIAGONAL_WALL_UP_LEFT


def has_floor(block):
    return block is not None and (block[4] != 0 or is_gradient(block))


def underside_kind(get, x, y, level):
    """The bake's underside decision for the block at (x, y, level): 'ceiling', 'shape', 'diagonal' or None.

    Turn 555: every lid whose storey below has no lid or ramp of its own gets the inverted copy — whatever its
    height, whether the block carries wall words, and whether there is any ground under the column (the wil
    bridge over the canal has none).
    """
    block = get(x, y, level)
    if block is None or level <= 1:
        return None
    lid = block[4]
    if lid == 0 and not is_gradient(block):
        return None
    if has_floor(get(x, y, level - 1)):
        return None  # a floor / ramp on the storey below: no room between it and this lid
    bits = slope_bits(block)
    if DIAGONAL_WALL_UP_LEFT <= bits < PARTIAL_BLOCK_LEFT:
        return "diagonal"
    if PARTIAL_BLOCK_LEFT <= bits <= PARTIAL_CENTRE_BLOCK:
        return "shape"
    return "ceiling"


def scan(get):
    rows = []
    for y in range(256):
        for x in range(256):
            for level in range(2, 8):
                kind = underside_kind(get, x, y, level)
                if kind:
                    block = get(x, y, level)
                    rows.append((x, y, level, block[4] & TILE_MASK, kind))
    return rows


def main():
    parser = argparse.ArgumentParser(description="Replay the bake's underside rule over district maps.")
    parser.add_argument("--data", default=None, help="game folder (default: $GTA2_DIR, $RECOMPLAUNCHER_DATA or the per-user reG2 folder)")
    parser.add_argument("--maps", default="bil,wil,ste", help="comma-separated district names")
    parser.add_argument("--csv", default=None, help="write x,y,level,lid,kind rows to this file")
    args = parser.parse_args()

    data_dir = os.path.join(_gamedata.game_dir(args.data), "data")
    if not os.path.isdir(data_dir):
        print("game data folder not found: %s" % data_dir, file=sys.stderr)
        return 1
    if args.csv:
        out = open(args.csv, "w", encoding="utf-8")
        out.write("map,x,y,level,lid,kind\n")
    else:
        out = None

    for name in [m.strip() for m in args.maps.split(",") if m.strip()]:
        path = os.path.join(data_dir, name + ".gmp")
        if not os.path.isfile(path):
            print("%-4s missing: %s" % (name, path))
            continue
        rows = scan(load_gmp(path))
        kinds = {"ceiling": 0, "shape": 0, "diagonal": 0}
        for row in rows:
            kinds[row[4]] += 1
            if out:
                out.write("%s,%d,%d,%d,%d,%s\n" % (name, row[0], row[1], row[2], row[3], row[4]))
        print("%-4s undersides: %5d  (full-cell ceilings %5d, partial shapes %3d, diagonal triangles %3d)"
              % (name, len(rows), kinds["ceiling"], kinds["shape"], kinds["diagonal"]))
    if out:
        out.close()
        print("report: %s" % args.csv)
    return 0


if __name__ == "__main__":
    sys.exit(main())
