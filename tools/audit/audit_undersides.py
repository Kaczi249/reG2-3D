"""Offline audit of the underside pass (`world3d_bake.cpp`) over every district map.

The 3D view adds a downward-facing copy of a block's lid wherever the original camera never saw the bottom of a
cell: overhangs, decks, and the ceiling of a covered passage. The map itself stores only the top and the four
walls, so a hole in a ceiling is a lid the bake gave no underside to. This script reads the .gmp maps directly
(the DMAP chunk) and replays the bake's underside rule block by block, listing the lids that get an underside
(and, with --missing, the lids that still get none although the column under them is open).

    python3 tools/audit/audit_undersides.py                       # bil, wil, ste from the per-user data folder
    python3 tools/audit/audit_undersides.py --maps wil --csv /tmp/undersides.csv

Reported per map: the wall-storey ceilings (a lid whose block below carries wall words — the covered passage,
turn 518), the deck ceilings (turn 517) and the rest (overhangs, turn 208). The pixel-based exclusions of the
bake (`tileIsObject`, `lidIsObject`) are not evaluated here; they can only remove rows.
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
    """The bake's underside decision for the block at (x, y, level): 'wall', 'deck', 'overhang' or None."""
    block = get(x, y, level)
    if block is None or level <= 1:
        return None
    left, right, top, bottom, lid, _, slope = block
    if lid == 0 and not is_gradient(block):
        return None
    bits = slope & 0xFC
    if DIAGONAL_WALL_UP_LEFT <= bits < PARTIAL_BLOCK_LEFT:
        return None  # a diagonal shape is not a cell square
    below = get(x, y, level - 1)
    if below is not None and (below[4] != 0 or is_gradient(below)):
        return None  # a floor / ramp below already fills the plane

    floor_neighbours = 0
    lid_neighbours = 0
    for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1)):
        if has_floor(get(x + dx, y + dy, level - 1)):
            floor_neighbours += 1
        neighbour = get(x + dx, y + dy, level)
        if neighbour is not None and (neighbour[4] & TILE_MASK) != 0:
            lid_neighbours += 1
    if floor_neighbours >= 2:
        kind = "overhang"
    else:
        own_walls = (left | right | top | bottom) != 0
        column_ground = False
        for down in range(level - 1, -1, -1):
            under = get(x, y, down)
            if under is not None and (under[4] != 0 or is_gradient(under)):
                column_ground = True
                break
        if own_walls:
            kind = "overhang" if column_ground else None  # a span deck over a street
        elif column_ground and (lid & TILE_MASK) != 0 and not is_gradient(block) and lid_neighbours >= 2:
            kind = "deck"  # turn 517: the lid-only middle of a deck over a passage
        else:
            kind = None
    if kind is None:
        return None
    below_has_walls = below is not None and (below[0] | below[1] | below[2] | below[3]) != 0
    if below_has_walls and kind != "deck":
        return "wall"  # turn 518: a ceiling resting on the passage's wall storey
    return kind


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
        kinds = {"wall": 0, "deck": 0, "overhang": 0}
        for row in rows:
            kinds[row[4]] += 1
            if out:
                out.write("%s,%d,%d,%d,%d,%s\n" % (name, row[0], row[1], row[2], row[3], row[4]))
        print("%-4s undersides: %4d  (wall-storey ceilings %3d, deck ceilings %3d, overhangs %4d)"
              % (name, len(rows), kinds["wall"], kinds["deck"], kinds["overhang"]))
    if out:
        out.close()
        print("report: %s" % args.csv)
    return 0


if __name__ == "__main__":
    sys.exit(main())
