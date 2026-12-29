#!/usr/bin/env python3
"""Builds the reG2-3D test city: a playable island town with traffic, unlike the element gallery of make_testmap.py.

What is on the island (map cells; the street plan is `V_ROADS` / `H_ROADS`, the districts are in `build_districts`):

  streets     a ring road, a boulevard with a grass median, two- and four-lane streets; arrows for the traffic,
              traffic lights, zebra crossings, stop lines, and the junction graph (RGEN) the police and the GPS use
  flyover     (156..159, 109..150): two storeys of ramps and a deck over the street at y = 128
  canal       (138..143, 44..211): cuts the island in two, a bridge under every street that crosses it
  downtown    the north: towers of four to six storeys, some with a setback; a civic square with a pool
  shops       the middle: brick houses of two to four storeys with neon signs
  park        (60..115, 132..173): lawns, paths, a pond, trees
  houses      the south-west and the east: small houses in gardens
  docks       the south-east: sheds, containers, crates, piers

    python3 tools/testmap/make_testcity.py --out /tmp/reg2_testcity_build [--data <game folder>] [--seed 7]

Writes testmap.gmp, testmap.mis and testmap.scr (the names run_testmap.py installs) and checks them (check_map.py). Uses
bil.sty. The same seed gives the same files.
"""
import argparse
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _gamedata  # noqa: E402
import _toolpaths  # noqa: E402,F401
import check_map  # noqa: E402
from gmpfile import SIZE, MapFile  # noqa: E402  (tools/editor3d)
from make_testmap import compile_script  # noqa: E402
from townkit import Town  # noqa: E402

# (first cell, width, start, end): a road runs up to and including the far side of the road it ends at.
V_ROADS = [(56, 4, 56, 199), (84, 2, 56, 131), (84, 2, 174, 199), (116, 7, 56, 199), (156, 4, 56, 199), (196, 4, 56, 199)]
H_ROADS = [(56, 4, 56, 199), (80, 2, 56, 199), (104, 4, 56, 199), (128, 4, 56, 199), (152, 2, 116, 199),
           (174, 2, 56, 159), (196, 4, 56, 199)]

FLYOVERS = [(156, (109, 125, 135, 151))]
CANAL = (138, 143)
LAND = (44, 211)
LOTS_X = [(60, 83), (86, 115), (123, 137), (144, 155), (160, 195)]
LOTS_Y = [(60, 79), (82, 103), (108, 127), (132, 151), (154, 173), (176, 195)]
START = (114.5, 126.5)

SPOTS = {
    # name: (x, y, yaw, pitch, dist[, z]); yaw 0 looks south, pi/2 east, pi north
    "spawn": (114.5, 126.5, 2.6, -0.20, 5.0),
    "boulevard": (119.5, 150.5, 3.14159, -0.12, 5.0),
    "downtown": (114.5, 102.5, 2.5, 0.02, 5.0),
    "civic": (101.5, 78.5, 3.14159, -0.20, 6.0),
    "shops": (85.5, 107.5, 0.5, -0.10, 5.0),
    "park": (88.5, 171.5, 2.9, -0.22, 7.0),
    "canal": (137.5, 126.5, 3.4, -0.25, 6.0),
    "crossing": (120.5, 135.5, 3.14159, -0.05, 4.0),
    "lamps": (149.5, 175.5, 1.5708, -0.10, 4.0),
    "flyover": (165.5, 131.5, -1.9, -0.12, 9.0),
    "deck": (158.5, 131.5, 3.14159, -0.18, 6.0, 4.0),
    "houses": (74.5, 175.5, 0.3, -0.25, 6.0),
    "docks": (175.5, 169.5, 0.5, -0.20, 6.0),
}

PICKUPS = [(113.5, 109.5, 0), (87.5, 126.5, 1), (88.5, 78.5, 30), (113.5, 78.5, 31), (61.5, 152.5, 4), (114.5, 153.5, 6),
           (161.5, 155.5, 8), (194.5, 194.5, 1), (220.5, 173.5, 6), (161.5, 133.5, 30), (61.5, 194.5, 32),
           (194.5, 61.5, 31), (145.5, 176.5, 34)]


class City(Town):
    v_roads, h_roads, flyovers = V_ROADS, H_ROADS, FLYOVERS

    def build_land(self):
        lo, hi = LAND
        for x in range(SIZE):
            for y in range(SIZE):
                wave = 1.6 * math.sin(x * 0.21 + y * 0.13) + 1.1 * math.sin(y * 0.33 - x * 0.08)
                cx, cy = min(max(x, 58), 197), min(max(y, 58), 197)
                corner = cx != x and cy != y
                far = math.hypot(x - cx, y - cy) if corner else max(abs(x - cx), abs(y - cy))
                if lo <= x <= hi and lo <= y <= hi and far <= 12.5 + wave * 0.9:
                    self.kind[x][y] = "lawn"
        self.fill(CANAL[0], 0, CANAL[1], SIZE - 1, "canal", ("lawn",))

    def build_streets(self):
        flat_h = self.lay_roads()
        self.lay_flyovers(flat_h)
        self.pave_streets(("lawn", "canal"))
        self.spans |= {(x, y) for x in range(CANAL[0], CANAL[1] + 1) for y in range(SIZE)}
        self.paint_markings()

    def lot(self, i, j, i2=None, j2=None):
        return LOTS_X[i][0], LOTS_Y[j][0], LOTS_X[i2 if i2 is not None else i][1], LOTS_Y[j2 if j2 is not None else j][1]

    def build_districts(self):
        for i in range(5):
            for j in range(6):
                self.fill(*self.lot(i, j), "pave", ("lawn",))
        tall = ["arches", "slate", "cream", "plant"]
        shops = ["gothic", "brick", "tan", "plaster"]
        for i, j in ((0, 0), (0, 1), (1, 1), (2, 0), (2, 1), (3, 0), (3, 1)):
            self.block_of_houses(self.lot(i, j), tall, (5, 7), 12, setback=0.6)
        for i, j in ((0, 2), (1, 2), (2, 2), (4, 0)):
            self.block_of_houses(self.lot(i, j), shops, (3, 4), 9, neon=0.8)
        for i, j in ((3, 2), (2, 3), (3, 3), (2, 4), (3, 4), (2, 5), (3, 5)):
            self.block_of_houses(self.lot(i, j), shops + ["old"], (2, 4), 9, neon=0.4)
        self.build_civic(self.lot(1, 0))
        self.build_park(self.lot(0, 3, 1, 4))
        for i, j in ((0, 5), (1, 5), (4, 1), (4, 2)):
            self.build_gardens(self.lot(i, j))
        self.build_car_park(self.lot(4, 3))
        self.build_docks(self.lot(4, 4, 4, 5))
        for x0, y0, x1, y1 in ((44, 58, 53, 197), (202, 58, 211, 150), (58, 44, 197, 53), (58, 202, 197, 211)):
            self.scatter_trees(x0, y0, x1, y1, (x1 - x0 + y1 - y0) // 7, 4)
        self.build_gantries()
        self.build_lamps()

    def build_civic(self, lot):
        x0, y0, x1, y1 = lot
        self.raise_building(x0 + 4, y0 + 2, x1 - 4, y0 + 7, 4, "gothic")
        mid = (x0 + x1) // 2
        for x in range(mid - 3, mid + 5):
            for y in range(y0 + 3, y0 + 7):
                self.height[x, y] = 6
        self.fill(mid - 3, y1 - 8, mid + 4, y1 - 5, "pool")
        for x in (x0 + 3, x1 - 6):
            self.fill(x, y1 - 8, x + 3, y1 - 3, "lawn")
            self.plant(x + 1, y1 - 7)
            self.plant(x + 1, y1 - 5)
        self.zones.append((16, x0 + 2, y1 - 1, 4, 2, "restart_game1"))
        self.zones.append((20, x1 - 6, y1 - 1, 4, 2, "arrest1"))

    def build_park(self, lot):
        x0, y0, x1, y1 = lot
        self.fill(x0 + 2, y0 + 2, x1 - 2, y1 - 2, "lawn")
        cx, cy = (x0 + x1) // 2, (y0 + y1) // 2
        self.fill(x0, cy, x1, cy + 1, "pave")
        self.fill(cx, y0, cx + 1, y1, "pave")
        for x in range(x0, x1 + 1):
            for y in range(y0, y1 + 1):
                r = math.hypot((x - cx - 0.5) / 1.35, y - cy - 0.5)
                if r < 6.3:
                    self.kind[x][y] = "pool"
                elif r < 8.6:
                    self.kind[x][y] = "pave"
        self.fill(x0 + 8, y0 + 8, x0 + 9, cy, "pave")
        self.fill(x0 + 8, y0 + 8, cx, y0 + 9, "pave")
        self.fill(cx, y1 - 9, x1 - 8, y1 - 8, "pave")
        self.fill(x1 - 9, cy, x1 - 8, y1 - 8, "pave")
        self.raise_building(x1 - 12, y0 + 5, x1 - 6, y0 + 9, 2, "chapel")
        self.fill(x1 - 10, y0, x1 - 8, y0 + 4, "pave")
        self.scatter_trees(x0 + 3, y0 + 3, x1 - 3, y1 - 3, 46)

    def build_car_park(self, lot):
        x0, y0, x1, y1 = lot
        self.block_of_houses((x0, y0, x0 + 16, y1), ["plant", "cream"], (3, 4), 14, neon=1.0)
        self.fill(x0 + 18, y0 + 2, x1 - 2, y1 - 2, "tarmac")
        self.fill(x1 - 8, y1 - 1, x1 - 5, y1, "tarmac")  # the way out to the street in the south
        models = [m for m in (0, 2, 4, 5, 10, 12, 14, 18, 19, 24, 27, 30, 33, 38, 41, 44, 48, 52, 57, 63, 66, 70, 74, 78)]
        for row, y in enumerate((y0 + 4, y0 + 9, y0 + 14)):
            for n in range(6):
                self.cars.append((x0 + 20 + n * 2.2, y + 0.5, 0 if row % 2 else 180, models[(row * 6 + n) % len(models)]))

    def build_docks(self, lot):
        x0, y0, x1, y1 = lot
        self.fill(x0 + 2, y0 + 2, x1 - 2, y1 - 2, "dirt")
        for y in (y0 + 5, y0 + 17, y0 + 29):
            self.raise_building(x0 + 4, y, x0 + 13, y + 6, 3, "shed")
        for col in range(3):
            for row in range(8):
                x, y = x0 + 18 + col * 5, y0 + 4 + row * 4
                if self.rng.random() < 0.8:
                    high = self.rng.choice((2, 2, 3))
                    self.raise_building(x, y, x + 2, y + 1, high, self.rng.choice(((2, 3), (5, 1), (2, 1))))
        for _ in range(16):
            x, y = self.rng.randint(x0 + 3, x1 - 3), self.rng.randint(y0 + 3, y1 - 3)
            if all(self.k(x + i, y + j) == "dirt" for i in (-1, 0, 1) for j in (-1, 0, 1)):
                self.raise_building(x, y, x, y, 2, (self.rng.choice((249, 251, 252)), 249))
        self.fill(202, 156, 209, 195, "dirt", ("lawn",))
        for y in (160, 172, 184):
            self.fill(202, y, 222, y + 2, "planks", ("water", "lawn", "dirt"))
        for n, model in enumerate((7, 22, 34, 46)):
            self.cars.append((x0 + 15.5, y0 + 6.5 + n * 9, 0, model))

    def pave_table(self, x, y):
        if y >= 132 and x < 116 or x >= 160 and 82 <= y < 128 or y >= 200 or x <= 55:
            return "pave_pale"
        return "pave_brown" if y >= 106 else "pave"

    def build_zones(self, m):
        self.light_zones()
        # the district names are keys of the game's text file (e.gxt)
        self.zones += [(1, 60, 132, 56, 42, "m34"),  # Sunnyside
                       (1, 160, 154, 52, 58, "m44"),  # Flotsam
                       (1, 44, 176, 72, 36, "m18"),  # The Village
                       (1, 160, 82, 52, 46, "m43"),  # Altamount
                       (1, 44, 44, 112, 62, "m22"),  # Redemption
                       (1, 44, 106, 168, 26, "m25"),  # Largo
                       (1, 0, 0, 255, 255, "m42")]  # Avalon
        for zone in self.zones:
            m.add_zone(*zone)

    def build(self):
        self.build_land()
        self.build_streets()
        self.build_districts()
        self.pickups = list(PICKUPS)
        m = MapFile()
        self.emit(m)
        self.build_zones(m)
        for tag, data in self.source.extra:
            if tag == b"ANIM":
                m.add_extra(tag, data)
        m.add_extra(b"LGHT", self.light_chunk())
        m.add_extra(b"RGEN", self.graph().pack())
        return m


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", required=True, help="folder for testmap.gmp/.mis/.scr")
    parser.add_argument("--data", default=None, help="game folder (default: $GTA2_DIR, $RECOMPLAUNCHER_DATA or the per-user reG2 folder)")
    parser.add_argument("--seed", type=int, default=7, help="another seed: other houses and trees on the same streets")
    args = parser.parse_args(argv)
    source = os.path.join(_gamedata.game_dir(args.data), "data", "bil.gmp")
    if not os.path.isfile(source):
        parser.error("game data not found: %s" % source)
    os.makedirs(args.out, exist_ok=True)
    city = City(MapFile.read(source), args.seed)
    m = city.build()
    m.write(os.path.join(args.out, "testmap.gmp"))
    mis = city.script("test city (tools/testmap/make_testcity.py)", START)
    open(os.path.join(args.out, "testmap.mis"), "w", encoding="ascii").write(mis)
    open(os.path.join(args.out, "testmap.scr"), "wb").write(compile_script(mis))
    print("test city: %d junctions (%d with lights), %d buildings, %d lamps, %d parked cars"
          % (len(city.junctions), sum(j["lights"] for j in city.junctions), len(city.buildings), len(city.lamps), len(city.cars)))
    return check_map.report(m, mis)


if __name__ == "__main__":
    sys.exit(main())
