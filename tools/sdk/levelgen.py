"""The SDK's level generator: a seed (any text) and a few settings in, a whole playable level out.

The seed decides everything the settings leave on "auto": how many islands there are and where the straits and the river
run, the coast, the street plan and the width of every street, the flyovers, the districts and every house, tree, lamp,
parked car and pickup. The same settings give the same bytes on every machine and every Python: each stage draws from a
random stream of its own, named after the seed and the stage, so a change to one stage leaves the others as they were.

How a level is planned (`Plan`): streets lie on a lattice of vertical and horizontal lines. The cells of the lattice are
land or sea; a stretch of a line is a street where it has land beside it, a bridge where it was picked to cross a
strait. Taking land away at the edge gives the islands their shape, taking inner streets away gives large lots.
`Level` then draws the plan with the shared builder (tools/testmap/townkit.py) in the tiles of bil.sty, and check_map.py
tests the result: traffic that can reach every road, nothing standing in a wall, a sound junction graph.
"""
import dataclasses
import hashlib
import json
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: E402,F401
import check_map  # noqa: E402  (tools/testmap)
from gmpfile import SIZE, MapFile  # noqa: E402  (tools/editor3d)
from make_testmap import compile_script  # noqa: E402
from townkit import DOWN, LEFT, RIGHT, UP, Town  # noqa: E402

VERSION = 1  # raise it when the same settings start to give another level: the projects' hand edits belong to one level
STYLE = "bil"  # the tile numbers in townkit.py are this style's
CENTRE = SIZE // 2
MAX_SPAN = 208  # the streets' extent; the coast needs the rest
RAMP = 16  # the length of a flyover's ramp, two storeys of eight steps
MAX_LIGHTS = 40  # crossings with signals; the game holds 100, the originals have 30 to 44

CHOICES = {
    "size": ("small", "medium", "large"),
    "islands": ("auto", "1", "2", "3", "4"),
    "river": ("auto", "yes", "no"),
    "flyovers": ("auto", "no"),
    "character": ("auto", "mixed", "downtown", "residential", "industrial"),
}


@dataclasses.dataclass(frozen=True)
class Settings:
    seed: str = "1"
    size: str = "medium"
    islands: str = "auto"
    river: str = "auto"
    flyovers: str = "auto"
    character: str = "auto"

    def __post_init__(self):
        object.__setattr__(self, "seed", str(self.seed).strip() or "1")
        for name, allowed in CHOICES.items():
            value = str(getattr(self, name))
            if value not in allowed:
                raise ValueError("%s: %r is not one of %s" % (name, value, ", ".join(allowed)))
            object.__setattr__(self, name, value)

    @classmethod
    def from_dict(cls, data):
        return cls(**{f.name: data[f.name] for f in dataclasses.fields(cls) if f.name in data})

    def to_dict(self):
        return dataclasses.asdict(self)

    def digest(self):
        """Names the level these settings give; another version of the generator gives another level."""
        text = json.dumps([VERSION, self.to_dict()], sort_keys=True)
        return hashlib.sha256(text.encode("utf-8")).hexdigest()[:12]

    def stream(self, stage):
        return random.Random("%s/%s" % (self.seed, stage))


class Plan:
    """The lattice: which cells are land, which stretches are streets, where the lines lie."""

    def __init__(self, settings):
        self.s = settings
        rng = settings.stream("plan")
        self.nx, self.ny = {"small": (3, 3), "medium": (5, 5), "large": (7, 7)}[settings.size]
        if settings.size != "small":
            self.nx += rng.choice((-1, 0, 0))
            self.ny += rng.choice((-1, 0, 0))
        islands = settings.islands
        if islands == "auto":
            islands = rng.choice({"small": "112", "medium": "11223", "large": "12234"}[settings.size])
        self.wanted = int(islands)
        self.choose_straits(rng)
        self.choose_river(rng)
        self.shape_coast(rng)
        self.lay_streets(rng)
        self.build_bridges(rng)
        self.open_lots(rng)
        self.choose_widths(rng)
        self.choose_flyovers(rng)
        self.place_lines(rng)

    # -- land and sea ----------------------------------------------------------------------------------------------

    def choose_straits(self, rng):
        self.strait_x = self.strait_y = None
        if self.wanted == 2:
            if rng.random() < 0.5:
                self.strait_x = self.middle(rng, self.nx)
            else:
                self.strait_y = self.middle(rng, self.ny)
        elif self.wanted >= 3:
            self.strait_x, self.strait_y = self.middle(rng, self.nx), self.middle(rng, self.ny)
        if self.strait_x is not None:
            if self.s.river == "yes" and max(self.strait_x, self.nx - self.strait_x) < 3:
                self.nx, self.strait_x = 4, rng.choice((1, 3))  # one side stays wide enough for the river asked for
            self.nx += 1
        if self.strait_y is not None:
            self.ny += 1
        whole = None if self.wanted != 3 else rng.choice(("west", "east"))  # the side the second strait stops at
        self.land = {}
        for i in range(self.nx):
            for j in range(self.ny):
                wet = i == self.strait_x
                if j == self.strait_y:
                    side = "west" if self.strait_x is not None and i < self.strait_x else "east"
                    wet = wet or side != whole
                self.land[i, j] = not wet

    @staticmethod
    def middle(rng, count):
        """Where a strait goes in: after the k-th column, at least one column on both sides."""
        return min(count - 1, max(1, count // 2 + rng.choice((-1, 0, 0, 1)))) if count > 3 else 1 + rng.randrange(count - 1)

    def choose_river(self, rng):
        """The river takes a column with land on both sides; every street that crosses the column gets a bridge."""
        self.river = None
        roll = rng.random() < 0.55  # drawn in any case: a setting must not shift the numbers that come after
        columns = [i for i in range(1, self.nx - 1) if i != self.strait_x and
                   any(all(self.land[k, j] for k in (i - 1, i, i + 1)) for j in range(self.ny))]
        pick = rng.random()
        if columns and (self.s.river == "yes" or self.s.river == "auto" and roll and self.s.size != "small"):
            self.river = columns[int(pick * len(columns))]

    def shape_coast(self, rng):
        """Takes cells off the edge so that the islands are not rectangles; every island stays in one piece."""
        cells = sorted(self.land)
        for _ in range({"small": 1, "medium": 4, "large": 9}[self.s.size]):
            c = rng.choice(cells)
            around = [(c[0] + dx, c[1] + dy) for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1))]
            outer = [n for n in around if not self.land.get(n)]
            if not self.land[c] or not outer or c[0] == self.river or len(outer) == 4:
                continue
            before = self.islands()
            home = next(part for part in before if c in part)
            self.land[c] = False
            if len(home) <= 4 or len(self.islands()) != len(before):
                self.land[c] = True

    def islands(self):
        """The land cells that hang together over a common street, largest part first."""
        left, parts = {c for c, dry in self.land.items() if dry}, []
        while left:
            part, todo = set(), [min(left)]
            while todo:
                c = todo.pop()
                if c in left:
                    left.discard(c)
                    part.add(c)
                    todo += [(c[0] + dx, c[1] + dy) for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1))]
            parts.append(part)
        return sorted(parts, key=lambda p: (-len(p), min(p)))

    # -- streets ---------------------------------------------------------------------------------------------------
    # A stretch is ("v", i, j): on the vertical line i from the horizontal line j to j + 1; ("h", j, i) likewise.

    @staticmethod
    def beside(stretch):
        """The two lattice cells a stretch runs between."""
        axis, line, at = stretch
        return ((line - 1, at), (line, at)) if axis == "v" else ((at, line - 1), (at, line))

    @staticmethod
    def ends(stretch):
        axis, line, at = stretch
        return ((line, at), (line, at + 1)) if axis == "v" else ((at, line), (at + 1, line))

    def at_node(self, node):
        i, j = node
        arms = {UP: ("v", i, j - 1), DOWN: ("v", i, j), LEFT: ("h", j, i - 1), RIGHT: ("h", j, i)}
        return {d for d, s in arms.items() if s in self.streets}

    def lay_streets(self, rng):
        every = [("v", i, j) for i in range(self.nx + 1) for j in range(self.ny)]
        every += [("h", j, i) for j in range(self.ny + 1) for i in range(self.nx)]
        self.streets = {s for s in every if any(self.land.get(c) for c in self.beside(s))}
        self.bridges = set()

    def build_bridges(self, rng):
        """Bridges across the straits: one or two between every two islands that face each other."""
        parts = self.islands()
        home = {}
        for n, part in enumerate(parts):
            for s in sorted(self.streets):
                if any(c in part for c in self.beside(s)):
                    for node in self.ends(s):
                        home[node] = n
        ways = {}
        every = [("h", j, i) for j in range(self.ny + 1) for i in range(self.nx)]
        every += [("v", i, j) for i in range(self.nx + 1) for j in range(self.ny)]
        for s in every:
            a, b = self.ends(s)
            if s not in self.streets and a in home and b in home and home[a] != home[b]:
                ways.setdefault(tuple(sorted((home[a], home[b]))), []).append(s)
        for pair in sorted(ways):
            spare = sorted(ways[pair])
            # the first bridge in the middle of the shore, the second well away from it
            first = spare[len(spare) // 2 if rng.random() < 0.7 else rng.randrange(len(spare))]
            picked = [first] + [s for s in rng.sample(spare, len(spare)) if abs(s[1] - first[1]) >= 2][:1]
            self.bridges |= set(picked)
        self.streets |= self.bridges
        joined, todo = set(), [0]
        links = {(home[a], home[b]) for a, b in map(self.ends, self.bridges)}
        while todo:
            n = todo.pop()
            if n not in joined:
                joined.add(n)
                todo += [b if a == n else a for a, b in links if n in (a, b)]
        for n, part in enumerate(parts):
            if n not in joined:  # an island nothing can reach is no part of the town
                for c in part:
                    self.land[c] = False
                for s in [s for s in self.streets if not any(self.land.get(c) for c in self.beside(s)) and s not in self.bridges]:
                    self.streets.discard(s)

    def open_lots(self, rng):
        """Takes inner streets away where that leaves neither a dead end nor a new corner."""
        inner = sorted(s for s in self.streets if all(self.land.get(c) for c in self.beside(s)))
        self.joined = {}  # a cell -> the first cell of the lot of two it belongs to
        for s in rng.sample(inner, len(inner)):
            a, b = self.beside(s)
            if len(self.joined) > 2 * len(inner) * 0.16 or a in self.joined or b in self.joined:
                continue
            if self.river in (a[0], b[0]):
                continue
            self.streets.discard(s)
            if all(self.at_node(n) in ({UP, DOWN}, {LEFT, RIGHT}) or len(self.at_node(n)) >= 3 for n in self.ends(s)):
                self.joined[a] = self.joined[b] = a
            else:
                self.streets.add(s)

    def choose_widths(self, rng):
        bends = [n for n in ((i, j) for i in range(self.nx + 1) for j in range(self.ny + 1))
                 if len(self.at_node(n)) == 2 and self.at_node(n) not in ({UP, DOWN}, {LEFT, RIGHT})]
        four_v, four_h = {n[0] for n in bends}, {n[1] for n in bends}  # only four-lane streets turn a corner
        self.wv = [4 if i in four_v else rng.choice((2, 2, 4)) for i in range(self.nx + 1)]
        self.wh = [4 if j in four_h else rng.choice((2, 2, 4)) for j in range(self.ny + 1)]
        free = [i for i in range(1, self.nx) if i not in four_v]
        if free and self.s.size != "small":  # one boulevard with a green median, the longest street that can be one
            self.wv[max(free, key=lambda i: (sum(("v", i, j) in self.streets for j in range(self.ny)), -abs(2 * i - self.nx)))] = 7

    def choose_flyovers(self, rng):
        """Crossings where a four-lane street passes over the other one; the rows beside them get room for the ramps."""
        spots = [(i, j) for i in range(1, self.nx) for j in range(1, self.ny)
                 if self.wv[i] != 7 and self.at_node((i, j)) == {UP, DOWN, LEFT, RIGHT} and self.strait_y not in (j - 1, j)
                 and not {("v", i, j - 1), ("v", i, j)} & self.bridges]
        most = rng.choice({"small": (0, 0, 1), "medium": (0, 1, 1), "large": (1, 1, 2)}[self.s.size])
        self.flown = []
        for i, j in rng.sample(spots, len(spots)):
            if self.s.flyovers != "no" and len(self.flown) < most and all(i != a for a, _ in self.flown):
                self.flown.append((i, j))
                self.wv[i] = 4

    def place_lines(self, rng):
        def lines(widths, special, least):
            gaps = [special.get(k) or rng.randint(17, 28) for k in range(len(widths) - 1)]
            gaps = [max(gap, least.get(k, 0)) for k, gap in enumerate(gaps)]
            while sum(gaps) + sum(widths) > MAX_SPAN:
                k = max((k for k in range(len(gaps)) if k not in special), key=lambda k: gaps[k] - least.get(k, 17))
                gaps[k] -= 1
            at, out = CENTRE - (sum(gaps) + sum(widths)) // 2, []
            for w, gap in zip(widths, gaps + [0]):
                out.append(at)
                at += w + gap
            return out
        special_x = {self.strait_x: rng.randint(24, 30), self.river: rng.randint(32, 35)}
        special_y = {self.strait_y: rng.randint(24, 30)}
        ramps = {k: RAMP + 7 for _, j in self.flown for k in (j - 1, j)}  # 3 cells beside the deck, 4 before the next street
        self.xs = lines(self.wv, {k: v for k, v in special_x.items() if k is not None}, {})
        self.ys = lines(self.wh, {k: v for k, v in special_y.items() if k is not None}, ramps)
        self.flyovers = []
        for i, j in self.flown:
            deck, south = self.ys[j] - 3, self.ys[j] + self.wh[j] + 3
            self.flyovers.append((self.xs[i], (deck - RAMP, deck, south, south + RAMP)))

    # -- what the builder needs --------------------------------------------------------------------------------------

    def roads(self):
        """The runs of stretches as the builder's road tuples: (vertical, horizontal)."""
        out = ([], [])
        for n, (axis, starts, widths, cross, cross_w) in enumerate((("v", self.xs, self.wv, self.ys, self.wh),
                                                                     ("h", self.ys, self.wh, self.xs, self.wv))):
            for line, (at, w) in enumerate(zip(starts, widths)):
                first = None
                for k in range(len(cross)):
                    if (axis, line, k) in self.streets:
                        first = k if first is None else first
                    elif first is not None:
                        out[n].append((at, w, cross[first], cross[k] + cross_w[k] - 1))
                        first = None
        return out

    def cell_rect(self, c):
        i, j = c
        return self.xs[i] + self.wv[i], self.ys[j] + self.wh[j], self.xs[i + 1] - 1, self.ys[j + 1] - 1

    def lots(self):
        """The land between the streets as rectangles with their lattice cells."""
        out = []
        for c in sorted(self.land):
            if not self.land[c] or self.joined.get(c, c) != c:
                continue
            cells = [c] + [d for d, first in sorted(self.joined.items()) if first == c and d != c]
            rects = [self.cell_rect(d) for d in cells]
            out.append(((min(r[0] for r in rects), min(r[1] for r in rects), max(r[2] for r in rects),
                         max(r[3] for r in rects)), cells))
        return out


class Lot:
    def __init__(self, rect, island, river=False):
        self.rect, self.island, self.river, self.use = rect, island, river, "pave"

    @property
    def middle(self):
        return (self.rect[0] + self.rect[2]) / 2, (self.rect[1] + self.rect[3]) / 2

    @property
    def inner(self):
        """The width and depth inside the pavement along the streets."""
        return self.rect[2] - self.rect[0] - 3, self.rect[3] - self.rect[1] - 3


PAVING = {"downtown": "pave", "civic": "pave", "shops": "pave_brown", "mixed": "pave_brown", "homes": "pave_pale",
          "park": "pave_pale", "docks": "pave", "carpark": "pave", "green": "pave_pale"}
AREA_NAMES = ["m%02d" % n for n in range(1, 31)]  # keys of the district names in the game's text file
# Car models with the paint numbers all of a row's models have (chunk CARI of the style).
PAINTS = [((18, 41, 42, 44, 45, 50, 82), (3, 12, 27, 25, 20, 1, 33, 19, 24, 26, 28)),
          ((1, 2, 19, 31, 37, 46, 47, 70, 71, 83), (5, 6, 15, 0, 16, 32)),
          ((0, 8, 10, 16, 29, 39, 40), (29, 18, 11, 13, 8, 22, 21, 23, 3, 30, 4, 35))]
TRUCKS = [(7, 9), (7, 13), (68, 25), (68, 6), (63, 12), (63, 20), (21, 18), (69, 11)]
PICKUPS = [0, 1, 30, 31, 4, 6, 8, 32, 34]
WET = ("water", "canal", "pool")


class Level(Town):
    rail_kinds = ("canal",)

    def __init__(self, source, settings):
        super().__init__(source, 0)
        self.settings = settings
        self.plan = Plan(settings)
        self.v_roads, self.h_roads = self.plan.roads()
        self.flyovers = self.plan.flyovers
        self.paving = {}
        self.lots = []
        self.start = None

    def stage(self, name):
        self.rng = self.settings.stream(name)

    def pick_car(self):
        models, paints = self.rng.choice(PAINTS)
        return self.rng.choice(models), self.rng.choice(paints)

    # -- the ground ------------------------------------------------------------------------------------------------

    def build_land(self):
        """Land is what lies near the streets and lots; how near, a slow wave along the coast decides."""
        self.stage("coast")
        plan = self.plan
        far = [[99.0] * SIZE for _ in range(SIZE)]
        for c, dry in plan.land.items():
            if dry:
                x0, y0, x1, y1 = plan.cell_rect(c)
                for x in range(x0 - plan.wv[c[0]], x1 + plan.wv[c[0] + 1] + 1):
                    for y in range(y0 - plan.wh[c[1]], y1 + plan.wh[c[1] + 1] + 1):
                        far[x][y] = 0.0
        self.spread(far)
        waves = [(self.rng.uniform(0.05, 0.17), self.rng.uniform(0.05, 0.17), self.rng.uniform(0, 6.28)) for _ in range(4)]
        straits = []
        if plan.strait_x is not None:
            straits.append((0, plan.xs[plan.strait_x] + plan.wv[plan.strait_x], plan.xs[plan.strait_x + 1] - 1))
        if plan.strait_y is not None:
            straits.append((1, plan.ys[plan.strait_y] + plan.wh[plan.strait_y], plan.ys[plan.strait_y + 1] - 1))
        for x in range(3, SIZE - 3):
            for y in range(3, SIZE - 3):
                swing = sum(math.sin(a * x + b * y + p) if n % 2 else math.sin(a * x - b * y + p)
                            for n, (a, b, p) in enumerate(waves)) / 4  # -1 .. 1
                reach = 9.0 + 6.0 * swing
                for axis, a, b in straits:  # they stay open; the coast draws back gradually towards their mouths
                    away = max(a - (x, y)[axis], (x, y)[axis] - b, 0)
                    reach = min(reach, 5.0 + 1.5 * swing + away * 0.6)
                if far[x][y] <= reach:
                    self.kind[x][y] = "lawn"
        self.far = far
        if plan.river is not None:
            self.dig_river()
        self.build_islets()

    @staticmethod
    def spread(far):
        """Distances from the zero cells (two passes, 1 straight and 1.4 across)."""
        order = range(SIZE)
        for xs, ys, s in ((order, order, -1), (order[::-1], order[::-1], 1)):
            for x in xs:
                for y in ys:
                    best = far[x][y]
                    for dx, dy, d in ((s, 0, 1.0), (0, s, 1.0), (s, s, 1.4), (s, -s, 1.4)):
                        if 0 <= x + dx < SIZE and 0 <= y + dy < SIZE and far[x + dx][y + dy] + d < best:
                            best = far[x + dx][y + dy] + d
                    far[x][y] = best

    def dig_river(self):
        i = self.plan.river
        x0, x1 = self.plan.xs[i] + self.plan.wv[i], self.plan.xs[i + 1] - 1
        a, b, p, q = self.rng.uniform(0.04, 0.07), self.rng.uniform(0.09, 0.14), self.rng.uniform(0, 6.28), self.rng.uniform(0, 6.28)
        self.river_banks = (SIZE, 0)
        width = self.rng.randint(6, 8)
        for y in range(SIZE):
            west = round((x0 + x1 + 1 - width) / 2 + 1.4 * math.sin(a * y + p) + 0.8 * math.sin(b * y + q))
            self.river_banks = (min(self.river_banks[0], west), max(self.river_banks[1], west + width - 1))
            self.fill(west, y, west + width - 1, y, "canal", ("lawn",))

    def build_islets(self):
        """Small rocks of green out at sea."""
        placed = []
        for _ in range(60):
            r = self.rng.uniform(2.5, 5.5)
            x, y = self.rng.randint(12, SIZE - 13), self.rng.randint(12, SIZE - 13)
            if len(placed) < 4 and self.far[x][y] > 24 + r and all(math.hypot(x - a, y - b) > 26 for a, b in placed):
                placed.append((x, y))
                for i in range(-7, 8):
                    for j in range(-7, 8):
                        if math.hypot(i * 0.85, j) + 0.7 * math.sin(i * 1.3 + j) <= r and self.k(x + i, y + j) == "water":
                            self.kind[x + i][y + j] = "lawn"

    def railed(self, x, y, dx, dy):
        """Railings stand along the river and on the bridges, not along the open coast."""
        return super().railed(x, y, dx, dy) or (x, y) in self.spans and self.k(x + dx, y + dy) in WET

    def build_streets(self):
        self.spans |= {(x, y) for x in range(SIZE) for y in range(SIZE) if self.kind[x][y] in WET}
        flat_h = self.lay_roads()
        lit = [j for j in self.junctions if j["lights"]]
        for j in lit[MAX_LIGHTS:]:
            j["lights"] = False
        self.lay_flyovers(flat_h)
        self.pave_streets(("lawn", "canal", "water"))
        self.paint_markings()

    # -- the districts ---------------------------------------------------------------------------------------------

    def cut_lots(self):
        parts = self.plan.islands()
        for rect, cells in self.plan.lots():
            island = next(n for n, part in enumerate(parts) if cells[0] in part)
            if self.plan.river is not None and cells[0][0] == self.plan.river:
                x0, y0, x1, y1 = rect
                west, east = self.river_banks
                self.lots.append(Lot((x0, y0, west - 1, y1), island, True))
                self.lots.append(Lot((east + 1, y0, x1, y1), island, True))
            else:
                self.lots.append(Lot(rect, island))
        self.centre = (sum(l.middle[0] for l in self.lots) / len(self.lots), sum(l.middle[1] for l in self.lots) / len(self.lots))

    def zone_lots(self):
        """Downtown round one lot near the middle, shops round it, industry on one side of the coast, homes elsewhere."""
        self.stage("districts")
        rng, lots = self.rng, self.lots
        character = self.settings.character
        rolled = rng.choice(("mixed", "mixed", "downtown", "residential", "industrial"))
        character = rolled if character == "auto" else character
        self.character = character
        towers, shops, plants = {"mixed": (0.16, 0.25, 0.18), "downtown": (0.36, 0.34, 0.08),
                                 "residential": (0.06, 0.18, 0.06), "industrial": (0.10, 0.20, 0.42)}[character]
        near = sorted(lots, key=lambda l: math.dist(l.middle, self.centre))
        core = near[rng.randrange(max(1, len(near) // 5))].middle
        angle = rng.uniform(0, 2 * math.pi)
        side = (math.cos(angle), math.sin(angle))
        left = list(lots)

        def take(count, key, use, fits=lambda l: True):
            for lot in sorted((l for l in left if fits(l)), key=key)[:count]:
                lot.use = use
                left.remove(lot)

        def out(l):
            return -((l.middle[0] - self.centre[0]) * side[0] + (l.middle[1] - self.centre[1]) * side[1])
        for lot in [l for l in left if min(l.inner) < 5]:
            lot.use = "green"
            left.remove(lot)
        count = len(lots)

        def from_core(l):
            return math.dist(l.middle, core)
        take(1, from_core, "civic", lambda l: 16 <= l.inner[0] <= 32 and 13 <= l.inner[1] <= 28)
        take(round(count * plants), out, "docks", lambda l: min(l.inner) >= 10)
        take(max(1, round(count * towers)), from_core, "downtown")
        parks = [l for l in left if min(l.inner) >= 12]
        for lot in rng.sample(parks, min(len(parks), max(1, round(count * (0.16 if character == "residential" else 0.10))))):
            lot.use = "park"
            left.remove(lot)
        take(round(count * shops), from_core, "shops")
        take(1 if self.settings.size != "large" else 2, from_core, "carpark", lambda l: l.inner[0] >= 12 and l.inner[1] >= 10)
        for lot in left:
            lot.use = "homes" if min(lot.inner) >= 9 and rng.random() < 0.65 else "mixed"

    def build_lots(self):
        self.stage("houses")
        shops = ["gothic", "brick", "tan", "plaster"]
        for lot in self.lots:
            x0, y0, x1, y1 = lot.rect
            self.fill(x0, y0, x1, y1, "pave", ("lawn",))
            for x in range(x0, x1 + 1):
                for y in range(y0, y1 + 1):
                    self.paving[x, y] = PAVING[lot.use]
            if lot.use == "downtown":
                tall = self.rng.sample(["arches", "slate", "cream", "plant"], 3)
                self.block_of_houses(lot.rect, tall, (5, 7), 12, setback=0.6)
            elif lot.use == "shops":
                self.block_of_houses(lot.rect, shops, (3, 4), 9, neon=0.8)
            elif lot.use == "mixed":
                self.block_of_houses(lot.rect, shops + ["old"], (2, 4), 9, neon=0.35)
            elif lot.use == "green":
                self.fill(x0 + 2, y0 + 2, x1 - 2, y1 - 2, "lawn", ("pave",))
            elif lot.use == "homes":
                self.build_homes(lot)
            else:
                getattr(self, "build_" + lot.use)(lot)

    def build_homes(self, lot):
        if lot.inner[1] >= 15:
            self.build_gardens(lot.rect)
            return
        x0, y0, x1, y1 = lot.rect  # too shallow for two rows
        self.fill(x0 + 2, y0 + 2, x1 - 2, y1 - 2, "lawn", ("pave",))
        x = x0 + 3
        while x + 3 <= x1 - 3:
            w, d = min(self.rng.randint(4, 6), x1 - 3 - x + 1), min(self.rng.randint(3, 5), lot.inner[1] - 4)
            self.raise_building(x, y0 + 4, x + w - 1, y0 + 3 + d, self.rng.choice((2, 2, 3)),
                                self.rng.choice(("tan", "old", "chapel", "plaster")))
            self.fill(x + w // 2, y0 + 2, x + w // 2, y0 + 3, "pave", ("lawn",))
            x += w + 3
        self.scatter_trees(x0 + 3, y0 + 3, x1 - 3, y1 - 3, 4)

    def build_civic(self, lot):
        """A public building over a square with a pool."""
        x0, y0, x1, y1 = lot.rect
        w, d = lot.inner
        deep = max(4, min(7, d // 3))
        a, b = x0 + 3, x1 - 3
        self.raise_building(a, y0 + 2, b, y0 + 1 + deep, 4, self.rng.choice(("gothic", "arches")))
        mid = (x0 + x1) // 2
        for x in range(mid - 2, mid + 4):
            for y in range(y0 + 3, y0 + 1 + deep):
                self.height[x, y] = 6
        top, bottom = y0 + deep + 5, y1 - 4
        if bottom - top >= 1:
            self.fill(mid - 3, top, mid + 4, bottom, "pool")
        for x in (x0 + 3, x1 - 6):
            self.fill(x, y0 + deep + 4, x + 3, y1 - 3, "lawn")
            for y in range(y0 + deep + 5, y1 - 4, 3):
                self.plant(x + 1, y)

    def build_park(self, lot):
        x0, y0, x1, y1 = lot.rect
        self.fill(x0 + 2, y0 + 2, x1 - 2, y1 - 2, "lawn", ("pave",))
        cx, cy = (x0 + x1) // 2, (y0 + y1) // 2
        self.fill(x0, cy, x1, cy + 1, "pave", ("lawn",))
        self.fill(cx, y0, cx + 1, y1, "pave", ("lawn",))
        w, d = lot.inner
        ry = min(6.5, d / 2 - 4.5)
        rx = min(ry * 1.5, w / 2 - 4.5)
        if min(rx, ry) >= 2:
            for x in range(x0 + 3, x1 - 2):
                for y in range(y0 + 3, y1 - 2):
                    dx, dy = x - cx - 0.5, y - cy - 0.5
                    if math.hypot(dx / rx, dy / ry) < 1:
                        self.kind[x][y] = "pool"
                    elif math.hypot(dx / (rx + 2.3), dy / (ry + 2.3)) < 1:
                        self.kind[x][y] = "pave"
        self.scatter_trees(x0 + 3, y0 + 3, x1 - 3, y1 - 3, w * d // 24)

    def build_carpark(self, lot):
        x0, y0, x1, y1 = lot.rect
        a = x0
        if lot.inner[0] >= 26:  # a parade of shops beside it
            a = x0 + lot.inner[0] // 2
            self.block_of_houses((x0, y0, a, y1), ["plant", "cream"], (3, 4), 12, neon=1.0)
            a += 1
        self.fill(a + 2, y0 + 2, x1 - 2, y1 - 2, "tarmac")
        way = (a + x1) // 2
        self.fill(way - 1, y1 - 1, way + 1, y1, "tarmac")  # out to the street in the south
        self.no_lamps |= {(x, y) for x in range(way - 2, way + 3) for y in (y1 - 1, y1)}
        places = [(a + 4 + n * 2.2, y + 0.5, 0 if row % 2 else 180) for row, y in enumerate(range(y0 + 4, y1 - 4, 5))
                  for n in range(int((x1 - a - 6) / 2.2))]
        for place in sorted(self.rng.sample(places, min(len(places), 14))):
            self.cars.append((*place, *self.pick_car()))

    def build_docks(self, lot):
        """A yard of sheds, containers and crates."""
        x0, y0, x1, y1 = lot.rect
        w, d = lot.inner
        self.fill(x0 + 2, y0 + 2, x1 - 2, y1 - 2, "dirt", ("pave",))
        deep = min(8, max(5, w // 3))
        y = y0 + 4
        while y + 6 <= y1 - 3:
            self.raise_building(x0 + 4, y, x0 + 3 + deep, y + 5, 3, "shed")
            y += 9
        if sum(c[3:] in TRUCKS for c in self.cars) < 8:
            self.cars.append((x0 + 6.5 + deep, y0 + 7.5, 0, *self.rng.choice(TRUCKS)))
        for x in range(x0 + deep + 9, x1 - 4, 5):
            for y in range(y0 + 4, y1 - 4, 4):
                if self.rng.random() < 0.8:
                    self.raise_building(x, y, x + 2, y + 1, self.rng.choice((2, 2, 3)), self.rng.choice(((2, 3), (5, 1), (2, 1))))
        for _ in range(w * d // 26):
            x, y = self.rng.randint(x0 + 3, x1 - 3), self.rng.randint(y0 + 3, y1 - 3)
            by_truck = abs(x - x0 - 6 - deep) < 3 and abs(y - y0 - 7) < 4
            if not by_truck and all(self.k(x + i, y + j) == "dirt" for i in (-1, 0, 1) for j in (-1, 0, 1)):
                self.raise_building(x, y, x, y, 2, (self.rng.choice((249, 251, 252)), 249))

    def build_piers(self):
        """Piers on the coast beside the docks."""
        self.stage("piers")
        steps = ((-1, 0), (1, 0), (0, -1), (0, 1))
        for lot in self.lots:
            if lot.use != "docks":
                continue
            x0, y0, x1, y1 = lot.rect
            for dx, dy in steps:
                along = range(y0 + 3, y1 - 4, 9) if dx else range(x0 + 3, x1 - 4, 9)
                for c in along:
                    start = {(-1, 0): x0, (1, 0): x1, (0, -1): y0, (0, 1): y1}[dx, dy]
                    line = [(start + dx * n, c) if dx else (c, start + dy * n) for n in range(1, 40)]
                    side = [[(x, y + s) if dx else (x + s, y) for s in (0, 1, 2)] for x, y in line]
                    kinds = [{self.k(*p) for p in row} for row in side]
                    shore = next((n for n, k in enumerate(kinds) if k == {"water"}), None)
                    if shore is None or not kinds[shore - 1] <= {"lawn", "water"} or self.rng.random() < 0.25:
                        continue
                    length = self.rng.randint(8, 13)
                    if len(kinds) < shore + length + 5 or any(k != {"water"} for k in kinds[shore:shore + length + 5]):
                        continue
                    if any(not 6 <= v < SIZE - 6 for row in side[:shore + length] for p in row for v in p):
                        continue
                    first = next(n for n, k in enumerate(kinds) if k & {"lawn"})
                    for row in side[first:shore + length]:
                        for x, y in row:
                            if self.k(x, y) in ("lawn", "water"):
                                if self.k(x, y) == "lawn":
                                    self.spans.discard((x, y))
                                self.kind[x][y] = "planks"

    def pave_table(self, x, y):
        return self.paving.get((x, y), "pave_pale")

    # -- what stands about -----------------------------------------------------------------------------------------

    def plant_coast(self):
        self.stage("trees")
        coast = sum(row.count("lawn") for row in self.kind)
        self.scatter_trees(6, 6, SIZE - 7, SIZE - 7, min(260, coast // 38), 4)
        for lot in self.lots:
            if lot.use == "green":
                self.scatter_trees(*lot.rect, 4)

    def place_things(self, m):
        """The start, the respawn places and the pickups go where the finished map has open pavement."""
        self.stage("things")
        steps = ((-1, 0), (1, 0), (0, -1), (0, 1))
        free = []
        for x in range(4, SIZE - 4):
            for y in range(4, SIZE - 4):
                if self.kind[x][y] == "pave" and (x, y) not in self.spans and check_map.open_ground(m, x + 0.5, y + 0.5) is None:
                    free.append((x, y))
        open_cells = {c for c in free if not any((*c, z) in self.extra for z in range(2, 8))}
        kerb = [c for c in free if c in open_cells and any(self.k(c[0] + dx, c[1] + dy) == "road" for dx, dy in steps)]

        def room(c, w, h):
            return all((c[0] + i, c[1] + j) in open_cells for i in range(w) for j in range(h))
        self.rng.shuffle(kerb)
        busy = [l for l in self.lots if l.use in ("shops", "downtown", "civic")] or self.lots
        home = min((l.middle for l in busy), key=lambda p: math.dist(p, self.centre))
        # room for the start and for a car beside it, along the kerb
        spots = [(c, d) for c in sorted(kerb, key=lambda c: (round(math.dist(c, home) / 6), c)) for d in ((1, 0), (0, 1))
                 if all((c[0] + d[0] * n, c[1] + d[1] * n) in open_cells for n in range(8))
                 and self.k(c[0] - d[1], c[1] - d[0]) == "road"]
        c, d = spots[0]
        self.start = (c[0] + 0.5, c[1] + 0.5)
        self.cars.append((c[0] + d[0] * 5 + 0.5, c[1] + d[1] * 5 + 0.5, 90 if d[0] else 0, *self.pick_car()))
        taken = [self.start]
        parts = len(self.plan.islands())
        number = 0
        for island in range(parts):
            rects = [l.rect for l in self.lots if l.island == island]
            here = [c for c in kerb if any(r[0] <= c[0] <= r[2] and r[1] <= c[1] <= r[3] for r in rects)]
            for kind, name in ((16, "restart_game%d"), (20, "arrest%d")):
                spot = next(((c, w, h) for c in here for w, h in ((4, 2), (2, 4))
                             if room(c, w, h) and all(math.dist(c, t) > 14 for t in taken)), None)
                if spot:
                    (x, y), w, h = spot
                    self.zones.append((kind, x, y, w, h, name % (number + 1)))
                    taken.append((x, y))
            number += 1
        most = {"small": 9, "medium": 16, "large": 26}[self.settings.size]
        found = 0
        for c in kerb:
            if found < most and all(math.dist(c, t) > 13 for t in taken):
                self.pickups.append((c[0] + 0.5, c[1] + 0.5, PICKUPS[found % len(PICKUPS)]))
                taken.append(c)
                found += 1

    def name_areas(self):
        """One name for the lots of a kind on an island; the zone reaches to the middle of the streets around the lot."""
        self.stage("names")
        names = self.rng.sample(AREA_NAMES, len(AREA_NAMES))
        given = {}
        group = {"civic": "downtown", "carpark": "shops", "green": "homes", "mixed": "homes"}
        for lot in self.lots:
            key = (lot.island, group.get(lot.use, lot.use))
            name = given.setdefault(key, names[len(given) % len(names)])
            x0, y0, x1, y1 = lot.rect
            self.zones.append((1, x0 - 2, y0 - 2, x1 - x0 + 5, y1 - y0 + 5, name))
        self.zones.append((1, 0, 0, 255, 255, "m42"))

    def spots(self):
        """Viewpoints for a tour of the level: name -> (x, y, yaw, pitch, distance[, z]); yaw 0 looks south."""
        out = {"start": (*self.start, 2.6, -0.2, 5.0)}
        for lot in self.lots:
            if lot.use not in out:
                x, y = lot.middle[0], lot.rect[3] + 0.5
                out[lot.use] = (x, y, 3.14159, -0.25, 7.0)
        for n, s in enumerate(sorted(self.plan.bridges)[:3]):
            a, b = self.plan.ends(s)
            x = (self.plan.xs[a[0]] + self.plan.xs[b[0]] + self.plan.wv[b[0]]) / 2
            y = (self.plan.ys[a[1]] + self.plan.ys[b[1]] + self.plan.wh[b[1]]) / 2
            out["bridge%d" % (n + 1)] = (x, y, 2.6, -0.3, 8.0)
        for n, (x0, ys) in enumerate(self.flyovers):
            out["flyover%d" % (n + 1)] = (x0 + 9.5, (ys[1] + ys[2]) / 2, -1.9, -0.12, 9.0)
        return out

    def build(self):
        self.build_land()
        self.build_streets()
        self.cut_lots()
        self.zone_lots()
        self.build_lots()
        self.build_piers()
        self.plant_coast()
        self.build_gantries()
        self.build_lamps()
        m = MapFile()
        self.stage("ground")
        self.emit(m)
        self.place_things(m)
        self.light_zones()
        self.name_areas()
        for zone in self.zones:
            m.add_zone(*zone)
        for tag, data in self.source.extra:
            if tag == b"ANIM":
                m.add_extra(tag, data)
        m.add_extra(b"LGHT", self.light_chunk())
        m.add_extra(b"RGEN", self.graph().pack())
        return m

    def summary(self):
        uses = {}
        for lot in self.lots:
            uses[lot.use] = uses.get(lot.use, 0) + 1
        return {"islands": len(self.plan.islands()), "bridges": len(self.plan.bridges), "river": self.plan.river is not None,
                "flyovers": len(self.flyovers), "character": self.character, "junctions": len(self.junctions),
                "signals": sum(j["lights"] for j in self.junctions), "buildings": len(self.buildings),
                "lamps": len(self.lamps), "cars": len(self.cars), "pickups": len(self.pickups), "lots": uses}


@dataclasses.dataclass
class Result:
    map: MapFile
    script: str  # the mission script's source (.mis)
    faults: list
    summary: dict
    spots: dict
    preview: bytes  # 256 x 256 RGB, a plan of the level seen from above


COLOURS = {"water": (38, 74, 104), "canal": (48, 92, 124), "pool": (70, 130, 165), "road": (66, 68, 74), "ramp": (120, 104, 70),
           "tarmac": (84, 86, 92), "pave": (150, 146, 136), "lawn": (84, 122, 62), "median": (84, 122, 62),
           "planks": (140, 106, 70), "dirt": (136, 116, 84)}


def preview(level):
    trees = {(x, y) for x, y, z in level.extra if z == 2 and level.kind[x][y] == "lawn"}
    out = bytearray()
    for y in range(SIZE):
        for x in range(SIZE):
            if (x, y) in level.height:
                tone = 92 + 21 * level.height[x, y]
                style = level.buildings[level.building[x, y]]
                tint = (0, 0, 0) if style in ("arches", "slate", "cream", "plant") else (20, -8, -28)
                out += bytes(max(0, min(255, tone + t)) for t in tint)
            else:
                out += bytes((48, 86, 42) if (x, y) in trees else COLOURS[level.kind[x][y]])
    for x, y in ((int(level.start[0]) + i, int(level.start[1]) + j) for i in (-1, 0, 1) for j in (-1, 0, 1)):
        out[(y * SIZE + x) * 3:(y * SIZE + x) * 3 + 3] = bytes((255, 60, 60))
    return bytes(out)


def generate(settings, source):
    """`source` is bil.gmp as a MapFile: the trees and the tile animations come from it."""
    level = Level(source, settings)
    m = level.build()
    script = level.script("generated level, seed %s" % settings.seed.encode("ascii", "replace").decode(), level.start)
    return Result(m, script, check_map.check(m, script), level.summary(), level.spots(), preview(level))


__all__ = ["CHOICES", "Result", "STYLE", "Settings", "VERSION", "compile_script", "generate"]
