"""The builder the generated test maps share: streets with traffic, bordered surfaces, houses, lamps, signals.

A map is planned on a grid of cell kinds (`Town.kind`) and turned into .gmp blocks at the end (`Town.emit`). A generator
derives from `Town`, gives it the streets (`v_roads`, `h_roads`), fills in the land and the districts and calls `emit`.

Every bordered surface (kerbs, paving, lawns, roof parapets) is drawn from `ART`: which sides of a tile carry the border
and in which corners a border only turns. `Surface` finds the tile, rotation and mirroring for a cell's neighbours.
The signal gantries and the street lamps are the blocks the original maps build them from. All tile numbers are bil.sty's.

The ground may stand on storeys: `level` tells how many a cell is raised and `slope` which way and how a ramp climbs from
there to the next one. The walls that hold the higher ground and the railings on it come by themselves.

The same input and seed give the same bytes: random numbers come only from `Town.rng`, and nothing depends on the order
of a set.
"""
import os
import random
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: E402,F401
import gmpfile  # noqa: E402  (tools/editor3d)
from gmpfile import AIR, FIELD, FLAT, PAVEMENT, ROAD, SIZE, MapFile  # noqa: E402

LEFT, RIGHT, UP, DOWN = 1, 2, 4, 8  # the green arrow bits of a block (block_arrow, Source/map_0x370.hpp)
STEP = {LEFT: (-1, 0), RIGHT: (1, 0), UP: (0, -1), DOWN: (0, 1)}
SOLID = gmpfile.WALL | gmpfile.BULLET_WALL
SUPPORT = 63 << 2  # the slope code of the block under a ramp

WATER_TILE = 608
QUAY_TILE = 502
RAIL_TILE = 850
RAMP_WALL_TILE = 240
# The first slope code of a ramp by the side it rises to: eight cells for a storey, or two for a steep one.
RISE = {UP: 9, DOWN: 17, LEFT: 25, RIGHT: 33}
STEEP = {UP: 1, DOWN: 3, LEFT: 5, RIGHT: 7}
TOP_LEVEL = gmpfile.LEVELS - 1

ASPHALT, PLAIN_ASPHALT = 757, 737  # the first has wheel tracks from west to east
LANES_V = {2: (DOWN, UP), 4: (DOWN, DOWN, UP, UP), 7: (DOWN, DOWN, DOWN, 0, UP, UP, UP)}
LANES_H = {2: (LEFT, RIGHT), 4: (LEFT, LEFT, RIGHT, RIGHT)}

RING = [(-1, -1), (0, -1), (1, -1), (1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0)]


# -- bordered surfaces ------------------------------------------------------------------------------------------

def mask_of(same):
    """Bits of the neighbours in RING order; a diagonal counts only between two orthogonal neighbours."""
    bits = [bool(same(dx, dy)) for dx, dy in RING]
    for d in (0, 2, 4, 6):
        bits[d] = bits[d] and bits[(d - 1) % 8] and bits[(d + 1) % 8]
    return sum(1 << i for i, b in enumerate(bits) if b)


def turned(mask):
    """The neighbourhood turned a quarter clockwise."""
    return ((mask << 2) | (mask >> 6)) & 0xFF


def mirrored(mask):
    """The neighbourhood mirrored left to right (RING index i -> (2 - i) mod 8)."""
    return sum(1 << ((2 - i) % 8) for i in range(8) if mask >> i & 1)


def word_turned(word):
    """The game turns a tile clockwise by the rotation code and mirrors it afterwards."""
    step = -1 if word & 0x2000 else 1
    return (word & 0x3FFF) | (((word >> 14) + step) & 3) << 14


def paving(base):
    """The paving tiles lie in the same order in all three colours."""
    return {base: "", base + 2: "tl bl", base + 3: "t b", base + 5: "t", base + 6: "tl", base + 10: "r b",
            base + 11: "r b tl", base + 12: "l r b", base + 16: "r tl bl", base + 17: "r tl"}


# tile -> its borders: whole sides (t r b l) and corners where the border of two neighbours turns (tl tr br bl)
ART = {
    "road": {757: "", 754: "t", 742: "r b", 745: "tl"},
    "lawn": {216: "", 214: "t", 213: "t l", 218: "l r", 217: "l t r", 210: "tl"},
    "pave": paving(256), "pave_brown": paving(512), "pave_pale": paving(672),
    "stone": {43: "", 41: "t", 40: "t l", 42: "br", 45: "t b", 46: "t r b", 47: "t l br"},
    "grey": {190: "", 188: "t", 189: "l", 187: "t l"},
    "brown": {429: "", 433: "t", 432: "t l"},
    "tarred": {186: "", 183: "t", 184: "l", 182: "t l", 185: "tr"},
    "red": {718: "", 720: "t", 719: "t l", 721: "tl", 722: "t l br", 723: "t b", 724: "l t b", 725: "t r b l",
            726: "r tl bl"},
    "slabs": {663: "", 662: "t", 661: "t l", 664: "tl"},
    "granite": {772: "", 769: "t", 768: "t l", 773: "tl", 771: "l r", 770: "l t r", 774: "r tl", 775: "r tl bl",
                778: "t l br", 779: "t r b l"},
}
SIDES = 0xAA  # the RING bits of the four sides; the others are the corners


class Surface:
    def __init__(self, art):
        names = ("tl", "t", "tr", "r", "br", "b", "bl", "l")
        self.words = {}  # borders as RING bits -> lid word
        self.found = {}  # neighbourhood -> lid word, once looked up
        for tile, borders in art.items():
            bits, word = sum(1 << names.index(n) for n in borders.split()), tile
            for _ in range(2):
                for _ in range(4):
                    self.words.setdefault(bits, word)
                    bits, word = turned(bits), word_turned(word)
                bits, word = mirrored(bits), word ^ 0x2000

    def __call__(self, mask):
        """The word for a cell whose neighbours in `mask` (see mask_of) belong to the same surface."""
        if mask not in self.found:
            self.found[mask] = self.find(mask)
        return self.found[mask]

    def find(self, mask):
        want = ~mask & SIDES
        for i in (0, 2, 4, 6):
            if not mask >> i & 1 and mask >> (i - 1) % 8 & 1 and mask >> (i + 1) % 8 & 1:
                want |= 1 << i

        if want == SIDES and want not in self.words:
            return self.words[0]  # a lone cell: plain, not half a border

        def cost(have):  # no such tile: rather leave a border out than draw one that is not there
            lost, extra = want & ~have, have & ~want
            return (bin(lost & SIDES).count("1") * 10 + bin(extra & SIDES).count("1") * 12
                    + bin(lost & ~SIDES).count("1") + bin(extra & ~SIDES).count("1") * 4)
        return self.words[min(sorted(self.words), key=cost)]


# -- facades ----------------------------------------------------------------------------------------------------

class Style:
    """Wall tiles by storey (ground, middle, top): plain walls and windows; `doors` for the ground floor."""

    def __init__(self, doors, ground, middle, top, roof):
        self.doors, self.ground, self.middle, self.top, self.roof = doors, ground, middle, top, roof


STYLES = {
    "arches": Style([348, 349], ([329], [329, 331]), ([347], [351, 341]), ([345], [342, 337, 340]), "stone"),
    "slate": Style([107], ([118], [111, 118]), ([115], [113, 114, 122]), ([125], [126]), "grey"),
    "gothic": Style([416, 442], ([418], [419]), ([417], [447, 426]), ([445], [427, 446, 439]), "brown"),
    "brick": Style([489], ([485], [485]), ([480], [493, 492]), ([481], [482]), "tarred"),
    "tan": Style([730], ([707], [731, 729]), ([707], [708]), ([732], [733]), "red"),
    "plant": Style([666], ([669], [668]), ([667], [671, 660]), ([658], [665, 657]), "slabs"),
    "cream": Style([792, 793], ([787], [788]), ([776], [785, 796]), ([790], [797]), "granite"),
    "old": Style([168], ([160], [179]), ([165], [180, 161]), ([164], [164]), "tarred"),
    "plaster": Style([503, 511], ([506], [507]), ([506], [508, 507]), ([504], [510]), "red"),
    "chapel": Style([135, 147], ([128], [134]), ([132], [154, 156]), ([129], [158]), "red"),
    "shed": Style([450], ([453], [449, 453]), ([454], [458]), ([455], [455]), None),
}


def face(tile, code):
    """A block word as the original's gantries and lamps have it: the tile and the six flag bits over it."""
    return tile | code << 10


# Per side of a light-controlled crossing: the beam's faces, its walkway lid, the signal's bracket and the lid beside it.
# (first face index, near word flags, far word flags, walkway lid flags, bracket lid flags)
GANTRY = {UP: (2, 0, 4, 0x04, 0x2C), DOWN: (2, 4, 0, 0x2C, 0x04), LEFT: (0, 0, 4, 0x34, 0x14), RIGHT: (0, 4, 0, 0x3C, 0x1C)}
# The beam's two ends, where it meets its posts: (near word, far word, lid) of the west or north one and of the other.
GANTRY_ENDS = {UP: ((0x25A, 0x325A, 0x725B), (0x225A, 0x125A, 0x525B)),
               DOWN: ((0x125A, 0x225A, 0xD25B), (0x325A, 0x25A, 0xF25B)),
               LEFT: ((0x225A, 0x125A, 0x125B), (0x25A, 0x325A, 0xB25B)),
               RIGHT: ((0x325A, 0x25A, 0x325B), (0x125A, 0x225A, 0x925B))}
# Per direction of a street lamp's arm: the post's faces, the bent top (lid flags, slope code), the arm's lid flags.
LAMP = {RIGHT: (0, 4, 0, 0x14, 44, 0x04), LEFT: (0, 0, 4, 0x1C, 43, 0x0C), DOWN: (2, 4, 0, 0x2C, 42, 0x14),
        UP: (2, 0, 4, 0x04, 41, 0x3C)}
NEON = [405, 407, 409, 410, 411, 402, 404]


class Graph:
    """The junction graph (chunk RGEN, RouteFinder::Load_RGEN) the police, the ambulances and the GPS drive by."""

    LIMIT = 544

    def __init__(self):
        self.boxes, self.types, self.links = [], [], []  # links: [N, S, E, W] -> (junction, length) or None
        self.streets = ([], [])  # west to east, north to south: (junction, junction)

    def add(self, x0, y0, x1, y1, kind=1):
        self.boxes.append((x0, y0, x1, y1))
        self.types.append(kind)
        self.links.append([None] * 4)
        return len(self.boxes) - 1

    def join(self, a, b, axis, length=None, ways="both"):
        """`a` lies west (axis 0) or north (axis 1) of `b`; `ways`: "both", "there" (a -> b) or "back"."""
        if length is None:
            middle = [sum(self.boxes[i][axis::2]) for i in (a, b)]
            length = (middle[1] - middle[0]) // 2
        length = max(1, min(63, length))
        there, back = ((2, 3), (1, 0))[axis]
        if ways != "back":
            self.links[a][there] = (b, length)
        if ways != "there":
            self.links[b][back] = (a, length)
        self.streets[axis].append((a, b))

    def pack(self):
        if len(self.boxes) > self.LIMIT:
            raise ValueError("too many junctions: %d" % len(self.boxes))
        data = bytearray(16)  # junction 0 means "none"
        for box, kind, links in zip(self.boxes, self.types, self.links):
            data += struct.pack("<4Hi4B", *[(k[0] + 1) | k[1] << 9 | 0x8000 if k else 0 for k in links], kind, *box)
        data = data.ljust(545 * 16, b"\0")
        for streets in self.streets:
            part = b"".join(struct.pack("<2H4B", a + 1, b + 1, *self.boxes[a][:2], *self.boxes[b][2:]) for a, b in streets)
            data += part.ljust(545 * 8, b"\0")
        return bytes(data) + struct.pack("<3H", len(self.boxes) + 1, len(self.streets[0]), len(self.streets[1]))


class Town:
    # (first cell, width, start, end): a road runs up to and including the far side of the road it ends at.
    v_roads = []
    h_roads = []
    # (first cell of a four-lane vertical road, (north ramp, deck, south ramp, end)): the deck passes over the street there
    flyovers = ()
    quiet = ()  # the vertical roads without traffic
    rail_kinds = ("canal",)  # water that gets a railing along its quay

    def __init__(self, source, seed):
        self.rng = random.Random(seed)
        self.source = source  # bil.gmp: the trees and the tile animations are taken from it
        self.kind = [["water"] * SIZE for _ in range(SIZE)]  # [x][y]
        self.arrows = {}
        self.asphalt = {}  # (x, y) -> the lid of an inner lane, its wheel tracks along the street
        self.words = {}  # (x, y) -> a ground lid that is not its Surface's (road markings)
        self.height = {}  # (x, y) -> the level of the roof
        self.building = {}  # (x, y) -> building number
        self.buildings = []  # (style name or box tiles)
        self.extra = {}  # (x, y, z) -> block, objects over the ground
        self.spans = set()  # cells that stand over water
        self.level = {}  # (x, y) -> storeys the ground is raised by, where it is; of a ramp, those of its foot
        self.slope = {}  # (x, y) -> (the side the ramp rises to, its slope code)
        self.no_lamps = set()
        self.cars, self.pickups, self.junctions, self.zones, self.lamps = [], [], [], [], []
        self.tables = {name: Surface(art) for name, art in ART.items()}

    # How dense the street furniture stands; the level generator has it thinner.
    lamp_pitch = 7  # cells along a street from one lamp to the next, on alternate sides
    lamp_gap = 0  # the least distance between any two lamps or neon signs, of whatever street
    lamp_signals = 3  # how far lamps keep from a crossing with signals
    gantry_signs = True  # direction signs and lifeless signal boxes on the gantries, beside the game's own signal

    def too_near(self, x, y):
        """Whether another lamp or neon sign stands closer than `lamp_gap`."""
        return any((x - a) ** 2 + (y - b) ** 2 < self.lamp_gap ** 2 for a, b, *_ in self.lamps)

    def k(self, x, y):
        return self.kind[x][y] if 0 <= x < SIZE and 0 <= y < SIZE else "water"

    def lift(self, x, y):
        return self.level.get((x, y), 0)

    def even(self, *cells):
        """Whether the cells are level ground of one height."""
        return not any(c in self.slope for c in cells) and len({self.lift(*c) for c in cells}) == 1

    def raise_ground(self, x0, y0, x1, y1, level):
        for x in range(x0, x1 + 1):
            for y in range(y0, y1 + 1):
                self.level[x, y] = level
                self.slope.pop((x, y), None)

    def lay_ramp(self, x0, y0, x1, y1, level, rises, first=RISE):
        """A ramp over the rectangle, from `level` to the storey above, towards the side `rises`."""
        for x in range(x0, x1 + 1):
            for y in range(y0, y1 + 1):
                step = {UP: y1 - y, DOWN: y - y0, LEFT: x1 - x, RIGHT: x - x0}[rises]
                self.level[x, y] = level
                self.slope[x, y] = (rises, first[rises] + step)

    def solid(self, x, y, dx, dy):
        """The highest storey that is filled in the neighbour (dx, dy) of a cell, as seen from the cell."""
        n = (x + dx, y + dy)
        if n in self.height:
            return self.height[n]
        if self.k(*n) in ("water", "canal", "pool"):
            return 0
        rises = self.slope.get(n, (0, 0))[0]
        return 1 + self.lift(*n) + (1 if rises and STEP[rises] == (-dx, -dy) else 0)

    def fill(self, x0, y0, x1, y1, kind, only=None):
        for x in range(x0, x1 + 1):
            for y in range(y0, y1 + 1):
                if only is None or self.kind[x][y] in only:
                    self.kind[x][y] = kind

    def lanes_v(self, road):
        return (0,) * road[1] if road in self.quiet else LANES_V[road[1]]

    def crosses(self, v, h):
        """Whether the two roads meet in a junction."""
        if any(v[0] == x0 and ys[0] <= h[0] < ys[3] for x0, ys in self.flyovers):
            return False
        return v[2] <= h[0] <= v[3] and h[2] <= v[0] <= h[3]

    def railed(self, x, y, dx, dy):
        return self.k(x + dx, y + dy) in self.rail_kinds

    def lay_roads(self):
        flat_h = {}
        for v in self.v_roads:
            x0, w, a, b = v
            for i in range(w):
                for y in range(a, b + 1):
                    self.kind[x0 + i][y] = "road" if LANES_V[w][i] else "median"
                    self.arrows[x0 + i, y] = self.lanes_v(v)[i]
        for y0, w, a, b in self.h_roads:
            for i in range(w):
                for x in range(a, b + 1):
                    self.kind[x][y0 + i] = "road"
                    flat_h[x, y0 + i] = LANES_H[w][i]
        for v in self.v_roads:
            for h in self.h_roads:
                if self.crosses(v, h):
                    self.add_junction(v, h, flat_h)
        inside = {(x, y) for j in self.junctions for x in range(j["x0"], j["x1"] + 1) for y in range(j["y0"], j["y1"] + 1)}
        for cell, arrow in flat_h.items():
            if cell not in inside:
                self.arrows[cell] = arrow
        return flat_h

    def lay_flyovers(self, flat_h):
        """The ramps stand on the ground, the deck passes over the crossing street and its pavements."""
        for x0, (north, deck, south, end) in self.flyovers:
            for x in range(x0, x0 + 4):
                for y in range(north, end):
                    if deck <= y < south:
                        if self.kind[x][y] != "road" or (x, y) not in flat_h:
                            self.kind[x][y] = "pave"
                    else:
                        self.kind[x][y] = "ramp"
            self.no_lamps |= {(x, y) for x in range(x0 - 1, x0 + 5) for y in range(north, end)}

    def pave_streets(self, over):
        """Two cells of pavement along every street, on the kinds `over`; bridges get theirs over the water."""
        streets = [(x, y) for x in range(SIZE) for y in range(SIZE) if self.kind[x][y] in ("road", "ramp")]
        for x, y in streets:
            for dx in range(-2, 3):
                for dy in range(-2, 3):
                    if self.k(x + dx, y + dy) in over:
                        self.kind[x + dx][y + dy] = "pave"

    def add_junction(self, v, h, flat_h):
        x0, x1, y0, y1 = v[0], v[0] + v[1] - 1, h[0], h[0] + h[1] - 1
        arms = {UP: v[2] < y0, DOWN: v[3] > y1, LEFT: h[2] < x0, RIGHT: h[3] > x1}
        self.junctions.append(dict(x0=x0, x1=x1, y0=y0, y1=y1, arms=arms, v=v, h=h,
                                   lights=v[1] >= 4 and h[1] >= 4 and sum(arms.values()) >= 3))
        bend = sum(arms.values()) == 2
        for x in range(x0, x1 + 1):
            for y in range(y0, y1 + 1):
                self.kind[x][y] = "road"
                dv, dh = self.lanes_v(v)[x - x0], flat_h[x, y]
                if bend:  # a corner of the ring: every lane turns on the diagonal
                    i = x - x0 if not arms[LEFT] else x1 - x
                    j = y - y0 if not arms[UP] else y1 - y
                    if i == j:  # the lane that leaves the bend, by its outer or its inner pair of lanes
                        outer_v = arms[self.lanes_v(v)[0 if not arms[LEFT] else -1]]
                        self.arrows[x, y] = dv if (i < v[1] // 2) == outer_v else dh
                    else:
                        self.arrows[x, y] = dh if j < i else dv
                    continue
                keep = 0
                for d, inner in ((dv, (y > y0) if dv == UP else (y < y1)), (dh, (x > x0) if dh == LEFT else (x < x1))):
                    if d and (arms[d] or inner):
                        keep |= d
                self.arrows[x, y] = keep

    def lay_asphalt(self):
        """The wheel tracks of the inner lanes run along the street; through a crossing they follow the street that goes
        straight on, and end in plain asphalt where another one joins it."""
        for x0, w, a, b in self.v_roads:
            self.asphalt.update({(x, y): ASPHALT | 0x4000 for x in range(x0, x0 + w) for y in range(a, b + 1)})
        for j in self.junctions:
            arms = j["arms"]
            across, down = arms[LEFT] and arms[RIGHT], arms[UP] and arms[DOWN]
            for x in range(j["x0"], j["x1"] + 1):
                for y in range(j["y0"], j["y1"] + 1):
                    if across:
                        plain = y == j["y0"] and arms[UP] or y == j["y1"] and arms[DOWN]
                    else:
                        plain = not down or x == j["x0"] and arms[LEFT] or x == j["x1"] and arms[RIGHT]
                    self.asphalt[x, y] = PLAIN_ASPHALT if plain else ASPHALT if across else ASPHALT | 0x4000

    def paint_markings(self):
        self.lay_asphalt()
        turn = {UP: 0xC000, DOWN: 0x4000, LEFT: 0x0000, RIGHT: 0x8000}  # a kerb at the lane's right hand
        near = {(x, y): True for j in self.junctions for x in range(j["x0"], j["x1"] + 1) for y in range(j["y0"], j["y1"] + 1)}
        for j in self.junctions:
            for d, there in j["arms"].items():
                if not there:
                    continue
                along_v = d in (UP, DOWN)
                across = range(j["x0"], j["x1"] + 1) if along_v else range(j["y0"], j["y1"] + 1)
                edge = {UP: j["y0"], DOWN: j["y1"], LEFT: j["x0"], RIGHT: j["x1"]}[d]
                sign = -1 if d in (UP, LEFT) else 1
                lanes = [(c, edge + sign * s) if along_v else (edge + sign * s, c) for c in across for s in range(1, 6)]
                for c in lanes:
                    near[c] = True
                back = {UP: DOWN, DOWN: UP, LEFT: RIGHT, RIGHT: LEFT}[d]  # the way traffic comes in on this arm
                for c in across:
                    x, y = (c, edge + sign) if along_v else (edge + sign, c)
                    if self.k(x, y) != "road":
                        continue
                    before, after = ((x - 1, y), (x + 1, y)) if along_v else ((x, y - 1), (x, y + 1))
                    kerb_a, kerb_b = self.k(*before) != "road", self.k(*after) != "road"
                    if j["lights"]:
                        a, b = (0xC000, 0x4000) if along_v else (0x0000, 0x8000)
                        self.words[x, y] = 736 | a if kerb_a else 736 | b if kerb_b else 744 | b
                    elif self.arrows.get((x, y)) == back and (kerb_a or kerb_b) and \
                            (j["v"] if along_v else j["h"])[1] == 2:
                        self.words[x, y] = 766 | {UP: 0xE000, RIGHT: 0xA000, LEFT: 0x2000, DOWN: 0x6000}[back]
                    if j["lights"] and self.arrows.get((x, y)) == back:  # SLOW before the lights, on the two outer lanes
                        dx, dy = STEP[back]
                        sx, sy = x - 3 * dx, y - 3 * dy
                        rot = {RIGHT: 0x0000, DOWN: 0x4000, LEFT: 0x8000, UP: 0xC000}[back]
                        rx, ry = -dy, dx  # the driver's right hand
                        if self.k(x + rx, y + ry) != "road":
                            self.words[sx, sy] = 749 | rot
                        elif self.k(x + 2 * rx, y + 2 * ry) != "road":
                            self.words[sx, sy] = 741 | rot
        for (x, y), arrow in list(self.arrows.items()):
            if (x, y) in self.words or (x, y) in near or self.k(x, y) != "road" or arrow not in turn:
                continue
            along_v = arrow in (UP, DOWN)
            pos = y if along_v else x
            before, after = ((x - 1, y), (x + 1, y)) if along_v else ((x, y - 1), (x, y + 1))
            kerb_a, kerb_b = self.k(*before) != "road", self.k(*after) != "road"
            a, b = (0xC000, 0x4000) if along_v else (0x0000, 0x8000)
            width = next((r[1] for r in (self.v_roads if along_v else self.h_roads)
                          if r[0] <= (x if along_v else y) < r[0] + r[1]), 4)
            if width == 2:
                if pos % 9 < 6:
                    self.words[x, y] = 764 | (a if kerb_a else b)
            elif pos % 3 == 0:
                self.words[x, y] = (756 | a) if kerb_a else (756 | b) if kerb_b else (758 | b)

    def raise_building(self, x0, y0, x1, y1, top, style, cut=None):
        """A house of `top` - 1 storeys over the cells of the rectangle; `cut` = (x0, y0, x1, y1) stays free."""
        number = len(self.buildings)
        self.buildings.append(style)
        top = min(TOP_LEVEL, top + self.lift(x0, y0))
        for x in range(x0, x1 + 1):
            for y in range(y0, y1 + 1):
                if cut and cut[0] <= x <= cut[2] and cut[1] <= y <= cut[3]:
                    continue
                self.kind[x][y] = "house"
                self.height[x, y] = top
                self.building[x, y] = number
        return number

    def corner_cut(self, x0, y0, x1, y1):
        w, d = (x1 - x0 + 1) // 2, (y1 - y0 + 1) // 2
        w, d = max(2, self.rng.randint(w // 2, w)), max(2, self.rng.randint(d // 2, d))
        cx = x0 if self.rng.random() < 0.5 else x1 - w + 1
        cy = y0 if self.rng.random() < 0.5 else y1 - d + 1
        return cx, cy, cx + w - 1, cy + d - 1

    def split(self, x0, y0, x1, y1, largest, alley):
        w, d = x1 - x0 + 1, y1 - y0 + 1
        if max(w, d) <= largest or max(w, d) < 8 + alley:
            return [(x0, y0, x1, y1)]
        if w >= d:
            at = x0 + w // 2 + self.rng.randint(-w // 10, w // 10)
            return self.split(x0, y0, at - 1, y1, largest, alley) + self.split(at + alley, y0, x1, y1, largest, alley)
        at = y0 + d // 2 + self.rng.randint(-d // 10, d // 10)
        return self.split(x0, y0, x1, at - 1, largest, alley) + self.split(x0, at + alley, x1, y1, largest, alley)

    def block_of_houses(self, lot, styles, heights, largest, alley=2, neon=0.0, setback=0.0):
        x0, y0, x1, y1 = lot
        for a, b, c, d in self.split(x0 + 2, y0 + 2, x1 - 2, y1 - 2, largest, alley):
            w, h = c - a + 1, d - b + 1
            top = self.rng.randint(*heights)
            style = self.rng.choice(styles)
            cut = self.corner_cut(a, b, c, d) if min(w, h) >= 6 and self.rng.random() < 0.45 else None
            number = self.raise_building(a, b, c, d, top, style, cut)
            if cut is None and min(w, h) >= 7 and top >= 4 and self.rng.random() < setback:
                for x in range(a, c + 1):  # the tower stands back from a podium
                    for y in range(b, d + 1):
                        if x in (a, a + 1, c, c - 1) or y in (b, b + 1, d, d - 1):
                            self.height[x, y] = min(TOP_LEVEL, max(2, top - 3) + self.lift(a, b))
            elif min(w, h) >= 4 and top < 6:  # the stair head on the roof
                spots = [(x, y) for x in range(a + 1, c) for y in range(b + 1, d)
                         if all(self.building.get((x + i, y + j)) == number for i in (-1, 0, 1) for j in (-1, 0, 1))]
                if spots:
                    self.height[self.rng.choice(spots)] = min(TOP_LEVEL, top + 1 + self.lift(a, b))
            if self.rng.random() < neon:
                self.hang_sign(a, b, c, d, number)

    def hang_sign(self, x0, y0, x1, y1, number):
        """A neon sign across the pavement, on the house's north or south front."""
        side = self.rng.choice((-1, 1))
        x, y = self.rng.randint(x0, x1), (y0 if side < 0 else y1)
        up = self.lift(x, y)
        if self.building.get((x, y)) == number and self.k(x, y + side) in ("pave",) and self.height[x, y] >= 3 + up and \
                self.even((x, y), (x, y + side)) and not self.too_near(x + 0.5, y + side + 0.5):
            tile = self.rng.choice(NEON)
            self.extra[x, y + side, 3 + up] = (tile, tile | FLAT, 0, 0, 0, 0, AIR)
            self.lamps.append((x + 0.5, y + side + 0.5, 3.2 + up, 0xFF3060 if tile in (405, 409) else 0x30FFC0, 2.5))

    def plant(self, x, y):
        """One tree: the original's 2 x 2 blocks of foliage, which the 3D view replaces with a tree model."""
        cells = [(x + i, y + j) for i in (0, 1) for j in (0, 1)]
        z = 2 + self.lift(x, y)
        if any(self.k(*c) != "lawn" or (*c, z) in self.extra for c in cells) or not self.even(*cells):
            return
        for i in (0, 1):
            for j in (0, 1):
                _, donor = self.source.get_column(184 + i, 194 + j)
                self.extra[x + i, y + j, z], self.extra[x + i, y + j, z + 1] = donor[1], donor[2]

    def scatter_trees(self, x0, y0, x1, y1, count, gap=3):
        placed = []
        for _ in range(count * 12):
            x, y = self.rng.randint(x0, x1 - 1), self.rng.randint(y0, y1 - 1)
            if len(placed) < count and all(max(abs(x - a), abs(y - b)) >= gap for a, b in placed):
                if all(self.k(x + i, y + j) == "lawn" for i in range(-1, 3) for j in range(-1, 3)):
                    self.plant(x, y)
                    placed.append((x, y))

    def build_gardens(self, lot):
        x0, y0, x1, y1 = lot
        self.fill(x0 + 2, y0 + 2, x1 - 2, y1 - 2, "lawn")
        count = max(2, (x1 - x0 - 3) // 8)
        pitch = (x1 - x0 - 3) / count
        for north in (True, False):
            for n in range(count):
                a = int(x0 + 2 + n * pitch) + 1
                w = min(int(pitch) - 3, self.rng.randint(4, 6))
                d = self.rng.randint(3, 4)
                b = y0 + 4 if north else y1 - 3 - d
                self.raise_building(a, b, a + w - 1, b + d - 1, self.rng.choice((2, 2, 3)),
                                    self.rng.choice(("tan", "old", "chapel", "plaster")))
                door = a + w // 2
                self.fill(door, y0 + 2 if north else b + d, door, b - 1 if north else y1 - 2, "pave", ("lawn",))
        self.scatter_trees(x0 + 3, y0 + 3, x1 - 3, y1 - 3, count * 2 + 2)

    def build_gantries(self):
        """A beam over every arm of a crossing with lights, two posts on the pavement. The signal that works the game hangs there
        itself (TrafficLight::Init); with `gantry_signs` there is a sign and a signal box over each lane coming in as well."""
        for j in self.junctions:
            if not j["lights"]:
                continue
            for side, there in j["arms"].items():
                if not there:
                    continue
                first, near, far, walk, bracket = GANTRY[side]
                along_v = side in (UP, DOWN)
                a, b = (j["x0"], j["x1"]) if along_v else (j["y0"], j["y1"])
                edge = {UP: j["y0"], DOWN: j["y1"], LEFT: j["x0"], RIGHT: j["x1"]}[side]
                out = -1 if side in (UP, LEFT) else 1
                up = self.lift(j["x0"], j["y0"])
                back = {UP: DOWN, DOWN: UP, LEFT: RIGHT, RIGHT: LEFT}[side]
                for c in range(a - 1, b + 2):
                    beam, signal = ((c, edge + 2 * out), (c, edge + out)) if along_v else ((edge + 2 * out, c), (edge + out, c))
                    comes_in = self.gantry_signs and self.arrows.get(signal) == back
                    tile = 590 if comes_in else 592
                    faces = [0, 0, 0, 0]
                    faces[first], faces[first + 1] = face(tile, near), face(tile, far)
                    self.extra[(*beam, 3 + up)] = (*faces, face(595, walk), 0, AIR)
                    if comes_in:
                        faces = [0, 0, 0, 0]
                        faces[first], faces[first + 1] = face(591, far), face(591, near)
                        self.extra[(*signal, 3 + up)] = (*faces, face(576, bracket), 0, AIR)
                    if c in (a - 1, b + 1):
                        faces = [0, 0, 0, 0]
                        faces[first], faces[first + 1] = face(577, near), face(577, far)
                        self.extra[(*beam, 2 + up)] = (*faces, 0, 0, AIR)
                        faces[first], faces[first + 1], lid = GANTRY_ENDS[side][c == b + 1]
                        self.extra[(*beam, 3 + up)] = (*faces, lid, 0, AIR)

    def put_lamp(self, x, y, arm):
        dx, dy = STEP[arm]
        up = self.lift(x, y)
        cells = [(x, y, 2 + up), (x, y, 3 + up), (x, y, 4 + up), (x + dx, y + dy, 4 + up)]
        crossing = any(j["x0"] - far <= x <= j["x1"] + far and j["y0"] - far <= y <= j["y1"] + far
                       for j in self.junctions for far in [self.lamp_signals if j["lights"] else 3])
        by_rail = any(self.railed(x, y, dx, dy) for dx, dy in STEP.values())
        if (crossing or by_rail or self.k(x, y) not in ("pave", "median") or self.k(x + dx, y + dy) != "road" or (x, y) in self.no_lamps
                or any(c in self.extra for c in cells) or not self.even((x, y), (x + dx, y + dy))
                or self.too_near(x + dx + 0.5, y + dy + 0.5)):
            return
        first, near, far, bend, slope, lid = LAMP[arm]
        faces = [0, 0, 0, 0]
        faces[first], faces[first + 1] = face(577, near), face(577, far)
        self.extra[cells[0]] = (*faces, 0, 0, AIR)
        self.extra[cells[1]] = (*faces, 0, 0, SUPPORT)
        self.extra[cells[2]] = (0, 0, 0, 0, face(577, bend), 0, slope << 2)
        self.extra[cells[3]] = (0, 0, 0, 0, face(578, lid), 0, AIR)
        self.lamps.append((x + dx + 0.5, y + dy + 0.5, 3.6 + up, 0xFFB868, 4.0))

    def build_lamps(self):
        for first, w, a, b in self.v_roads:
            for n, y in enumerate(range(a + 7, b - 3, self.lamp_pitch)):
                if w == 7:  # the boulevard: single posts on the median, the arms take turns
                    self.put_lamp(first + 3, y, LEFT if n % 2 else RIGHT)
                elif n % 2:
                    self.put_lamp(first - 1, y, RIGHT)
                else:
                    self.put_lamp(first + w, y, LEFT)
        for first, w, a, b in self.h_roads:
            for n, x in enumerate(range(a + 7, b - 3, self.lamp_pitch)):
                if n % 2:
                    self.put_lamp(x, first - 1, DOWN)
                else:
                    self.put_lamp(x, first + w, UP)

    def pave_table(self, x, y):
        return "pave"

    def ground_word(self, x, y):
        kind = self.kind[x][y]
        if (x, y) in self.words:
            return self.words[x, y]
        if kind in ("road", "tarmac"):
            word = self.tables["road"](mask_of(lambda dx, dy: self.k(x + dx, y + dy) in ("road", "tarmac", "ramp", "city")))
            if word != ASPHALT:
                return word
            return PLAIN_ASPHALT if kind == "tarmac" else self.asphalt.get((x, y), word)
        if kind in ("lawn", "median"):
            return self.tables["lawn"](mask_of(lambda dx, dy: self.k(x + dx, y + dy) == kind))
        if kind == "pave":
            name = self.pave_table(x, y)
            return self.tables[name](mask_of(lambda dx, dy: self.k(x + dx, y + dy) == "pave"
                                             and self.pave_table(x + dx, y + dy) == name))
        if kind == "dirt":
            return self.rng.choice((352, 352, 355, 359))
        return 832  # planks

    def emit_ground(self, m):
        types = {"road": ROAD, "tarmac": ROAD, "pave": PAVEMENT, "planks": PAVEMENT, "dirt": FIELD, "lawn": FIELD,
                 "median": FIELD}
        wet = ("water", "canal", "pool")
        for x in range(SIZE):
            for y in range(SIZE):
                kind = self.kind[x][y]
                if kind in ("house", "ramp", "city"):
                    continue
                blocks = []
                if kind in wet or kind == "planks" or (x, y) in self.spans:
                    blocks.append((0, 0, 0, 0, WATER_TILE, 0, FIELD))
                if kind in wet:
                    m.set_column(x, y, 0, blocks)
                    continue
                around = ((-1, 0), (1, 0), (0, -1), (0, 1))
                filled = [self.solid(x, y, dx, dy) for dx, dy in around]
                up, (rises, code) = self.lift(x, y), self.slope.get((x, y), (0, 0))
                water = len(blocks)
                for z in range(1, 2 + up):  # the walls of the ground where the one beside it is lower
                    sides = [(QUAY_TILE if z == 1 else RAMP_WALL_TILE) | SOLID if n < z else 0 for n in filled]
                    blocks.append((*sides, 0, 0, FIELD))
                if rises:  # the ramp stands on the last of them
                    blocks[-1] = (*blocks[-1][:5], 0, SUPPORT)
                    along = 1 if rises in (UP, DOWN) else 0
                    sides = [RAMP_WALL_TILE | SOLID if i // 2 != along and n < 2 + up and (x + dx, y + dy) not in self.slope else 0
                             for i, ((dx, dy), n) in enumerate(zip(around, filled))]
                else:
                    sides = blocks.pop()[:4]
                blocks.append((*sides, self.ground_word(x, y), self.arrows.get((x, y), 0) if kind == "road" else 0,
                               code << 2 | types[kind]))
                m.set_column(x, y, 1 - water, blocks)
                rails = [kind != "road" and not rises and (self.railed(x, y, dx, dy) or n < up + 1 and up > 0)
                         for (dx, dy), n in zip(around, filled)]
                if any(rails):  # a flat face with the walls' bits, and its back on the opposite face
                    faces = [0, 0, 0, 0]
                    for i, there in enumerate(rails):
                        if there:
                            faces[i], faces[i ^ 1] = RAIL_TILE | SOLID | FLAT, faces[i ^ 1] or RAIL_TILE
                    m.set_block(x, y, 2 + up, (*faces, 0, 0, AIR))

    def emit_flyover(self, m, x0, ys):
        x1, (north_end, deck, south, end_y) = x0 + 3, ys
        lids = {x0: 754 | 0xC000, x0 + 1: 757 | 0x4000, x0 + 2: 757 | 0x4000, x1: 754 | 0x4000}
        wall = RAMP_WALL_TILE | SOLID
        for x in range(x0, x1 + 1):
            left, right = (wall if x == x0 else 0), (wall if x == x1 else 0)
            arrow = LANES_V[4][x - x0]
            for y in range(north_end, end_y):
                if deck <= y < south:
                    top = wall if y == deck else 0
                    m.set_block(x, y, 3, (left, right, 0, 0, lids[x], arrow, ROAD))
                    rail = RAIL_TILE | SOLID | FLAT
                    if x in (x0, x1):
                        m.set_block(x, y, 4, (rail if x == x0 else RAIL_TILE, rail if x == x1 else RAIL_TILE, 0, 0, 0, 0, AIR))
                    continue
                north = y < deck
                step = y - north_end if north else end_y - 1 - y  # 0..15 from the street up
                level = 2 + step // 8
                slope = (17 if north else 9) + step % 8
                blocks = [(0, 0, 0, 0, 0, 0, FIELD)]
                if level == 3:
                    end = y == deck - 1 or y == south  # the abutment beside the street below
                    top, bottom = (wall if end and not north else 0), (wall if end and north else 0)
                    blocks.append((left, right, top, bottom, 0, 0, SUPPORT))
                else:
                    blocks[0] = (0, 0, 0, 0, 0, 0, SUPPORT)
                blocks.append((left, right, 0, 0, lids[x], arrow, slope << 2 | ROAD))
                m.set_column(x, y, 1, blocks)

    def wall_tile(self, style, number, face, along, length, z, top, ground=2):
        """Windows in even rows with a plain bay at each corner, one door in the middle of the ground floor."""
        if isinstance(style, tuple):
            return style[0]
        s = STYLES[style]
        if z < ground:  # the footing of a house beside lower ground
            return s.middle[0][0]
        storey = s.ground if z == ground else s.top if z == top else s.middle
        pick = (number * 7 + face * 3) % 97
        if z == ground and along == length // 2 and length >= 3:
            return s.doors[pick % len(s.doors)]
        plain = length >= 4 and along in (0, length - 1)
        tiles = storey[0] if plain else storey[1]
        return tiles[(pick + (along % 2 if z == ground else 0)) % len(tiles)]

    def emit_buildings(self, m):
        steps = ((-1, 0), (1, 0), (0, -1), (0, 1))
        for (x, y), top in self.height.items():
            number = self.building[x, y]
            style = self.buildings[number]
            around = [self.solid(x, y, dx, dy) for dx, dy in steps]
            blocks = []
            for z in range(2, top + 1):
                faces = [0, 0, 0, 0]
                for f, (dx, dy) in enumerate(steps):
                    if around[f] >= z:
                        continue
                    ux, uy = (0, 1) if dx else (1, 0)  # where this cell sits along its wall

                    def in_wall(s, n):
                        c = (x + ux * s * n, y + uy * s * n)
                        return self.building.get(c) == number and self.height[c] == top and \
                            self.solid(*c, dx, dy) < z
                    before = next(n for n in range(64) if not in_wall(-1, n + 1))
                    after = next(n for n in range(64) if not in_wall(1, n + 1))
                    faces[f] = SOLID | self.wall_tile(style, number, f, before, before + after + 1, z, top,
                                                             2 + self.lift(x, y))
                blocks.append((*faces, 0, 0, FIELD))
            if isinstance(style, tuple):
                lid = style[1]
            elif STYLES[style].roof is None:
                lid = 241
            else:
                lid = self.tables[STYLES[style].roof](mask_of(
                    lambda dx, dy: self.building.get((x + dx, y + dy)) == number and self.height[x + dx, y + dy] >= top))
            blocks[-1] = (*blocks[-1][:4], lid, 0, FIELD)
            m.set_column(x, y, 2, blocks)

    def light_zones(self):
        for n, j in enumerate(j for j in self.junctions if j["lights"]):
            self.zones.append((2, j["x0"], j["y0"], j["x1"] - j["x0"] + 1, j["y1"] - j["y0"] + 1, "t%d" % n))

    def graph(self):
        """The junctions with their neighbours and the streets between them."""
        g = Graph()
        for j in self.junctions:
            g.add(j["x0"], j["y0"], j["x1"], j["y1"])
        for roads, key, axis in ((self.v_roads, "v", 1), (self.h_roads, "h", 0)):
            for r in roads:
                row = sorted((i for i, j in enumerate(self.junctions) if j[key] == r), key=lambda i: g.boxes[i][axis])
                for a, b in zip(row, row[1:]):
                    g.join(a, b, axis)
        return g

    def light_chunk(self):
        out = bytearray()
        for x, y, z, rgb, radius in self.lamps:
            out += struct.pack("<I4h4B", rgb, int(x * 128), int(y * 128), int(z * 128), int(radius * 128), 255, 0, 0, 0)
        return bytes(out)

    def script(self, title, start):
        lines = ["// reG2-3D %s" % title, "PLAYER_PED p1 = (%.1f, %.1f, 255.0) 0 0" % start, ""]
        for n, (x, y, rot, model, *paint) in enumerate(self.cars):  # without a paint number the car has its sprite's own
            lines.append("PARKED_CAR car_%02d = (%.1f, %.1f) %d %d %d" % (n, x, y, rot, model, *(paint or [-1])))
        lines.append("")
        for n, (x, y, what) in enumerate(self.pickups):
            lines.append("GENERATOR gen_%02d = (%.1f, %.1f) 0 COLLECT_%02d 1000 3000 10" % (n, x, y, what))
        lines += ["", "LEVELSTART"] + ["SWITCH_GENERATOR (gen_%02d, ON)" % n for n in range(len(self.pickups))]
        return "\n".join(lines + ["LEVELEND", ""])

    def emit(self, m):
        self.emit_ground(m)
        for x0, ys in self.flyovers:  # before the buildings and the objects over the ground
            self.emit_flyover(m, x0, ys)
        self.emit_buildings(m)
        for (x, y, z), block in self.extra.items():
            m.set_block(x, y, z, block)
