#!/usr/bin/env python3
"""Checks a generated map for what makes a level unplayable: roads that lead nowhere, things placed inside walls.

    python3 tools/testmap/check_map.py <folder with testmap.gmp and testmap.mis>

  traffic    every arrow leads to another road cell with arrows, and every such cell can be reached from every other one
  things     the player, the parked cars, the pickups and the restart zones stand on open ground, the cars are of models that exist
  graph      the RGEN links name junctions on that side, on a road, and join them all
  signals    a traffic light zone lies on road cells
  faces      the lids and walls use tiles the style has

The generators call `report` on what they wrote and exit with 1 when it finds something.
"""
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: E402,F401
from gmpfile import FLAT, TILE_MASK, WALL, MapFile  # noqa: E402  (tools/editor3d)
from make_testmap import CAR_MODELS  # noqa: E402

ARROWS = ((1, -1, 0), (2, 1, 0), (4, 0, -1), (8, 0, 1))
LAST_TILE = 991  # the palettes after the tiles' 992 belong to the sprites; 1023 is the map's "nothing" lid


def road_graph(m):
    """(x, y, z) of every arrow cell -> its next cells; and the arrows that lead nowhere."""
    cells = {}
    for (x, y), (offset, blocks) in m.columns.items():
        for k, b in enumerate(blocks):
            if b[6] & 3 == 1 and b[5]:
                cells[x, y, offset + k] = ((b[5] | b[5] >> 4) & 15, b[6] >> 2 != 0)
    nxt, lost = {}, []
    for (x, y, z), (arrows, ramp) in cells.items():
        out = []
        for bit, dx, dy in ARROWS:
            if arrows & bit:
                to = [c for c in ((x + dx, y + dy, z), (x + dx, y + dy, z + 1), (x + dx, y + dy, z - 1))
                      if c in cells and (c[2] == z or ramp or cells[c][1])]
                if to:
                    out.append(to[0])
                else:
                    lost.append((x, y, z, bit))
        nxt[x, y, z] = out
    return nxt, lost


def reach(nxt, start):
    seen, todo = {start}, [start]
    while todo:
        for c in nxt[todo.pop()]:
            if c not in seen:
                seen.add(c)
                todo.append(c)
    return seen


def one_way(nxt):
    """The cells outside the largest part in which every cell reaches every other: (cannot be reached, cannot leave)."""
    back = {c: [] for c in nxt}
    for c, out in nxt.items():
        for n in out:
            back[n].append(c)
    best, left = (set(), set(), set()), set(nxt)
    while left and len(left) > len(best[0]):
        start = min(left)
        f, b = reach(nxt, start), reach(back, start)
        both = f & b
        if len(both) > len(best[0]):
            best = (both, f, b)
        left -= both
    return set(nxt) - best[1], set(nxt) - best[2]


def open_ground(m, x, y):
    """Why nothing can stand on the cell's ground, or None."""
    column = m.get_column(int(x), int(y))
    if not column:
        return "no ground"
    offset, blocks = column
    ground = [k for k, b in enumerate(blocks) if b[4] & TILE_MASK and not b[4] & FLAT and b[6] & 3]
    if not ground:
        return "no ground"
    if offset + ground[0] == 0:  # the water; a bridge or a pier has its own ground above it
        ground = ground[1:]
        if not ground:
            return "water"
    k = ground[0]
    if len(ground) > 1:
        return "a roof over it"
    if k + 1 < len(blocks) and any(f & WALL and not f & FLAT for f in blocks[k + 1][:4]):
        return "a wall in it"
    return None


def junctions(m):
    """The RGEN junctions, the empty first one included."""
    graph = dict(m.extra).get(b"RGEN")
    count = struct.unpack_from("<H", graph, 545 * 32)[0] if graph else 0
    return [struct.unpack_from("<4Hi4B", graph, i * 16) for i in range(count)]


def junction_links(js):
    return {i: [link & 511 for link in j[:4] if 0 < link & 511 < len(js)] for i, j in enumerate(js) if i}


def weak_cells(m):
    """What is wrong with the traffic of an original map: (road cells, corners of junctions)."""
    nxt, lost = road_graph(m)
    js = junctions(m)
    cells = {c[:3] for c in lost}.union(*one_way(nxt))
    return cells, {js[i][5:7] for part in one_way(junction_links(js)) for i in part}


def check(m, mis=None, known=(frozenset(), frozenset())):
    """The faults as lines of text; `known` (see weak_cells) is what the source of the map already had."""
    found = []
    nxt, lost = road_graph(m)
    lost = [c for c in lost if c[:3] not in known[0]]
    for c in lost[:8]:
        found.append("traffic: the arrow %d of (%d, %d, %d) leads nowhere" % (c[3], *c[:3]))
    if len(lost) > 8:
        found.append("traffic: %d more such arrows" % (len(lost) - 8))
    if nxt:
        for cells, what in zip(one_way(nxt), ("cannot be reached", "cannot be left")):
            cells -= known[0]
            if cells:
                found.append("traffic: %d road cells %s, the first %s" % (len(cells), what, sorted(cells)[:4]))
    for (x, y), (offset, blocks) in m.columns.items():
        for b in blocks:
            for f in b[:5]:
                if LAST_TILE < f & TILE_MASK < 1023:
                    found.append("faces: tile %d at (%d, %d)" % (f & TILE_MASK, x, y))
    for what, x, y in re.findall(r"^(\w+) \w+ = \(([\d.]+), ([\d.]+)", mis or "", re.M):
        why = open_ground(m, float(x), float(y))
        if why:
            found.append("things: %s at (%s, %s): %s" % (what, x, y, why))
    for name, model in re.findall(r"^PARKED_CAR (\w+) = \([^)]*\) \d+ (\d+)", mis or "", re.M):
        if int(model) not in CAR_MODELS:
            found.append("things: %s has the model %s, which crashes the game" % (name, model))
    for kind, x, y, w, h, name in m.zones:
        middle = (x + w // 2, y + h // 2)
        if kind in (16, 20) and open_ground(m, *middle):
            found.append("things: zone %s at %s: %s" % (name, middle, open_ground(m, *middle)))
        if kind == 2 and not any(c in nxt for c in ((x, y, 1), (x, y, 2), (x + w - 1, y, 1), (x + w - 1, y, 2))):
            found.append("signals: zone %s at (%d, %d) is not on a road" % (name, x, y))
    js = junctions(m)
    if js:
        count = len(js)
        roads = {c[:2] for c in nxt}
        for i, j in enumerate(js[1:], 1):
            if not any((x, y) in roads for x in range(j[5], j[7] + 1) for y in range(j[6], j[8] + 1)):
                found.append("graph: junction %d at (%d, %d) is not on a road" % (i, j[5], j[6]))
            for side, axis, sign in ((0, 1, -1), (1, 1, 1), (2, 0, 1), (3, 0, -1)):  # N S E W
                other = j[side] & 511
                if other >= count or other and sign * (sum(js[other][5 + axis::2]) - sum(j[5 + axis::2])) <= 0:
                    found.append("graph: the link %d -> %d does not lead that way" % (i, other))
        for cells, what in zip(one_way(junction_links(js)), ("cannot be reached", "cannot be left")):
            cells = {i for i in cells if js[i][5:7] not in known[1]}
            if cells:
                found.append("graph: %d junctions %s: %s" % (len(cells), what, [js[i][5:7] for i in sorted(cells)][:8]))
    return found


def report(m, mis=None, known=(frozenset(), frozenset())):
    found = check(m, mis, known)
    for line in found:
        print("  WRONG  " + line)
    print("map check: %s" % ("%d faults" % len(found) if found else "clean")
          + (", apart from %d road cells that are faulty in the original maps" % len(known[0]) if known[0] else ""))
    return 1 if found else 0


def main(argv):
    if len(argv) != 2:
        print(__doc__)
        return 2
    m = MapFile.read(os.path.join(argv[1], "testmap.gmp"))
    return report(m, open(os.path.join(argv[1], "testmap.mis"), encoding="ascii").read())


if __name__ == "__main__":
    sys.exit(main(sys.argv))
