#!/usr/bin/env python3
"""Builds the reG2-3D test map: one synthetic level holding every map element the 3D layer draws from the .gmp.

Areas (all coordinates are map cells; `SPOTS` are the teleport points `run_testmap.py` drives):

  tile lids       (8..39, 8..39)      every tile 1..1023 as a flat lid (the ground of the cell at level 1)
  wall gallery    (8..71, 48..63)     every tile 1..1023 as a wall face, a plinth per 4 faces
  flip/rotation   (8..71, 64..71)     tiles 1..63 with all 8 flip/rotation word codes (bits 13-15)
  shape gallery   (88..129, 8..16)    one donor column per slope code 1..61 and 63 from bil/wil/ste
  water pool      (160..183, 8..31)   water at level 0, a quay ring at level 1 with wall faces to the pool
  tower           (200..215, 8..39)   a 3x3 tower of six levels with side walls
  car lot         (88..127, 64..95)   pavement, the script's PARKED_CARs for every model 0..82
  spawn plaza     (112..143, 112..143) roads around the player spawn, weapon generators, restart/arrest zones

Usage:
    python3 tools/testmap/make_testmap.py --out /tmp/reg2_testmap_build [--data <game folder>]

Writes testmap.gmp, testmap.mis and testmap.scr. The donor columns (shapes, tile animation) need the game data
(bil.gmp/wil.gmp/ste.gmp); `--data` or `$GTA2_DIR`/`$RECOMPLAUNCHER_DATA` or the per-user reG2 folder finds it.
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _gamedata  # noqa: E402
import _toolpaths  # noqa: E402,F401
import gmpfile  # noqa: E402  (tools/editor3d)
from gmpfile import FIELD, PAVEMENT, ROAD, MapFile, pack_block  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
MIS2SCR = os.path.join(os.path.dirname(HERE), "..", "port", "net", "scripts", "mis2scr.py")

GROUND_TILE = 218  # grass/dirt floor (tile_spec::grass_dirt_floor in bil.sty)
ROAD_TILE = 757
PAVE_TILE = 259
WATER_TILE = 608
QUAY_WALL_TILE = 106

LID_AREA = (8, 8)  # tile i+1 (i = 0..1022) at LID_AREA + (i % 32, i // 32)
WALL_AREA = (8, 48)  # plinth k at WALL_AREA + (2 * (k % 32), 2 * (k // 32))
ROT_AREA = (8, 64)
SHAPE_AREA = (88, 8)
WATER_AREA = (160, 8)
TOWER_AREA = (200, 8)
LOT_AREA = (88, 64)
PLAZA_AREA = (112, 112)
PLAZA_SIZE = 32

# Camera yaw 0 looks south (+y, port/3D/frame3d.cpp CameraForward), pi north, pi/2 east, -pi/2 west.
NORTH = 3.14159
SPOTS = {
    # name: (x, y, yaw, pitch, dist)
    "spawn": (128.5, 128.5, 0.0, -0.30, 6.0),
    "tiles": (24.5, 24.5, 0.0, -0.60, 12.0),
    "walls": (39.5, 44.5, 0.0, -0.35, 12.0),
    "rotations": (39.5, 63.5, 0.0, -0.35, 10.0),
    "shapes": (108.5, 15.5, NORTH, -0.25, 6.0),
    "water": (172.5, 9.5, 0.0, -0.35, 12.0),
    "tower": (203.5, 15.5, NORTH, -0.05, 14.0),
    "cars": (108.5, 91.5, NORTH, -0.30, 6.0),
}


def flat(tile, ground=FIELD):
    return (0, 0, 0, 0, tile, 0, ground)


def wall_word(tile, rotation=0):
    return tile | gmpfile.WALL | gmpfile.BULLET_WALL | rotation


def build_lid_gallery(m):
    x0, y0 = LID_AREA
    for i in range(1023):
        m.set_column(x0 + i % 32, y0 + i // 32, 1, [flat(i + 1)])


def build_wall_gallery(m, x0, y0, faces):
    """`faces`: list of (tile, rotation) terms; four per plinth, plinths on every second cell."""
    for k in range(0, len(faces), 4):
        x = x0 + 2 * ((k // 4) % 32)
        y = y0 + 2 * ((k // 4) // 32)
        m.set_block(x, y, 1, flat(GROUND_TILE))
        left, right, top, bottom = [wall_word(t, r) for t, r in faces[k:k + 4]]
        m.set_block(x, y, 2, (left, right, top, bottom, 1, 0, FIELD))


def build_rotation_gallery(m):
    faces = []
    for rotation in range(8):
        for tile in range(1, 64):
            faces.append((tile, rotation << 13))
    build_wall_gallery(m, ROT_AREA[0], ROT_AREA[1], faces)


def find_shape_donors(data_dir):
    """One donor column for each slope code: the highest solid block of the column carries that code."""
    donors = {}
    for name in ("bil.gmp", "wil.gmp", "ste.gmp"):
        path = os.path.join(data_dir, name)
        if not os.path.isfile(path):
            continue
        m = MapFile.read(path)
        for (x, y), (offset, cell) in m.columns.items():
            code = None
            for block in reversed(cell):
                if block[4] != 0 or (block[6] & 3) != 0:
                    code = block[6] >> 2
                    break
            if code is None or code in donors or code == 0:
                continue
            donors[code] = (offset, cell)
        if len(donors) >= 62:
            break
    return donors


def build_shape_gallery(m, donors):
    codes = [c for c in range(1, 64) if c != 62]
    x0, y0 = SHAPE_AREA
    for i, code in enumerate(codes):
        if code not in donors:
            continue
        x = x0 + 2 * (i % 21)
        y = y0 + 2 * (i // 21)
        offset, cell = donors[code]
        blocks = [flat(GROUND_TILE) for _ in range(max(0, offset - 1))] + list(cell)
        start = 1 if offset > 1 else offset
        m.set_column(x, y, start, blocks)


def build_water_pool(m):
    x0, y0 = WATER_AREA
    size = 24
    inner0, inner1 = 2, size - 2
    for y in range(size):
        for x in range(size):
            cx, cy = x0 + x, y0 + y
            inside = inner0 <= x < inner1 and inner0 <= y < inner1
            if inside:
                m.set_column(cx, cy, 0, [flat(WATER_TILE)])
                continue
            left = x == inner0 - 1 and inner0 <= y < inner1
            right = x == inner1 and inner0 <= y < inner1
            top = y == inner0 - 1 and inner0 <= x < inner1
            bottom = y == inner1 and inner0 <= x < inner1
            if not (left or right or top or bottom):
                m.set_column(cx, cy, 1, [flat(GROUND_TILE)])
                continue
            word = wall_word(QUAY_WALL_TILE)
            m.set_column(cx, cy, 1, [(word if left else 0, word if right else 0, word if top else 0,
                                      word if bottom else 0, GROUND_TILE, 0, FIELD)])


def build_tower(m):
    x0, y0 = TOWER_AREA
    word = wall_word(QUAY_WALL_TILE)
    for y in range(y0 + 2, y0 + 5):
        for x in range(x0 + 2, x0 + 5):
            blocks = []
            for z in range(1, 7):
                edge = x in (x0 + 2, x0 + 4) or y in (y0 + 2, y0 + 4)
                side = word if edge else 0
                lid = GROUND_TILE if z == 6 else 0
                blocks.append((side, side, side, side, lid, 0, FIELD))
            m.set_column(x, y, 1, blocks)


def build_plaza(m):
    x0, y0 = PLAZA_AREA
    for y in range(PLAZA_SIZE):
        for x in range(PLAZA_SIZE):
            edge = x in (0, PLAZA_SIZE - 1) or y in (0, PLAZA_SIZE - 1)
            m.set_column(x0 + x, y0 + y, 1, [flat(PAVE_TILE if edge else ROAD_TILE,
                                                  PAVEMENT if edge else ROAD)])


def build_car_lot(m):
    x0, y0 = LOT_AREA
    for y in range(32):
        for x in range(40):
            m.set_column(x0 + x, y0 + y, 1, [flat(PAVE_TILE, PAVEMENT)])


def build_base(m):
    for y in range(gmpfile.SIZE):
        for x in range(gmpfile.SIZE):
            m.set_column(x, y, 1, [flat(GROUND_TILE)])


def build_zones(m):
    # gmp_zone_type (Source/map_0x370.hpp): 14 gang, 16 restart, 20 arrest restart.
    m.add_zone(16, 122, 122, 4, 4, "restart_game1")
    m.add_zone(20, 114, 114, 3, 3, "arrest1")
    m.add_zone(14, 136, 136, 8, 8, "gang1")


# The models a PARKED_CAR can hold: the 83 car specs' models (9, 15, 20, 43 are not car models and crash the
# game) without the four trains (6, 59, 60, 61: train_model enum, they need a railway line and a station zone).
CAR_MODELS = [m for m in range(87) if m not in (6, 9, 15, 20, 43, 59, 60, 61)]


def build_script():
    x0, y0 = PLAZA_AREA
    lines = [
        "// reG2-3D test map script (tools/testmap/make_testmap.py)",
        "PLAYER_PED p1 = (128.5, 128.5, 255.0) 0 0",
        "",
        "// every parked car model in the car lot, rows of 12, every 3 x 3 cells",
    ]
    lx, ly = LOT_AREA
    for i, model in enumerate(CAR_MODELS):
        x = lx + 2.5 + 3.0 * (i % 12)
        y = ly + 4.5 + 3.0 * (i // 12)
        lines.append("PARKED_CAR car_%02d = (%.1f, %.1f) 0 %d -1" % (model, x, y, model))
    lines += ["", "// weapon and power-up generators around the plaza"]
    pickups = [("pistol", 0), ("machine_gun", 1), ("molotov", 4), ("shotgun", 6), ("flamethrower", 8),
               ("health", 30), ("armour", 31), ("get_out_of_jail", 32), ("invulnerability", 34),
               ("invisibility", 39), ("secret_token", 66)]
    for i, (name, pickup) in enumerate(pickups):
        gx = x0 + 3.0 + 2.0 * i
        gy = y0 + 3.0
        lines.append("GENERATOR %s = (%.1f, %.1f) 0 COLLECT_%02d 1000 3000 10" % (name, gx, gy, pickup))
    lines += ["", "LEVELSTART"]
    for name, _ in pickups:
        lines.append("SWITCH_GENERATOR (%s, ON)" % name)
    lines += ["LEVELEND", ""]
    return "\n".join(lines)


def compile_script(text):
    sys.path.insert(0, os.path.dirname(os.path.abspath(MIS2SCR)))
    import mis2scr  # noqa: E402
    return mis2scr.compile_mis(text)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", required=True, help="folder for testmap.gmp/.mis/.scr")
    parser.add_argument("--data", default=None, help="game folder (default: $GTA2_DIR, $RECOMPLAUNCHER_DATA or the per-user reG2 folder)")
    args = parser.parse_args(argv)
    data_dir = os.path.join(_gamedata.game_dir(args.data), "data")
    if not os.path.isdir(data_dir):
        parser.error("game data folder not found: %s" % data_dir)
    os.makedirs(args.out, exist_ok=True)

    m = MapFile()
    build_base(m)
    build_lid_gallery(m)
    wall_faces = [(t, 0) for t in range(1, 1024)]
    build_wall_gallery(m, WALL_AREA[0], WALL_AREA[1], wall_faces + [(1, 0)] * (-len(wall_faces) % 4))
    build_rotation_gallery(m)
    donors = find_shape_donors(data_dir)
    build_shape_gallery(m, donors)
    build_water_pool(m)
    build_tower(m)
    build_plaza(m)
    build_car_lot(m)
    build_zones(m)

    bil = MapFile.read(os.path.join(data_dir, "bil.gmp"))
    for tag, data in bil.extra:
        if tag == b"ANIM":
            m.add_extra(tag, data)

    m.write(os.path.join(args.out, "testmap.gmp"))
    mis = build_script()
    open(os.path.join(args.out, "testmap.mis"), "w", encoding="ascii").write(mis)
    open(os.path.join(args.out, "testmap.scr"), "wb").write(compile_script(mis))
    print("wrote testmap.mis and testmap.scr (%d parked cars, %d shape donors)" % (len(CAR_MODELS), len(donors)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
