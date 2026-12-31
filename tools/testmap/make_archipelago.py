#!/usr/bin/env python3
"""Joins districts of the three cities of GTA2 into one map: four islands and an island between them, with bridges.

The whole cities cannot be joined: each fills the 256 x 256 cells a map can have (positions are bytes), and together they
use 2898 different tiles where a style holds 992. So every city gives the district inside a ring road, where a cut
goes along a street and not through houses, and Residential's prison island comes with its own coast.

  Downtown     wil (53,49)-(174,155)     north-west
  Residential  ste (141,85)-(225,197)    north-east; its prison island (0,219)-(50,255) south of it
  Industrial   bil (19,150)-(175,213)    south
  the middle   a new island with a street, shops and a park; the player starts there

What the edges become (all the blocks inside the ring roads stay as they are):

  ring road    gets a promenade outside: pavement, a lawn with trees, a quay
  open street  goes on over a bridge, with the original's zebra crossing and signal gantry; bil's flyover comes down by
               its own ramp
  other street is closed: a kerb, and no traffic turns into it
  overhead     lamps and gantries of the ring road stay, railways and wires that would leave the island end before it

The style is a new one too (testmap.sty, see stylefile.py); the original files are only read.

    python3 tools/testmap/make_archipelago.py --out /tmp/reg2_testarchipelago_build [--data <game folder>] [--seed 7]

Writes testmap.gmp, .sty, .mis, .scr and facefills_testmap.csv and checks them (check_map.py). Needs numpy.
"""
import argparse
import collections
import csv
import math
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _gamedata  # noqa: E402
import _toolpaths  # noqa: E402,F401
import check_map  # noqa: E402
from gmpfile import FIELD, FLAT, ROAD, SIZE, TILE_MASK, WALL, MapFile  # noqa: E402  (tools/editor3d)
from make_testmap import compile_script  # noqa: E402
from stylefile import Joiner, Style  # noqa: E402
from townkit import DOWN, LEFT, RAMP_WALL_TILE, RIGHT, SOLID, STEP, UP, WATER_TILE, Town  # noqa: E402

BASE = "bil"  # the style of the new parts (townkit's tile numbers) and of the cars' and people's sprites

# A street that leaves the crop: side, its first cell, its width and what becomes of it: "bridge" (its first two rows
# outside come along), "quiet" (the same, without traffic) or "flyover" (it crosses the ring road one storey up and
# comes down by its own ramp)
Opening = collections.namedtuple("Opening", "side first width kind")
RAMP = 9  # rows from the edge to the foot of a flyover's ramp
SIDES = {"N": UP, "S": DOWN, "W": LEFT, "E": RIGHT}


class Crop:
    """A rectangle of an original map and where it goes."""

    def __init__(self, style, rect, at, openings=(), coast=False, without=(), patches=(), links=()):
        self.style, self.rect, self.at = style, rect, at
        self.dx, self.dy = at[0] - rect[0], at[1] - rect[1]
        self.openings = [Opening(*o) for o in openings]
        self.coast = coast  # has its own shore: no promenade
        self.without = set(without)
        self.patches = dict(patches)  # cell -> (lid or None for its own, arrows, ground type)
        self.links = links  # corners of junctions (north, south) that a patch joins

    def inside(self, x, y):
        return self.rect[0] <= x <= self.rect[2] and self.rect[1] <= y <= self.rect[3]

    def edge(self, side):
        """(cell on the edge, step outwards) along one side."""
        x0, y0, x1, y1 = self.rect
        step = STEP[SIDES[side]]
        if side in "NS":
            return [((x, y0 if side == "N" else y1), step) for x in range(x0, x1 + 1)]
        return [((x0 if side == "W" else x1, y), step) for y in range(y0, y1 + 1)]


CROPS = {
    "downtown": Crop("wil", (53, 49, 174, 155), (15, 8),
                     [("S", 106, 4, "bridge"), ("S", 142, 4, "bridge"), ("E", 83, 4, "bridge")]),
    "residential": Crop("ste", (141, 85, 225, 197), (154, 16),
                        [("W", 111, 4, "bridge"), ("S", 158, 4, "bridge"), ("S", 202, 2, "quiet"),
                         ("E", 140, 2, "flyover"), ("E", 180, 2, "flyover")]),
    "industrial": Crop("bil", (19, 150, 175, 213), (8, 186),
                       [("N", 90, 4, "bridge"), ("N", 131, 4, "bridge"),
                        ("N", 55, 2, "flyover"), ("N", 114, 6, "flyover"), ("N", 160, 2, "flyover")],
                       # the ring road went on to the east here: a gap in its median, so that it can turn back
                       patches={(172, 153): (0x4000 | 217, 0, FIELD), (173, 153): (757, UP, ROAD),
                                (174, 153): (757, UP, ROAD), (175, 153): (757, UP, ROAD),
                                (173, 154): (None, UP | RIGHT, ROAD), (174, 154): (None, UP | RIGHT, ROAD),
                                (175, 152): (None, UP | LEFT, ROAD), (175, 151): (None, UP | LEFT, ROAD)},
                       links=[((169, 150), (173, 154))]),
    # the ramp of the jump over the strait gives way to the bridge
    "prison": Crop("ste", (0, 219, 50, 255), (180, 176), coast=True,
                    without=[(x, y) for x in range(34, 38) for y in range(219, 223)]),
}

PLAIN_PAVING = {"wil": 64, "ste": 645, "bil": 256}

HIGH_STREET = (157, 4, 68, 174)
V_WEST, V_MIDDLE, V_EAST = (68, 4, 115, 160), (104, 4, 115, 176), (171, 4, 129, 160)
V_SOUTH_WEST, V_SOUTH_EAST = (79, 4, 157, 185), (120, 4, 157, 185)
V_PRISON = (215, 2, 129, 179)
CROSS_BRIDGE = (42, 4, 137, 153)
# street, its end, the crop's edge and the first cell of its opening
JOINS = [(V_WEST, UP, "downtown", "S", 106), (V_MIDDLE, UP, "downtown", "S", 142), (V_EAST, UP, "residential", "S", 158),
         (V_SOUTH_WEST, DOWN, "industrial", "N", 90), (V_MIDDLE, DOWN, "industrial", "N", 114),
         (V_SOUTH_EAST, DOWN, "industrial", "N", 131)]
CROSSING = [("downtown", "E", 83), ("residential", "W", 111)]  # joined to each other by CROSS_BRIDGE
HUB = (62, 144, 180, 170)
START = (102.5, 155.5)

SPOTS = {
    # name: (x, y, yaw, pitch, dist[, z]); yaw 0 looks south, pi/2 east, pi north
    "spawn": (102.5, 155.5, 2.6, -0.20, 5.0),
    "hub": (111.5, 162.5, 0.9, -0.18, 6.0),
    "north": (105.5, 141.5, 3.14159, -0.15, 6.0),
    "downtown": (105.5, 117.5, 3.14159, -0.10, 6.0),
    "west": (70.5, 135.5, 3.3, -0.25, 8.0),
    "cross": (145.5, 43.5, 1.5708, -0.15, 6.0),
    "residential": (151.5, 43.5, 1.5708, -0.10, 6.0),
    "seafront": (139.5, 90.5, 2.9, -0.20, 6.0),
    "ramp": (105.5, 171.5, 0.0, -0.12, 6.0),
    "flyover": (106.5, 188.5, 3.14159, -0.15, 6.0, 4.0),
    "industrial": (81.5, 182.5, 0.0, -0.10, 6.0),
    "south": (130.5, 182.5, 1.5708, -0.20, 6.0),
    "prison": (215.5, 150.5, 0.0, -0.10, 6.0),
    "gate": (215.5, 177.5, 0.0, -0.10, 6.0),
    "yard": (199.5, 195.5, 0.0, -0.25, 8.0),
}

PICKUPS = [(98.5, 155.5, 0), (113.5, 162.5, 1), (90.5, 162.5, 30), (150.5, 155.5, 31), (147.5, 41.5, 6),
           (166.5, 162.5, 4), (70.5, 162.5, 8), (197.5, 195.5, 32)]


def word_with(word, tile):
    return word & ~TILE_MASK | tile


class Archipelago(Town):
    v_roads = [V_WEST, V_MIDDLE, V_EAST, V_SOUTH_WEST, V_SOUTH_EAST, V_PRISON]
    h_roads = [HIGH_STREET, CROSS_BRIDGE]
    quiet = (V_PRISON,)
    rail_kinds = ("water",)

    def __init__(self, maps, seed):
        super().__init__(maps[BASE], seed)
        self.maps = maps
        self.region = {}  # (x, y) -> the crop whose pavement the promenade goes on with
        self.copied = {}  # (x, y) -> (style, offset, blocks)
        self.over = {}  # (x, y) -> (style, {level: block}), taken over a promenade

    # -- the pieces of the original maps ------------------------------------------------------------------------

    def ground(self, crop, x, y):
        """The visible ground at z 1 of a source cell, or None (water, a building, nothing)."""
        offset, blocks = self.maps[crop.style].get_column(x, y) or (0, [])
        k = 1 - offset
        if 0 <= k < len(blocks) and blocks[k][6] & 3 and (blocks[k][4] & TILE_MASK or blocks[k][5]):
            return blocks[k]
        return None

    def overhead(self, crop, x, y):
        """The lamps, gantries and wires over a street or a pavement: {level: block}."""
        if self.ground(crop, x, y) is None:
            return {}
        offset, blocks = self.maps[crop.style].get_column(x, y)
        over = {offset + k: b for k, b in enumerate(blocks) if offset + k >= 2 and any(b[:5])}
        if any(word & WALL and not word & FLAT for b in over.values() for word in b[:4]):
            return {}  # a house over a passage
        return over

    def high(self, crop, x, y):
        """What is over the ground: {(level, tile)}."""
        offset, blocks = self.maps[crop.style].get_column(x, y) or (0, [])
        return {(offset + k, w & TILE_MASK) for k, b in enumerate(blocks) if offset + k >= 2 for w in b[:5] if w & TILE_MASK}

    def cut(self, crop):
        """Takes the crop's columns over, with the streets that are not carried on closed."""
        source = self.maps[crop.style]
        for x in range(crop.rect[0], crop.rect[2] + 1):
            for y in range(crop.rect[1], crop.rect[3] + 1):
                offset, blocks = source.get_column(x, y) or (0, [])
                wet = not blocks or offset == 0 and not any(any(b) for b in blocks[1:])
                if wet or (x, y) in crop.without:
                    continue
                to = (x + crop.dx, y + crop.dy)
                self.kind[to[0]][to[1]] = "city"
                self.copied[to] = (crop.style, offset, list(blocks))
        if crop.coast:
            return
        for side in SIDES:
            self.close_edge(crop, side)
        for (x, y), (lid, arrows, kind) in crop.patches.items():
            _, offset, blocks = self.copied[x + crop.dx, y + crop.dy]
            blocks[1 - offset] = (*blocks[1 - offset][:4], lid or blocks[1 - offset][4], arrows, kind)

    def opening_at(self, crop, side, cell):
        at = cell[0] if side in "NS" else cell[1]
        return next((o for o in crop.openings if o.side == side and o.first <= at < o.first + o.width), None)

    def close_edge(self, crop, side):
        edge = crop.edge(side)
        lanes = [self.ground(crop, *cell) for cell, _ in edge]
        kerbed = collections.Counter(b[4] for ((x, y), (dx, dy)), b in zip(edge, lanes)
                                     if b and b[6] & 3 == ROAD and not self.is_road(crop, x + dx, y + dy))
        along = collections.Counter(b[5] & 15 for b in lanes if b and b[6] & 3 == ROAD and b[5] & 15 in STEP)
        kerb, forward = kerbed.most_common(1)[0][0], along.most_common(1)[0][0]
        out = SIDES[side]
        for ((x, y), (dx, dy)), lane in zip(edge, lanes):
            opening = self.opening_at(crop, side, (x, y))
            if lane is None or lane[6] & 3 != ROAD or opening and opening.kind == "bridge":
                continue
            _, offset, blocks = self.copied[x + crop.dx, y + crop.dy]
            lane = blocks[1 - offset]  # a corner cell has been here before, for the other side
            word, arrows = lane[4], lane[5] & 0xF0 & ~(out << 4) | lane[5] & 15 & ~out
            if lane[5] and not arrows:
                arrows = forward
            if opening is None and self.is_road(crop, x + dx, y + dy):
                word = kerb
            blocks[1 - offset] = (*lane[:4], word, arrows, lane[6])

    def is_road(self, crop, x, y):
        b = self.ground(crop, x, y)
        return b is not None and b[6] & 3 == ROAD

    def take_rows(self, crop):
        """What of the original stands outside the edge: the first rows of the open streets, lamps and gantries."""
        for side in SIDES:
            for (x, y), (dx, dy) in crop.edge(side):
                at = x if side in "NS" else y
                near = [o for o in crop.openings if o.side == side and o.first - 2 <= at < o.first + o.width + 2]
                if near and near[0].kind == "flyover" or not near and self.is_road(crop, x + dx, y + dy):
                    continue  # the gantry of a closed street goes too
                opening = self.opening_at(crop, side, (x, y))
                for d in range(1, 3 if near else 2):
                    sx, sy = x + d * dx, y + d * dy
                    to = (sx + crop.dx, sy + crop.dy)
                    if opening and self.is_road(crop, sx, sy):
                        offset, blocks = self.maps[crop.style].get_column(sx, sy)
                        if opening.kind == "quiet":
                            blocks = [(*b[:5], 0, b[6]) for b in blocks]
                        self.copied[to] = (crop.style, offset, list(blocks))
                    else:
                        over = self.overhead(crop, sx, sy)
                        if over:
                            self.over[to] = (crop.style, over)

    def take_flyover(self, name, crop, opening):
        """The end of a flyover: a small quay with its ramp, whose side walls the original has only as house fronts."""
        source, (dx, dy) = self.maps[crop.style], STEP[SIDES[opening.side]]
        line = next(c for c, _ in crop.edge(opening.side) if self.opening_at(crop, opening.side, c) == opening)
        ux, uy = abs(dy), abs(dx)  # across the street

        def at(i, d):
            return line[0] + i * ux + d * dx, line[1] + i * uy + d * dy
        offset, blocks = source.get_column(*at(-1, 1)) or (0, [])
        beside = 2 - offset
        margin = int(0 <= beside < len(blocks) and blocks[beside][6] & 3 == 2)  # with its own pavements
        lanes = range(-margin, opening.width + margin)
        for i in range(-3, opening.width + 3):
            for d in range(1, RAMP + 5):
                x, y = at(i, d)
                x, y = x + crop.dx, y + crop.dy
                if self.kind[x][y] in ("water", "lawn", "pave"):
                    self.kind[x][y] = "pave"
                    self.region[x, y] = name
        face_before, face_after = (0, 1) if ux else (2, 3)
        for i in lanes:
            for d in range(1, RAMP + 1):
                sx, sy = at(i, d)
                offset, blocks = source.get_column(sx, sy)
                blocks = [list(b) for b in blocks[:3 - offset]]
                for end, face in ((lanes[0], face_before), (lanes[-1], face_after)):
                    if i == end and not blocks[2 - offset][face] & TILE_MASK:
                        blocks[2 - offset][face] = self.ramp_wall(crop)
                self.copied[sx + crop.dx, sy + crop.dy] = (crop.style, offset, [tuple(b) for b in blocks])
                self.over.pop((sx + crop.dx, sy + crop.dy), None)
        if opening.width == 2:  # no bridge goes on from here: the traffic turns round on the quay
            first, second = (source.get_column(*at(i, 1)) for i in (0, 1))
            out = SIDES[opening.side]
            leaves = 0 if first[1][2 - first[0]][5] & 15 == out else 1
            back = {UP: DOWN, DOWN: UP, LEFT: RIGHT, RIGHT: LEFT}[out]
            turn = (RIGHT if leaves == 0 else LEFT) if ux else (DOWN if leaves == 0 else UP)
            for i, d, arrow in ((leaves, 1, out), (leaves, 2, turn), (1 - leaves, 2, back), (1 - leaves, 1, back)):
                x, y = at(i, RAMP + d)
                self.kind[x + crop.dx][y + crop.dy] = "road"
                self.arrows[x + crop.dx, y + crop.dy] = arrow

    @staticmethod
    def ramp_wall(crop):
        return SOLID | {"ste": 556}.get(crop.style, RAMP_WALL_TILE)

    def end_overhead(self, crop):
        """Railways and wires that lead off the island: taken away up to the first house."""
        for side in SIDES:
            across = (1, 0) if side in "NS" else (0, 1)
            for (x, y), out in crop.edge(side):
                if any(o.kind == "flyover" and o.side == side and o.first - 1 <= (x if side in "NS" else y) <= o.first + o.width for o in crop.openings):
                    continue
                for slant in (0, -1, 1):
                    dx, dy = out[0] + slant * across[0], out[1] + slant * across[1]
                    rows = [self.high(crop, x + d * dx, y + d * dy) for d in range(0, 4)]
                    line = set.intersection(*rows)  # the same tile on and on; a gantry or a lamp ends beside the street
                    levels = {z for z, _ in line}
                    if not levels:
                        continue
                    for d in range(-16, 3):
                        cell = (x + d * dx, y + d * dy)
                        to = (cell[0] + crop.dx, cell[1] + crop.dy)
                        if d >= 1 and to in self.over:
                            for z in levels:
                                self.over[to][1].pop(z, None)
                    for d in range(0, 16):
                        cell = (x - d * dx, y - d * dy)
                        if not crop.inside(*cell) or not line & self.high(crop, *cell) or not self.overhead(crop, *cell):
                            break
                        style, offset, blocks = self.copied[cell[0] + crop.dx, cell[1] + crop.dy]
                        for z in levels:
                            if z - offset < len(blocks):
                                blocks[z - offset] = (0, 0, 0, 0, 0, 0, 0)

    # -- the land around them -----------------------------------------------------------------------------------

    def promenade(self, name, crop):
        """Two cells of the district's own pavement round the ring road, then a lawn of changing width."""
        x0, y0 = crop.at
        x1, y1 = crop.rect[2] + crop.dx, crop.rect[3] + crop.dy
        for x in range(max(1, x0 - 8), min(SIZE - 1, x1 + 9)):
            for y in range(max(1, y0 - 8), min(SIZE - 1, y1 + 9)):
                out = max(x0 - x, x - x1, y0 - y, y - y1)
                if out < 1 or self.kind[x][y] != "water":
                    continue
                corner = max(x0 - x, x - x1, 0) + max(y0 - y, y - y1, 0)
                wide = 4 + round(math.sin((x + 2 * y) / 9.0) + 0.8 * math.sin((x - y) / 5.0))
                if max(out, corner - 1) <= wide:
                    self.kind[x][y] = "pave" if out <= 2 else "lawn"
                    self.region[x, y] = name

    def hub(self):
        x0, y0, x1, y1 = HUB
        for x in range(x0, x1 + 1):
            for y in range(y0, y1 + 1):
                if min(x - x0, x1 - x) + min(y - y0, y1 - y) >= 4:
                    self.kind[x][y] = "pave"

    def hub_lots(self):
        for x0, y0, x1, y1 in ((112, 147, 143, 153), (128, 165, 154, 169), (112, 165, 116, 169), (74, 148, 77, 153)):
            self.fill(x0, y0, x1, y1, "lawn", ("pave",))
        self.fill(126, 147, 128, 153, "pave")
        self.block_of_houses((74, 144, 101, 155), ["brick", "arches", "tan"], (3, 4), 9, neon=0.7)
        self.block_of_houses((84, 162, 101, 171), ["slate", "brick", "gothic"], (3, 5), 8, neon=0.6)
        self.block_of_houses((145, 144, 170, 155), ["cream", "plaster", "tan"], (2, 4), 9, neon=0.4)
        self.block_of_houses((155, 162, 179, 171), ["plaster", "old", "cream"], (2, 3), 8)
        self.fill(65, 164, 74, 169, "tarmac", ("pave",))
        self.fill(69, 161, 70, 163, "tarmac", ("pave",))
        for i, model in enumerate((12, 5, 33, 19)):
            self.cars.append((66.0 + i * 2.4, 167.5, 180, model))
        self.cars += [(109.0, 159.9, 90, 1), (140.0, 157.6, 270, 7)]
        self.scatter_trees(112, 147, 143, 153, 14)
        self.scatter_trees(128, 165, 154, 169, 8)

    def promenade_trees(self):
        for x in range(2, SIZE - 3):
            for y in range(2, SIZE - 3):
                block = [(x + i, y + j) for i in (0, 1) for j in (0, 1)]
                if all(c in self.region and self.k(*c) == "lawn" for c in block) and (3 * x + 5 * y) % 7 == 0 \
                        and self.rng.random() < 0.6:
                    if not any((x + i, y + j, 2) in self.extra for i in range(-2, 4) for j in range(-2, 4)):
                        self.plant(x, y)

    def railed(self, x, y, dx, dy):
        return self.kind[x][y] == "pave" and super().railed(x, y, dx, dy)

    def pave_table(self, x, y):
        return "pave_pale"

    def ground_word(self, x, y):
        if self.kind[x][y] == "pave" and (x, y) in self.region and (x, y) not in self.spans:
            return -1  # the district's own tile, see build()
        return super().ground_word(x, y)

    # -- the whole ----------------------------------------------------------------------------------------------

    def plan(self):
        for crop in CROPS.values():
            self.cut(crop)
        for name, crop in CROPS.items():
            if not crop.coast:
                self.promenade(name, crop)
                self.take_rows(crop)
                self.end_overhead(crop)
                for opening in crop.openings:
                    if opening.kind == "flyover":
                        self.take_flyover(name, crop, opening)
        self.hub()
        dry = {(x, y) for x in range(SIZE) for y in range(SIZE) if self.kind[x][y] != "water"}
        self.lay_roads()
        self.merge_lanes()
        self.pave_streets(("water", "lawn"))
        self.spans = {(x, y) for x in range(SIZE) for y in range(SIZE)
                      if self.kind[x][y] in ("road", "pave") and (x, y) not in dry}
        for (x, y) in self.copied:
            self.kind[x][y] = "city"
        self.paint_markings()
        first, _, a, b = V_PRISON
        for y in range(a, b + 1):
            if y % 9 < 6:
                self.words[first, y], self.words[first + 1, y] = 764 | 0xC000, 764 | 0x4000
        self.hub_lots()
        self.build_gantries()
        self.build_lamps()
        self.promenade_trees()
        self.pickups = list(PICKUPS)

    def merge_lanes(self):
        """The flyover has six lanes, the bridge four: the outer ones begin and end at the foot of the ramp."""
        first, width, _, end = V_MIDDLE
        for x in (first - 1, first + width):
            for y in (end - 1, end):
                self.kind[x][y] = "road"
        self.arrows[first, end - 1] = DOWN | LEFT
        self.arrows[first - 1, end - 1] = DOWN
        self.arrows[first - 1, end] = DOWN
        self.arrows[first + width, end] = UP
        self.arrows[first + width, end - 1] = LEFT

    def graph(self):
        g = super().graph()
        own = {}
        for i, j in enumerate(self.junctions):
            own[j["v"], UP], own[j["v"], DOWN] = own.get((j["v"], UP), i), i
        gates = {}
        for name, crop in CROPS.items():
            data = dict(self.maps[crop.style].extra)[b"RGEN"]
            js = [struct.unpack_from("<4Hi4B", data, i * 16) for i in range(struct.unpack_from("<H", data, 545 * 32)[0])]
            kept = {i: g.add(j[5] + crop.dx, j[6] + crop.dy, j[7] + crop.dx, j[8] + crop.dy, j[4])
                    for i, j in enumerate(js) if i and crop.inside(*j[5:7]) and crop.inside(*j[7:9])}
            for i in kept:
                for side, back, axis in ((1, 0, 1), (2, 3, 0)):  # some streets of the originals lead one way only
                    other = js[i][side] & 511
                    if other in kept:
                        mutual = js[other][back] & 511 == i
                        g.join(kept[i], kept[other], axis, js[i][side] >> 9 & 63, "both" if mutual else "there")
                    other = js[i][back] & 511
                    if other in kept and js[other][side] & 511 != i:
                        g.join(kept[other], kept[i], axis, js[i][back] >> 9 & 63, "back")
            corners = {js[i][5:7]: kept[i] for i in kept}
            for north, south in crop.links:
                g.join(corners[north], corners[south], 1)
            for o in crop.openings:
                if (name, o.side, o.first) in [j[2:] for j in JOINS] + CROSSING:
                    side, low = "NSEW".index(o.side), 5 if o.side in "NS" else 6
                    beside = [i for i in kept if js[i][low] < o.first + o.width and js[i][low + 2] >= o.first
                              and js[i][side] & 511 and js[i][side] & 511 not in kept]
                    if len(beside) != 1:
                        raise ValueError("%s %s %d: %d junctions lead there" % (name, o.side, o.first, len(beside)))
                    gates[name, o.side, o.first] = kept[beside[0]]
        for road, end, name, side, first in JOINS:
            pair = (gates[name, side, first], own[road, end])
            g.join(*(pair if end == UP else pair[::-1]), 1)
        g.join(*(gates[gate] for gate in CROSSING), 0)
        return g

    def crop_zones(self):
        """Lights, traffic rules, bus stops, restarts and the districts' names; no railways and no gangs."""
        names = []
        for name, crop in CROPS.items():
            x0, y0, x1, y1 = crop.rect
            for kind, x, y, w, h, text in self.maps[crop.style].zones:
                a, b, c, d = max(x, x0), max(y, y0), min(x + w, x1 + 1), min(y + h, y1 + 1)
                if c <= a or d <= b:
                    continue
                if kind in (1, 15):
                    names.append((kind, a + crop.dx, b + crop.dy, c - a, d - b, text))
                elif kind in (2, 5, 7, 16, 20) and (a, b, c, d) == (x, y, x + w, y + h):
                    self.zones.append((kind, x + crop.dx, y + crop.dy, w, h, text))
        self.zones += names + [(1, *HUB[:2], HUB[2] - HUB[0] + 1, HUB[3] - HUB[1] + 1, "m44"), (1, 0, 0, 255, 255, "m42")]

    def crop_lights(self):
        out = bytearray()
        for crop in CROPS.values():
            data = dict(self.maps[crop.style].extra)[b"LGHT"]
            for at in range(0, len(data) - 15, 16):
                rgb, x, y, z, radius, *rest = struct.unpack_from("<I4h4B", data, at)
                if crop.inside(x >> 7, y >> 7) and (x >> 7, y >> 7) not in crop.without:
                    out += struct.pack("<I4h4B", rgb, x + crop.dx * 128, y + crop.dy * 128, z, radius, *rest)
        return bytes(out)

    def known(self):
        """The faults the originals have themselves inside the crops (arrows into nothing, unreachable alleys)."""
        cells, junctions = set(), set()
        faults = {style: check_map.weak_cells(m) for style, m in self.maps.items()}
        for crop in CROPS.values():
            weak, boxes = faults[crop.style]
            cells |= {(x + crop.dx, y + crop.dy, z) for x, y, z in weak if crop.inside(x, y)}
            junctions |= {(x + crop.dx, y + crop.dy) for x, y in boxes if crop.inside(x, y)}
        return cells, junctions

    def build(self, styles, fills):
        """-> (map, style file, face fill rows); `fills`: style -> rows of facefills_<map>.csv."""
        self.plan()
        town = MapFile()
        self.emit(town)
        columns = {}  # (x, y) -> (offset, [(style, block)])
        for (x, y), (offset, blocks) in town.columns.items():
            columns[x, y] = (offset, [(BASE, b) for b in blocks])
            if (x, y) in self.region:
                name = self.region[x, y]
                columns[x, y] = (offset, [(CROPS[name].style, (*b[:4], PLAIN_PAVING[CROPS[name].style], *b[5:])) if b[4] == -1
                                          else (BASE, b) for b in blocks])
        for (x, y), (style, blocks) in self.over.items():
            if self.kind[x][y] == "pave" and not any((x, y, z) in self.extra for z in range(2, 8)):
                offset, cell = columns[x, y]
                rails = cell[2 - offset:]
                cell = cell[:2 - offset]
                for z in range(2, max(blocks, default=1) + 1):
                    cell.append((style, blocks.get(z, (0,) * 7)))
                columns[x, y] = (offset, cell if blocks else cell + rails)
        for cell, (style, offset, blocks) in self.copied.items():
            columns[cell] = (offset, [(style, b) for b in blocks])

        joiner = Joiner(styles, BASE, WATER_TILE)
        for cell in sorted(columns):
            for style, b in columns[cell][1]:
                for word in b[:5]:
                    joiner.add_use(style, word & TILE_MASK)
        rows = []
        for crop in CROPS.values():
            for row in fills.get(crop.style, ()):
                x, y = int(row["x"]), int(row["y"])
                if crop.rect[0] < x < crop.rect[2] and crop.rect[1] < y < crop.rect[3] and (x, y) not in crop.without:
                    joiner.add_use(crop.style, int(row["tile"]) & TILE_MASK)
                    rows.append((crop, row))
        for style in styles:
            joiner.add_anim(style, dict(self.maps[style].extra).get(b"ANIM", b""))
        sty = joiner.join()

        def mapped(style, word):
            tile = word & TILE_MASK
            return word_with(word, joiner.number.get((style, tile), tile))
        m = MapFile()
        for cell in sorted(columns):
            offset, blocks = columns[cell]
            m.set_column(*cell, offset, [(*(mapped(s, w) for w in b[:5]), *b[5:]) for s, b in blocks])
        self.light_zones()
        self.crop_zones()
        for zone in self.zones:
            m.add_zone(*zone)
        m.add_extra(b"ANIM", joiner.anim_chunk())
        m.add_extra(b"LGHT", self.light_chunk() + self.crop_lights())
        m.add_extra(b"RGEN", self.graph().pack())
        for crop, row in rows:
            row["x"], row["y"] = int(row["x"]) + crop.dx, int(row["y"]) + crop.dy
            row["tile"] = mapped(crop.style, int(row["tile"]))
        self.joiner = joiner
        return m, sty, [row for _, row in rows]


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", required=True, help="folder for the generated files")
    parser.add_argument("--data", default=None, help="game folder (default: $GTA2_DIR, $RECOMPLAUNCHER_DATA or the per-user reG2 folder)")
    parser.add_argument("--seed", type=int, default=7, help="another seed: other houses and trees")
    args = parser.parse_args(argv)
    data = os.path.join(_gamedata.game_dir(args.data), "data")
    names = sorted({c.style for c in CROPS.values()})
    for name in names:
        if not os.path.isfile(os.path.join(data, name + ".gmp")):
            parser.error("game data not found: %s" % os.path.join(data, name + ".gmp"))
    maps = {n: MapFile.read(os.path.join(data, n + ".gmp")) for n in names}
    styles = {n: Style(os.path.join(data, n + ".sty")) for n in names}
    fills, fields = {}, None
    for n in names:
        path = os.path.join(data, "facefills_%s.csv" % n)
        if os.path.isfile(path):
            with open(path, newline="", encoding="utf-8") as f:
                reader = csv.DictReader(f)
                # The corrections by hand only: the game finds the rest itself (port/3D/face_fill.cpp).
                fills[n], fields = [row for row in reader if row.get("source") != "rule"], reader.fieldnames
    world = Archipelago(maps, args.seed)
    m, sty, rows = world.build(styles, fills)
    os.makedirs(args.out, exist_ok=True)
    m.write(os.path.join(args.out, "testmap.gmp"))
    open(os.path.join(args.out, "testmap.sty"), "wb").write(sty)
    path = os.path.join(args.out, "facefills_testmap.csv")
    if rows:
        with open(path, "w", newline="", encoding="utf-8") as f:
            writer = csv.DictWriter(f, fields, lineterminator="\n")
            writer.writeheader()
            writer.writerows(rows)
    elif os.path.exists(path):
        os.remove(path)
    mis = world.script("archipelago (tools/testmap/make_archipelago.py)", START)
    open(os.path.join(args.out, "testmap.mis"), "w", encoding="ascii").write(mis)
    open(os.path.join(args.out, "testmap.scr"), "wb").write(compile_script(mis))
    gone = world.joiner.replaced
    print("archipelago: %d tiles, %d rare ones on %d faces replaced by similar ones; %d light zones, %d lamps"
          % (len(set(world.joiner.number.values())), len(gone), sum(world.joiner.uses[g[0]] for g in gone),
             sum(z[0] == 2 for z in world.zones), len(world.lamps)))
    return check_map.report(m, mis, world.known())


if __name__ == "__main__":
    sys.exit(main())
