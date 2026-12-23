#!/usr/bin/env python3
"""Cell-by-cell audit of the 3D map mesh: every block face the map paints, checked against the triangles the bake
captured.

The map data is the truth (`REG2_3D_BLOCKDUMP`: every block with its lid, four side words, arrows and slope) and so
is the finished mesh (`REG2_3D_TRIDUMP`: every triangle the bake captured, game-drawn and bake-added alike). Walking
the blocks one by one and sampling the face rectangle against the triangles on its own plane answers "is every
variant of the missing-texture problem actually closed" with numbers instead of screenshots:

  * wall      - a collision side with a tile: the top-down view draws it, so the mesh must cover it
  * deco      - a side with a tile and no collision bit on a flat block with an open neighbour (turn 612)
  * nofill    - a collision side with no tile at all (`wall|bullet_wall`, not `flat`): the bake has to dress it
  * lid       - a flat block with a lid tile: the top must be covered
  * slab      - a road plane over a passage (level > 1, `mArrows`, flat, a lid tile): the ceiling under it

Every face is sampled at nine points (the corners inset, the mid-edges and the centre); a face is covered when
every sample lies in some triangle of that plane. The report also says which tile the covering triangle carries:
the map's own, a borrowed one (a different tile) or none.

    python3 tools/audit/audit_map_cells.py --blocks /tmp/bil_blocks.csv --tris /tmp/bil_tris.csv \\
        --out /tmp/audit_cells/bil

Without --blocks/--tris the script runs the game hidden for a bake (`--game`, cwd is the game folder with its own
`gta2_registry.ini` and `skip_frontend`) and writes both dumps first.

Approximations (stated, so the numbers are read right): `tileIsObject` / foliage (pixel tests in the bake) are not
evaluated here, so a neighbour whose lid is cut-out decoration counts as solid and its hidden wall is not expected;
shaped blocks (gradients, diagonals, partial shapes) are counted separately and only their centre is sampled.
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import argparse
import csv
import subprocess
import sys
from collections import Counter, defaultdict

TILE_MASK = 0x3FF
WALL = 0x400
BULLET_WALL = 0x800
FLAT = 0x1000
WALL_BITS = WALL | BULLET_WALL
DIAGONAL_FIRST = 0xB4
PARTIAL_FIRST = 0xD4
PARTIAL_LAST = 0xF4


def slope_bits(slope):
    return slope & 0xFC


def is_flat(slope):
    sb = slope_bits(slope)
    return sb == 0 or sb == 0xFC


def shape_kind(slope):
    sb = slope_bits(slope)
    if sb == 0 or sb == 0xFC:
        return "flat"
    if sb < DIAGONAL_FIRST:
        return "ramp"
    if sb < PARTIAL_FIRST:
        return "diagonal"
    if sb <= PARTIAL_LAST:
        return "partial"
    return "slope"


# The nine sample points of a unit face: corners inset, mid-edges, centre.
SAMPLES = [(0.25, 0.25), (0.5, 0.25), (0.75, 0.25), (0.25, 0.5), (0.5, 0.5), (0.75, 0.5), (0.25, 0.75),
           (0.5, 0.75), (0.75, 0.75)]


def load_blocks(path):
    blocks = {}
    with open(path, newline="") as handle:
        for row in csv.DictReader(handle):
            key = (int(row["x"]), int(row["y"]), int(row["level"]))
            blocks[key] = {
                "lid": int(row["lid"], 16),
                "left": int(row["left"], 16),
                "right": int(row["right"], 16),
                "top": int(row["top"], 16),
                "bottom": int(row["bottom"], 16),
                "arrows": int(row["arrows"], 16),
                "slope": int(row["slope"], 16),
            }
    return blocks


class PlaneIndex:
    """Triangles bucketed by plane and unit cell, each with its 2D outline (a lookup is one dict hit)."""

    def __init__(self):
        self.buckets = defaultdict(list)  # (axis, plane, iu, iv) -> [(poly2d, tile)]
        self.slanted = 0
        self.flat_tris = 0
        self.planes = set()

    @staticmethod
    def _plane(verts):
        lo = [min(v[a] for v in verts) for a in range(3)]
        hi = [max(v[a] for v in verts) for a in range(3)]
        spans = [hi[a] - lo[a] for a in range(3)]
        axis = min(range(3), key=lambda a: spans[a])
        if spans[axis] > 0.03:
            return None
        # One decimal: a face lifted a hair off its plane (the partial-shape z-fight offset) still lands on its
        # plane, and the road slab's ceiling at z1 - 0.10 keeps its own (2.9 is not 3.0).
        plane = round((lo[axis] + hi[axis]) * 0.5, 1)
        rest = [a for a in range(3) if a != axis]
        return axis, plane, rest

    def add(self, verts, tile, _bake):
        got = self._plane(verts)
        if got is None:
            self.slanted += 1
            return
        axis, plane, rest = got
        poly = [(v[rest[0]], v[rest[1]]) for v in verts]
        us = [p[0] for p in poly]
        vs = [p[1] for p in poly]
        for iu in range(int(min(us) // 1), int(max(us) // 1) + 1):
            for iv in range(int(min(vs) // 1), int(max(vs) // 1) + 1):
                self.buckets[(axis, plane, iu, iv)].append((poly, tile))
        self.flat_tris += 1
        self.planes.add((axis, plane))

    @staticmethod
    def _inside(poly, px, py):
        (x0, y0), (x1, y1), (x2, y2) = poly
        d0 = (x1 - x0) * (py - y0) - (y1 - y0) * (px - x0)
        d1 = (x2 - x1) * (py - y1) - (y2 - y1) * (px - x1)
        d2 = (x0 - x2) * (py - y2) - (y0 - y2) * (px - x2)
        neg = d0 < -1e-9 or d1 < -1e-9 or d2 < -1e-9
        pos = d0 > 1e-9 or d1 > 1e-9 or d2 > 1e-9
        return not (neg and pos)

    def cover(self, axis, plane, rect, samples=SAMPLES):
        """Returns (covered_samples, tiles): how many samples of the rectangle lie in a triangle of the plane."""
        u0, v0, u1, v1 = rect
        covered = 0
        tiles = Counter()
        for fu, fv in samples:
            px = u0 + (u1 - u0) * fu
            py = v0 + (v1 - v0) * fv
            for poly, tile in self.buckets.get((axis, plane, int(px // 1), int(py // 1)), ()):
                if self._inside(poly, px, py):
                    covered += 1
                    tiles[tile] += 1
                    break
        return covered, tiles


def load_tris(path):
    index = PlaneIndex()
    with open(path, newline="") as handle:
        for row in csv.DictReader(handle):
            verts = [(float(row["vax"]), float(row["vay"]), float(row["vaz"])),
                     (float(row["vbx"]), float(row["vby"]), float(row["vbz"])),
                     (float(row["vcx"]), float(row["vcy"]), float(row["vcz"]))]
            index.add(verts, int(row["tile"]), int(row["bake"]))
    return index


def side_info():
    # face index 0..3: left (-x), right (+x), top (-y), bottom (+y)
    return [
        ("left", -1, 0, 0, 0),
        ("right", 1, 0, 1, 0),
        ("top", 0, -1, 2, 1),
        ("bottom", 0, 1, 3, 1),
    ]


def face_rect_2d(axis, x, y, level, kind):
    """The (u, v) rectangle of a face on its plane and the plane coordinate.

    axis 0 (an x plane): u = y, v = z; axis 1 (a y plane): u = x, v = z; axis 2 (a z plane): u = x, v = y.
    """
    if kind == "left":
        return round(float(x), 1), (float(y), float(level), y + 1.0, level + 1.0)
    if kind == "right":
        return round(float(x + 1), 1), (float(y), float(level), y + 1.0, level + 1.0)
    if kind == "top":
        return round(float(y), 1), (float(x), float(level), x + 1.0, level + 1.0)
    if kind == "bottom":
        return round(float(y + 1), 1), (float(x), float(level), x + 1.0, level + 1.0)
    if kind == "lid":
        return round(float(level + 1), 1), (float(x), float(y), x + 1.0, y + 1.0)
    if kind == "slab":
        return round(level + 1.0 - 0.10, 2), (float(x), float(y), x + 1.0, y + 1.0)
    raise ValueError(kind)


def load_faces(path):
    """The bake's own verdict per face (REG2_3D_FACEDUMP): (x, y, level, side) -> decision."""
    verdict = {}
    with open(path, newline="") as handle:
        for row in csv.DictReader(handle):
            verdict[(int(row["x"]), int(row["y"]), int(row["level"]), int(row["side"]))] = row["decision"]
    return verdict


def audit(blocks, index, faces):
    """Walks every block face of the map, joins the bake's verdict and the mesh coverage.

    Returns a list of result rows: one per (kind, verdict) with counts, plus the broken faces themselves.
    Reads: a face the map paints (a tile word) is expected in the 3D mesh. If the bake built it ("wall", "deco",
    "nofill") the mesh has to cover it. If the bake left it out, the reason decides whether the gap is legitimate:
    a solid neighbour hides it, a shaped block has its own geometry, the map border is the world's edge, object art
    is decoration — but a face the bake called "skip-covered" because the game's own capture held SOME triangle in
    the box is a gap when the mesh does not actually cover the face.
    """
    sides = [("left", -1, 0, 0), ("right", 1, 0, 1), ("top", 0, -1, 2), ("bottom", 0, 1, 3)]
    stats = defaultdict(Counter)  # kind -> verdict -> count
    broken = []                   # faces that should be in the mesh and are not
    tile_match = Counter()
    tile_other = Counter()
    shaped = Counter()

    def probe(kind, axis, plane, rect, tile, samples):
        got, tiles = index.cover(axis, plane, rect, samples)
        return got, len(samples), tiles

    for (x, y, level), b in blocks.items():
        kind_shape = shape_kind(b["slope"])
        flat = kind_shape == "flat"
        if not flat:
            shaped[kind_shape] += 1
        # A block with no row at all never reached the face loop: it is a tree block (the bake swaps its foliage
        # for a tree model) or one the map holds as an empty shell.
        if faces and not any((x, y, level, s) in faces for s in (0, 1, 2, 3, 4, 5)):
            stats["not-in-bake"][kind_shape] += 1
            continue
        for name, dx, dy, side in sides:
            nx, ny = x + dx, y + dy
            word = b[name]
            tile = word & TILE_MASK
            collides = (word & WALL_BITS) != 0
            is_flatbit = (word & FLAT) != 0
            nb = blocks.get((nx, ny, level))
            if not flat:
                verdict = faces.get((x, y, level, side), "?")
                stats["shaped_" + kind_shape][verdict] += 1
                continue
            if tile != 0:
                kind = "wall" if (collides and not is_flatbit) else "deco"
            elif collides and not is_flatbit:
                kind = "nofill"
            else:
                continue  # nothing the top-down view paints: no expectation
            verdict = faces.get((x, y, level, side), "?")
            axis = 0 if side < 2 else 1
            plane, rect = face_rect_2d(axis, x, y, level, name)
            got, total, tiles = probe(kind, axis, plane, rect, tile, SAMPLES)
            built = verdict in ("wall", "deco", "nofill")
            if got == total and tile:
                main_tile = tiles.most_common(1)[0][0]
                if main_tile == tile:
                    tile_match[kind] += 1
                else:
                    tile_other[kind] += 1
            if got == total:
                stats[kind][verdict + "/covered"] += 1
                continue
            stats[kind][verdict + "/UNCOVERED"] += 1
            broken.append({"kind": kind, "verdict": verdict, "x": x, "y": y, "level": level, "side": side,
                           "word": "%04x" % word, "tile": tile, "coverage": "%d/%d" % (got, total),
                           "slope": "%02x" % b["slope"],
                           "neighbour_lid": "%04x" % (nb["lid"] if nb else 0)})
        # Lids: a flat block with a lid tile has its top at z = level + 1.
        lid_tile = b["lid"] & TILE_MASK
        if flat and lid_tile != 0:
            verdict = faces.get((x, y, level, 5), "?")
            got, total, tiles = probe("lid", 2, *face_rect_2d(2, x, y, level, "lid"), lid_tile, SAMPLES)
            stats["lid"][verdict + ("/covered" if got == total else "/UNCOVERED")] += 1
            if got == total:
                if tiles.most_common(1)[0][0] == lid_tile:
                    tile_match["lid"] += 1
                else:
                    tile_other["lid"] += 1
            else:
                broken.append({"kind": "lid", "verdict": verdict, "x": x, "y": y, "level": level, "side": "lid",
                               "word": "%04x" % b["lid"], "tile": lid_tile, "coverage": "%d/%d" % (got, total),
                               "slope": "%02x" % b["slope"], "neighbour_lid": ""})
        # A road plane over a passage: the bake slabs the cells it accepts (side 4 rows) and gives each a ceiling
        # 0.10 under the lid.
        if flat and level > 1 and b["arrows"] != 0 and lid_tile != 0:
            verdict = faces.get((x, y, level, 4), "?")
            if verdict == "slab":
                got, total, _tiles = probe("slab", 2, *face_rect_2d(2, x, y, level, "slab"), lid_tile, SAMPLES)
                stats["slab"]["slab" + ("/covered" if got == total else "/UNCOVERED")] += 1
                if got != total:
                    broken.append({"kind": "slab", "verdict": verdict, "x": x, "y": y, "level": level, "side": "slab",
                                   "word": "%04x" % b["lid"], "tile": lid_tile,
                                   "coverage": "%d/%d" % (got, total), "slope": "%02x" % b["slope"],
                                   "neighbour_lid": ""})
            else:
                stats["slab"]["not-a-candidate"] += 1
    return stats, broken, tile_match, tile_other, shaped


def run_bake(game, blocks_path, tris_path, faces_path):
    env = dict(os.environ)
    env.update({
        "REG2_3D_HIDDEN": "1",
        "REG2_3D_NOKEY": "1",
        "REG2_3D_MAXFRAMES": "30",
        "REG2_3D_BLOCKDUMP": blocks_path,
        "REG2_3D_TRIDUMP": tris_path,
        "REG2_3D_FACEDUMP": faces_path,
        "GTA2_NO_MESSAGEBOX": "1",
        "SDL_AUDIODRIVER": "dummy",
    })
    print("[audit] baking: %s" % game)
    with open(os.path.join(os.path.dirname(tris_path) or ".", "bake.log"), "w") as log:
        subprocess.run([game], env=env, stdout=log, stderr=subprocess.STDOUT, check=False)
    if not (os.path.exists(blocks_path) and os.path.exists(tris_path) and os.path.exists(faces_path)):
        sys.exit("[audit] the bake wrote no dumps; see the bake.log next to %s" % tris_path)


def main():
    parser = argparse.ArgumentParser(description="Check every map face against the baked 3D mesh, cell by cell.")
    parser.add_argument("--blocks", default=None, help="REG2_3D_BLOCKDUMP csv (default: run a bake)")
    parser.add_argument("--tris", default=None, help="REG2_3D_TRIDUMP csv (default: run a bake)")
    parser.add_argument("--faces", default=None, help="REG2_3D_FACEDUMP csv (default: <out>/faces.csv)")
    parser.add_argument("--game", default=os.path.join("..", "release", "release-linux", "reG23D"))
    parser.add_argument("--out", default="/tmp/audit_cells")
    args = parser.parse_args()

    os.makedirs(args.out, exist_ok=True)
    blocks_path = args.blocks or os.path.join(args.out, "blocks.csv")
    tris_path = args.tris or os.path.join(args.out, "tris.csv")
    faces_path = args.faces or os.path.join(args.out, "faces.csv")
    if not (args.blocks and args.tris and args.faces):
        run_bake(args.game, blocks_path, tris_path, faces_path)

    blocks = load_blocks(blocks_path)
    index = load_tris(tris_path)
    faces_path = args.faces or os.path.join(args.out, "faces.csv")
    faces = load_faces(faces_path) if os.path.exists(faces_path) else {}
    print("[audit] %d blocks, %d faces from the bake, %d axis-aligned triangles on %d planes, %d cells "
          "(%d slanted skipped)"
          % (len(blocks), len(faces), index.flat_tris, len(index.planes), len(index.buckets), index.slanted))

    stats, broken, tile_match, tile_other, shaped = audit(blocks, index, faces)

    order = ["wall", "deco", "nofill", "lid", "slab"]
    print("\n%-8s %8s  %s" % ("kind", "expected", "coverage by the bake's verdict"))
    for kind in order:
        if not stats[kind]:
            continue
        total = sum(stats[kind].values())
        print("%-8s %8d" % (kind, total))
        for key, count in sorted(stats[kind].items(), key=lambda kv: -kv[1]):
            print("           %8d  %s" % (count, key))

    print("\ntile shown on a covered face (own = the map's own tile):")
    for kind in order:
        if stats[kind]:
            print("  %-8s own %7d, other %6d" % (kind, tile_match[kind], tile_other[kind]))

    print("\nshaped blocks (their faces are not sampled here — the bake's verdict only):")
    for kind in sorted(stats):
        if kind.startswith("shaped_"):
            total = sum(stats[kind].values())
            print("  %-16s %8d  %s" % (kind[7:], total, dict(stats[kind])))

    # A face the mesh must show and does not: the bake built it, or it said "covered" when it was not.
    bugs = [r for r in broken if r["verdict"] in ("wall", "deco", "nofill", "lid", "slab", "skip-covered")]
    legit = [r for r in broken if r["verdict"] not in ("wall", "deco", "nofill", "lid", "slab", "skip-covered")]
    print("\nfaces expected in the mesh and not covered there: %d (of %d uncovered rows)" % (len(bugs), len(broken)))
    by = Counter((r["kind"], r["verdict"]) for r in bugs)
    for (kind, verdict), count in by.most_common():
        print("  %-8s %-14s %d" % (kind, verdict, count))
    print("legitimately absent (solid neighbour, shape, border, object art): %d" % len(legit))
    by_legit = Counter((r["kind"], r["verdict"]) for r in legit)
    for (kind, verdict), count in by_legit.most_common(8):
        print("  %-8s %-14s %d" % (kind, verdict, count))

    report = os.path.join(args.out, "missing.csv")
    columns = ["kind", "verdict", "x", "y", "level", "side", "word", "tile", "coverage", "slope",
               "neighbour_lid"]
    with open(report, "w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=columns, extrasaction="ignore")
        writer.writeheader()
        for row in bugs:
            writer.writerow(row)
    print("\n%d broken faces -> %s" % (len(bugs), report))
    return 0


if __name__ == "__main__":
    sys.exit(main())
