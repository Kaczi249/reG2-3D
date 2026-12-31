#!/usr/bin/env python3
"""reG2-3D — 3D map editor: a standalone window application (PySide6 + OpenGL), no server and no browser.

Usage:

    python3 tools/editor3d/mapeditor3d.py
    python3 tools/editor3d/mapeditor3d.py --map ste
    python3 tools/editor3d/mapeditor3d.py --map bil --data "<game folder>" --edits /tmp/bil_edits.csv

The map is read straight from `<data>/<map>.gmp` (without the game): blocks, face words, arrows and slope types. Tiles come
from one 2048x2048 atlas (32 columns of 64 px), which the game makes once with REG2_3D_TILEATLAS and the application
caches under `<cache>/reg2-3d-editor3d/<style>/atlas.png` (the style is taken from `<map>.sty` or the `.mmp` descriptions).

Edits (painted faces) are kept in `<data>/facefills_<map>.csv`, the way the game reads them
(port/3D/world3d_bake.cpp): a row `x,y,level,side,tile,word`. `side`: 0 left (-x), 1 right (+x), 2 top (-y),
3 bottom (+y), 4 lid, 5 underside of the lid (a flat bridge seen from below), 6 the slanted face of a diagonal block;
`word` is the whole 16-bit face word (tile 0..9, wall 0x400, bullet 0x800, flat 0x1000, mirror/rotation 0xE000).

The editor is also the "World" module of the shared tool sdk/sdk.py (outside the repository) (`embedded=True`): there it also
opens levels from the generator (`open_level`). `File -> Model viewer` opens the model browser of the same SDK.

All the work is where the top-down camera (the game's 2D picture) sees nothing: faces with tile 0, undersides of lids and
everything under the lid of a higher level (`topdown_sees`, the rule from Source/MapRenderer.cpp). The "Gaps" panel counts the
faces the 3D view has nothing to cover with (`gap_faces`), `N` steps through them, `Fill…` paints them with the suggested tile,
and `H` and `G` show only what top-down does not see / only the gaps.
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _gamedata  # noqa: F401

import argparse
import collections
import csv
import json
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gmpfile import MapFile  # noqa: E402

import shiboken6
from PySide6 import QtCore, QtGui, QtOpenGL, QtWidgets
from PySide6.QtOpenGLWidgets import QOpenGLWidget

GL_DEPTH_BUFFER_BIT = 0x0100
GL_COLOR_BUFFER_BIT = 0x4000
GL_DEPTH_TEST = 0x0B71
GL_BLEND = 0x0BE2
GL_SRC_ALPHA = 0x0302
GL_ONE_MINUS_SRC_ALPHA = 0x0303
GL_LINES = 0x0001
GL_TRIANGLES = 0x0004
GL_FLOAT = 0x1406
GL_UNSIGNED_INT = 0x1405

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
TILE_MASK = 0x3FF
BIT_WALL = 0x400
BIT_BULLET = 0x800
BIT_FLAT = 0x1000
SIDE_LEFT, SIDE_RIGHT, SIDE_TOP, SIDE_BOTTOM, SIDE_LID, SIDE_UNDER, SIDE_DIAG = range(7)
SIDE_NAMES = ["left (-x)", "right (+x)", "top (-y)", "bottom (+y)", "lid (top)", "underside of lid (bottom)",
              "diagonal"]
SIDE_SHORT = ["left", "right", "top", "bottom", "lid", "under", "diag"]
NEIGHBOUR = [(-1, 0), (1, 0), (0, -1), (0, 1)]
ATLAS_SIZE = 2048
TILE_PX = 64
ATLAS_COLS = 32

# MapRenderer's side flag tables (the same the game uses to turn a face word's mode bits into a picture): see
# port/3D/world3d_bake.cpp TileFaceUv / ApplyTileFlags.
FLAGS_SIDE = [
    [0x23, 0x33, 0x43, 0x53, 0x63, 0x73, 0x03, 0x13],
    [0x64, 0x74, 0x04, 0x14, 0x24, 0x34, 0x44, 0x54],
    [0x41, 0x49, 0x61, 0x69, 0x01, 0x09, 0x21, 0x29],
    [0x02, 0x0A, 0x22, 0x2A, 0x42, 0x4A, 0x62, 0x6A],
]
FLAGS_LID = [0x00, 0x08, 0x20, 0x28, 0x40, 0x48, 0x60, 0x68]
FLAGS_DIAG_LEFT = [0x25, 0x35, 0x45, 0x55, 0x65, 0x75, 0x05, 0x15]
FLAGS_DIAG_RIGHT = [0x65, 0x75, 0x05, 0x15, 0x25, 0x35, 0x45, 0x55]
ROT_TABLE = [[0, 1, 2, 3], [3, 0, 1, 2], [0, 1, 2, 3], [1, 2, 3, 0]]

# The nine partial block shapes (MapRenderer::DrawPartialBlock*): x/y ranges inside the cell.
PARTIAL_SHAPES = {
    0xD4: (0.0, 0.375, 0.0, 1.0),   # left
    0xD8: (0.625, 1.0, 0.0, 1.0),   # right
    0xDC: (0.0, 1.0, 0.0, 0.375),   # top
    0xE0: (0.0, 1.0, 0.625, 1.0),   # bottom
    0xE4: (0.0, 0.375, 0.0, 0.375),  # top-left
    0xE8: (0.625, 1.0, 0.0, 0.375),  # top-right
    0xEC: (0.625, 1.0, 0.625, 1.0),  # bottom-right
    0xF0: (0.0, 0.375, 0.625, 1.0),  # bottom-left
    0xF4: (0.375, 0.625, 0.375, 0.625),  # centre
}
FLAGS_DIAG_LID = [0x05, 0x0D, 0x25, 0x2D, 0x45, 0x4D, 0x65, 0x6D]  # MapRenderer::kDiagonalLidFlags
# The lid of a diagonal block is half a cell (MapRenderer::draw_lid, sDiagonalLidType 0/1/3/2): a triangle of corners
# (0=(x,y) 1=(x+1,y) 2=(x+1,y+1) 3=(x,y+1)) and the flag table the game sets for it.
DIAG_LIDS = {
    0xB4: ((1, 2, 3), "right"), 0xB8: ((0, 2, 3), "lid"),
    0xBC: ((0, 1, 2), "lid"), 0xC0: ((3, 0, 1), "left"),
    0xC4: ((1, 2, 3), "right"), 0xC8: ((0, 2, 3), "lid"),
    0xCC: ((0, 1, 2), "lid"), 0xD0: ((3, 0, 1), "left"),
}
# Four-sided diagonals (0xC4..0xD0 with lid != 1023): a slanted triangle with the side's tile (Draw4SidedDiagonal*):
# three vertices (corner x, corner y, is it the apex) and the side the tile comes from.
FOUR_SIDED_DIAG = {
    0xC4: (((1, 0, True), (0, 0, False), (0, 1, True)), "left"),
    0xC8: (((1, 1, True), (1, 0, False), (0, 0, True)), "right"),
    0xCC: (((0, 0, True), (0, 1, False), (1, 1, True)), "left"),
    0xD0: (((0, 1, True), (1, 1, False), (1, 0, True)), "right"),
}


def tri4_uvs(mode, verts=((0.0, 0.0), (32.0, 63.5), (63.5, 0.0))):
    """UV of a four-sided diagonal's triangle after rotation/mirror (MapRenderer::TransformTriangleUVs)."""
    out = [list(p) for p in verts]
    for v in out:
        if mode == 1:
            if v[0] == 0.0:
                v[0] = 63.5
            elif v[0] > 32.0:
                v[0] = 0.0
        elif mode == 2:
            if v[0] == 0.0:
                v[1] = 63.5
            elif v[0] == 32.0:
                v[0], v[1] = 63.5, 32.0
            else:
                v[0] = 0.0
        elif mode == 3:
            if v[0] > 32.0:
                v[0], v[1] = 0.0, 63.5
            elif v[0] == 32.0:
                v[0], v[1] = 63.5, 32.0
        elif mode == 4:
            if v[0] == 0.0:
                v[0], v[1] = 63.5, 63.5
            elif v[0] == 32.0:
                v[1] = 0.0
            else:
                v[0], v[1] = 0.0, 63.5
        elif mode == 5:
            v[1] = 0.0 if v[0] == 32.0 else 63.5
        elif mode == 6:
            if v[0] == 0.0:
                v[0] = 63.5
            elif v[0] == 32.0:
                v[0], v[1] = 0.0, 32.0
            else:
                v[1] = 63.5
        elif mode == 7:
            if v[0] == 32.0:
                v[0], v[1] = 0.0, 32.0
            elif v[0] == 0.0:
                v[0], v[1] = 63.5, 63.5
    return out


def ramp_corner_heights(info):
    """Height of the slope surface at the cell corners (0=(x,y), 1=(x+1,y), 2=(x+1,y+1), 3=(x,y+1)) in storeys."""
    d, lo, hi = info
    if d == 1:      # north: high at y=0
        return hi, hi, lo, lo
    if d == 2:      # south: high at y=1
        return lo, lo, hi, hi
    if d == 3:      # west: high at x=0
        return hi, lo, lo, hi
    return lo, hi, hi, lo  # east: high at x=1


def ramp_face_corners(slope, x, y, level, side):
    """A ramp block's face: the wall trapezoid from the storey bottom up to the slope surface, or the slope
    surface itself for the lid — as MapRenderer::DrawGradientSlope* draws it."""
    info = slope_info(slope) or (1, 0.0, 1.0)
    h0, h1, h2, h3 = ramp_corner_heights(info)
    fx, fy, z0 = float(x), float(y), float(level)
    a, b, c, d = z0 + h0, z0 + h1, z0 + h2, z0 + h3
    if side == SIDE_LEFT:
        return [[fx, fy, z0], [fx, fy, a], [fx, fy + 1, d], [fx, fy + 1, z0]]
    if side == SIDE_RIGHT:
        return [[fx + 1, fy, b], [fx + 1, fy, z0], [fx + 1, fy + 1, z0], [fx + 1, fy + 1, c]]
    if side == SIDE_TOP:
        return [[fx, fy, z0], [fx + 1, fy, z0], [fx + 1, fy, b], [fx, fy, a]]
    if side == SIDE_BOTTOM:
        return [[fx, fy + 1, d], [fx + 1, fy + 1, c], [fx + 1, fy + 1, z0], [fx, fy + 1, z0]]
    return [[fx, fy, a], [fx + 1, fy, b], [fx + 1, fy + 1, c], [fx, fy + 1, d]]


def under_corners(slope, x, y, level):
    """A block's footprint at its own bottom — what is seen from below: the cell square for a flat block, a ramp
    or a slope corner, the partial rectangle of a partial block, the half-cell triangle of a diagonal wall
    block (MapRenderer::draw_lid sDiagonalLidType). Returns (corners, square corner indices for the tile's uv)."""
    sb = slope & 0xFC
    fx, fy, z0 = float(x), float(y), float(level)
    sq = [[fx, fy, z0], [fx + 1, fy, z0], [fx + 1, fy + 1, z0], [fx, fy + 1, z0]]
    if sb in DIAG_LIDS:
        idx = list(DIAG_LIDS[sb][0])
        return [sq[k] for k in idx], idx
    if sb in PARTIAL_SHAPES:
        px0, px1, py0, py1 = PARTIAL_SHAPES[sb]
        return [[fx + px0, fy + py0, z0], [fx + px1, fy + py0, z0],
                [fx + px1, fy + py1, z0], [fx + px0, fy + py1, z0]], [0, 1, 2, 3]
    return sq, [0, 1, 2, 3]


def partial_face_corners(x, y, level, side, px0, px1, py0, py1):
    """A wall of a partial block's rectangle (DrawPartialBlock*): the rectangle's edge from z=level to z=level+1."""
    fx0, fx1, fy0, fy1 = x + px0, x + px1, y + py0, y + py1
    z0, z1 = float(level), float(level) + 1.0
    if side == SIDE_LEFT:
        return [[fx0, fy0, z0], [fx0, fy0, z1], [fx0, fy1, z1], [fx0, fy1, z0]]
    if side == SIDE_RIGHT:
        return [[fx1, fy0, z1], [fx1, fy0, z0], [fx1, fy1, z0], [fx1, fy1, z1]]
    if side == SIDE_TOP:
        return [[fx0, fy0, z0], [fx1, fy0, z0], [fx1, fy0, z1], [fx0, fy0, z1]]
    return [[fx0, fy1, z1], [fx1, fy1, z1], [fx1, fy1, z0], [fx0, fy1, z0]]


# A diagonal block's top is half a cell (MapRenderer::draw_lid sDiagonalLidType): corner index triples of the square
# (0=(x,y) 1=(x+1,y) 2=(x+1,y+1) 3=(x,y+1)).
DIAGONAL_TOPS = {
    0xB4: [(0, 1, 2), (0, 2, 3)],  # up-left: the whole cell
    0xB8: [(0, 2, 3)],             # up-right
    0xBC: [(0, 1, 2)],             # down-left
    0xC0: [(3, 0, 1)],             # down-right
    0xC4: [(0, 1, 2), (0, 2, 3)],  # triangular sides, up-left
    0xC8: [(0, 2, 3)],
    0xCC: [(0, 1, 2)],
    0xD0: [(3, 0, 1)],
}


# Three-sided diagonals (slope 0xC4..0xD0): the lid word then holds tile 1023 (dummy) and the game draws the top
# triangle with the tile of a side wall (MapRenderer::Draw3SidedDiagonal*: draw_triangle with gBlockLeft / gBlockRight).
# Shape -> (corner of the apex in the array of face_corners(SIDE_LID), side with the tile).
THREE_SIDED_TOPS = {
    0xC4: ((2, 3, 1), "left"),    # UP_LEFT:    apex (x+1, y+1), base (x, y+1), (x+1, y)
    0xC8: ((3, 0, 2), "right"),   # UP_RIGHT:   apex (x, y+1), base (x, y), (x+1, y+1)
    0xCC: ((1, 2, 0), "left"),    # DOWN_LEFT:  apex (x+1, y), base (x+1, y+1), (x, y)
    0xD0: ((0, 1, 3), "right"),   # DOWN_RIGHT: apex (x, y), base (x+1, y), (x, y+1)
}
# UV of a three-sided triangle (apex 1, two base corners) — TransformTriangleUVsThreeSided from MapRenderer.cpp.
THREE_SIDED_UVS = ([(32.0, 0.0), (63.5, 63.5), (0.0, 63.5)])


def tri3_uvs(mode, verts):
    """UV of a three-sided triangle after rotation/mirror (word >> 13, 8 cases of MapRenderer::draw_triangle)."""
    out = [list(p) for p in verts]

    def flip_u(v):
        if v[0] == 0.0:
            v[0] = 63.5
        elif v[0] > 32.0:
            v[0] = 0.0

    for v in out:
        if mode == 1:      # 0x2000 mirror
            flip_u(v)
        elif mode == 2:    # 0x4000
            if v[0] == 0.0:
                v[0] = 63.5
            elif v[0] == 32.0:
                v[0], v[1] = 0.0, 32.0
            else:
                v[1] = 0.0
        elif mode == 3:    # 0x6000
            if v[0] == 0.0:
                v[0], v[1] = 63.5, 0.0
            elif v[0] == 32.0:
                v[0], v[1] = 0.0, 32.0
        elif mode == 4:    # 0x8000
            if v[0] == 0.0:
                v[0], v[1] = 63.5, 0.0
            elif v[0] == 32.0:
                v[1] = 63.5
            else:
                v[0], v[1] = 0.0, 0.0
        elif mode == 5:    # 0xA000
            v[1] = 63.5 if v[0] == 32.0 else 0.0
        elif mode == 6:    # 0xC000
            if v[0] == 0.0:
                v[1] = 0.0
            elif v[0] == 32.0:
                v[0], v[1] = 63.5, 32.0
            else:
                v[0] = 0.0
        elif mode == 7:    # 0xE000
            if v[0] == 32.0:
                v[0], v[1] = 63.5, 32.0
            elif v[0] > 32.0:
                v[0], v[1] = 0.0, 0.0
    return out


def face_collides(word):
    return (word & (BIT_WALL | BIT_BULLET)) != 0 and (word & BIT_FLAT) == 0


def slope_bits(slope):
    return slope & 0xFC


def block_shape(slope):
    sb = slope & 0xFC
    if sb == 0 or sb == 0xFC:
        return "flat"
    if sb < 0xB4:
        return "ramp"
    if sb < 0xD4:
        return "diag"
    return "part"


# The slope table (Source/map_0x370.cpp gGmpSlopes): direction 1..4 (low to high: 1 north/-y, 2 south/+y, 3 west/-x,
# 4 east/+x) and the height at the low and high edge as a fraction of the storey. The table runs from the lowest step
# of the gradient up (idx 9 = gGmpSlopes entry (1, 8, 7): level 7, z 0..1/8) — the level counts down as the ramp rises
# (MapRenderer.cpp: slope_z = (gGradientSize - gGradientLevel) / gGradientSize).
def slope_info(slope):
    idx = (slope >> 2) & 63
    if idx == 0 or idx > 44:
        return None
    if idx <= 8:
        d = ((idx - 1) >> 1) + 1
        z0 = 0.0 if (idx % 2) == 1 else 0.5
        return d, z0, z0 + 0.5
    if idx <= 40:
        d = (idx - 9) // 8 + 1
        z0 = ((idx - 9) % 8) / 8.0
        return d, z0, z0 + 0.125
    return idx - 40, 0.0, 1.0


def apply_tile_flags(flags, uv):
    p_rot = ROT_TABLE[(flags & 0x60) >> 5]
    draw_flags = (flags ^ 0x18) if (flags & 0x60) == 0x40 else flags
    flip = (1 if (draw_flags & 8) else 0) ^ (3 if (draw_flags & 0x10) else 0)
    src = [list(p) for p in uv]
    for i in range(4):
        k = p_rot[i ^ flip]
        uv[i][0] = src[k][0]
        uv[i][1] = src[k][1]


def face_tile_uv(side, word):
    """The uv of a face's four corners in tile pixels (0.5..63.5), in the game's corner order for that side."""
    uv = [[0.5, 0.5], [63.5, 0.5], [63.5, 63.5], [0.5, 63.5]]
    mode = (word >> 13) & 7
    flags = FLAGS_SIDE[side][mode] if side < 4 else FLAGS_LID[mode]
    if word & BIT_FLAT:
        flags |= 0x80
    apply_tile_flags(flags, uv)
    return uv


def face_corners(x, y, level, side):
    """A face's four corners in the game's own corner order (the order its uv tables are defined on)."""
    z0, z1 = level, level + 1.0
    fx, fy = float(x), float(y)
    if side == SIDE_LID:
        return [[fx, fy, z1], [fx + 1, fy, z1], [fx + 1, fy + 1, z1], [fx, fy + 1, z1]]
    if side == SIDE_UNDER:
        return [[fx, fy, z0], [fx + 1, fy, z0], [fx + 1, fy + 1, z0], [fx, fy + 1, z0]]
    if side == SIDE_LEFT:
        return [[fx, fy, z0], [fx, fy, z1], [fx, fy + 1, z1], [fx, fy + 1, z0]]
    if side == SIDE_RIGHT:
        return [[fx + 1, fy, z1], [fx + 1, fy, z0], [fx + 1, fy + 1, z0], [fx + 1, fy + 1, z1]]
    if side == SIDE_TOP:
        return [[fx, fy, z0], [fx + 1, fy, z0], [fx + 1, fy, z1], [fx, fy, z1]]
    return [[fx, fy + 1, z1], [fx + 1, fy + 1, z1], [fx + 1, fy + 1, z0], [fx, fy + 1, z0]]


def diag_face_corners(x, y, level, shape):
    """The slanted face of a diagonal wall block: corner order as MapRenderer::DrawDiagonal*Face projects them."""
    fx, fy, z0, z1 = float(x), float(y), float(level), level + 1.0
    if shape == 0xB4:
        return [[fx + 1, fy, z0], [fx + 1, fy, z1], [fx, fy + 1, z1], [fx, fy + 1, z0]]
    if shape == 0xB8:
        return [[fx, fy, z1], [fx, fy, z0], [fx + 1, fy + 1, z0], [fx + 1, fy + 1, z1]]
    if shape == 0xBC:
        return [[fx, fy, z0], [fx, fy, z1], [fx + 1, fy + 1, z1], [fx + 1, fy + 1, z0]]
    return [[fx + 1, fy, z1], [fx + 1, fy, z0], [fx, fy + 1, z0], [fx, fy + 1, z1]]


def diag_side_face(shape, face):
    """Which of the two vertical cell sides MapRenderer::DrawDiagonalWall draws for a diagonal wall shape."""
    return ((shape, face) in ((0xB4, 1), (0xB4, 3), (0xB8, 0), (0xB8, 3),
                              (0xBC, 1), (0xBC, 2), (0xC0, 0), (0xC0, 2)))


def diag_word(block, shape):
    left_diag = shape in (0xB4, 0xBC)
    return block["left"] if left_diag else block["right"]


# =====================================================================================================================
#  Map data, tile atlas, spawn, edits file
# =====================================================================================================================


class MapData:
    """Blocks of one .gmp: face words, arrows, slope + an index (level, y, x) -> block number."""

    def __init__(self, path, mapfile=None):
        """`mapfile`: the map when it is in memory already; `path` then only names it."""
        self.path = path
        self.name = os.path.splitext(os.path.basename(path))[0]
        mapfile = mapfile or MapFile.read(path)
        self.bx, self.by, self.bl = [], [], []
        self.lid, self.left, self.right, self.top, self.bottom = [], [], [], [], []
        self.arrows, self.slope = [], []
        for (x, y), (offset, cell) in mapfile.columns.items():
            for k, block in enumerate(cell):
                left, right, top, bottom, lid, arrows, slope = block
                self.bx.append(x)
                self.by.append(y)
                self.bl.append(offset + k)
                self.lid.append(lid)
                self.left.append(left)
                self.right.append(right)
                self.top.append(top)
                self.bottom.append(bottom)
                self.arrows.append(arrows)
                self.slope.append(slope)
        self.zones = list(mapfile.zones)  # (type, x, y, w, h, name)
        self.count = len(self.bx)
        self.index = np.full(8 * 65536, -1, dtype=np.int32)
        for i in range(self.count):
            self.index[(self.bl[i] << 16) | (self.by[i] << 8) | self.bx[i]] = i
        self._common_wall = None
        self._common_lid = None
        self._nearest_lid = {}

    def block_at(self, x, y, level):
        if x < 0 or y < 0 or level < 0 or x > 255 or y > 255 or level > 7:
            return -1
        return int(self.index[(level << 16) | (y << 8) | x])

    def blocks_in(self, areas):
        """The block numbers in squares of 32 x 32 cells, {(y >> 5, x >> 5)}; None is the whole map."""
        if areas is None:
            return range(self.count)
        cells = self.index.reshape(8, 256, 256)
        found = [cells[:, cy * 32:cy * 32 + 32, cx * 32:cx * 32 + 32].ravel() for cy, cx in areas]
        return [i for part in found for i in part.tolist() if i >= 0]

    def word(self, i, side):
        if side == SIDE_LEFT:
            return self.left[i]
        if side == SIDE_RIGHT:
            return self.right[i]
        if side == SIDE_TOP:
            return self.top[i]
        if side == SIDE_BOTTOM:
            return self.bottom[i]
        return self.lid[i]

    def set_word(self, i, side, word):
        if side == SIDE_LEFT:
            self.left[i] = word
        elif side == SIDE_RIGHT:
            self.right[i] = word
        elif side == SIDE_TOP:
            self.top[i] = word
        elif side == SIDE_BOTTOM:
            self.bottom[i] = word
        elif side == SIDE_LID:
            self.lid[i] = word

    def cell_is_air(self, x, y, level):
        i = self.block_at(x, y, level)
        if i < 0:
            return True
        if self.arrows[i] != 0:
            return False
        return (self.lid[i] | self.left[i] | self.right[i] | self.top[i] | self.bottom[i]) & TILE_MASK == 0

    def common_lid_tile(self):
        """The most common lid tile (roof / road): the last resort for a surface without a texture of its own."""
        if self._common_lid is None:
            arr = np.asarray(self.lid, dtype=np.uint16) & TILE_MASK
            counts = np.bincount(arr[arr != 0], minlength=1024) if arr.size else np.zeros(1024, dtype=np.int32)
            self._common_lid = int(np.argmax(counts)) or 1
        return self._common_lid

    def common_wall_tile(self):
        """The map's most common wall tile: the last resort for a wall without a texture of its own."""
        if self._common_wall is None:
            votes = np.zeros(1024, dtype=np.int32)
            for words in (self.left, self.right, self.top, self.bottom):
                arr = np.asarray(words, dtype=np.uint16)
                mask = ((arr & (BIT_WALL | BIT_BULLET)) != 0) & ((arr & TILE_MASK) != 0)
                tiles = arr[mask] & TILE_MASK
                counts = np.bincount(tiles, minlength=1024)
                votes[:len(counts)] += counts[:1024]
            self._common_wall = int(np.argmax(votes)) or 1
        return self._common_wall


def cache_dir():
    if sys.platform == "win32":
        base = os.environ.get("LOCALAPPDATA") or os.path.join(os.path.expanduser("~"), "AppData", "Local")
        return os.path.join(base, "reG2-3D", "editor3d")
    base = os.environ.get("XDG_CACHE_HOME") or os.path.join(os.path.expanduser("~"), ".cache")
    return os.path.join(base, "reg2-3d-editor3d")


def find_file(folder, name):
    """A file in `folder` regardless of letter case (data mixes .scr and .SCR)."""
    if not name:
        return None
    path = os.path.join(folder, name)
    if os.path.exists(path):
        return path
    low = name.lower()
    try:
        for entry in os.listdir(folder):
            if entry.lower() == low:
                return os.path.join(folder, entry)
    except OSError:
        pass
    return None


def list_maps(folder):
    try:
        return sorted(n[:-4] for n in os.listdir(folder) if n.lower().endswith(".gmp"))
    except OSError:
        return []


def map_descriptors(folder):
    """map -> {style, script} as the game pairs them: the levels and bonus levels of the .seq file, then the .mmp of the
    multiplayer maps."""
    table = {}
    try:
        names = sorted((n for n in os.listdir(folder) if n.lower().endswith((".seq", ".mmp"))),
                       key=lambda n: (n.lower().endswith(".mmp"), n))
    except OSError:
        return table
    for name in names:
        try:
            text = open(os.path.join(folder, name), "r", encoding="latin1", errors="replace").read()
        except OSError:
            continue
        for level in re.split(r"(?mi)^\s*MainOrBonus\s*=", text):  # a .seq holds many levels, a .mmp one
            gmp = re.search(r"(?mi)^\s*GMPFile\s*=\s*(\S+)", level)
            sty = re.search(r"(?mi)^\s*STYFile\s*=\s*(\S+)", level)
            scr = re.search(r"(?mi)^\s*SCRFile\s*=\s*(\S+)", level)
            if not gmp or not sty:
                continue
            key = os.path.splitext(gmp.group(1))[0].lower()
            entry = table.setdefault(key, {"style": None, "script": None})
            if entry["style"] is None:
                entry["style"] = os.path.splitext(sty.group(1))[0]
            if entry["script"] is None and scr:
                entry["script"] = scr.group(1)
    return table


def resolve_map(folder, map_name):
    """-> (style, script): the map's .sty and .scr (the map's own files first, then the .seq or .mmp description)."""
    style = map_name if find_file(folder, map_name + ".sty") else None
    script = find_file(folder, map_name + ".scr")
    if style is None or script is None:
        entry = map_descriptors(folder).get(map_name.lower(), {})
        if style is None and entry.get("style") and find_file(folder, entry["style"] + ".sty"):
            style = entry["style"]
        if script is None and entry.get("script"):
            script = find_file(folder, entry["script"])
    if style is None:
        for guess in ("bil", "ste", "wil"):
            if find_file(folder, guess + ".sty"):
                style = guess
                break
    if style is None:
        raise RuntimeError("no .sty style for map %s in %s" % (map_name, folder))
    return style, script


SCRIPT_POINTERS = 6000  # u16 mBasePointers[6000] at the start of the .scr (Source/ScriptManager.cpp)
SCRIPT_PLAYER_PED = 5   # SCRCMD_PLAYER_PED: the player's spawn point (Source/ScriptThread.hpp: SCR_PLAYER_PED)


def read_spawns(script_path):
    """Spawn points (PLAYER_PED) from a .scr file: x, y, z in cells (+ rotation); the game's Fix16 has 14 fraction bits."""
    if not script_path or not os.path.exists(script_path):
        return []
    data = open(script_path, "rb").read()
    if len(data) < (SCRIPT_POINTERS + 2) * 2:
        return []
    pointers = struct.unpack_from("<%dH" % SCRIPT_POINTERS, data, 0)
    body = data[SCRIPT_POINTERS * 2:]
    out = []
    for offset in pointers:
        if offset == 0 or offset + 0x1C > len(body):
            continue
        try:
            _cmd, typ, _nxt, _ret = struct.unpack_from("<hHhh", body, offset)
        except struct.error:
            continue
        if typ != SCRIPT_PLAYER_PED:
            continue
        px, py, pz = struct.unpack_from("<iii", body, offset + 12)
        rot, _remap = struct.unpack_from("<hh", body, offset + 24)
        out.append({"x": px / 16384.0, "y": py / 16384.0, "z": pz / 16384.0, "rot": rot})
        if len(out) >= 16:
            break
    return out


def game_binary():
    for name in ("release-linux/reG23D", "release-windows/reG23D.exe"):
        path = os.path.join(ROOT, "release", name)
        if os.path.exists(path):
            return path
    return None


def registry_template(game_root):
    texts = []
    for rel in (os.path.join("test", "gta2_registry.ini"), "gta2_registry.ini"):
        path = os.path.join(game_root, rel)
        if os.path.exists(path):
            texts.append(open(path, "r", encoding="latin1").read())
    for text in texts:
        if "stylename" in text:
            return text
    if not texts:
        return None
    debug = ("[HKLM\\SOFTWARE\\DMA Design Ltd\\GTA2\\Debug]\n"
             "mapname = sz:bil.gmp\n"
             "scriptname = sz:bil.scr\n"
             "skip_frontend = dword:00000001\n"
             "stylename = sz:bil.sty\n")
    return texts[0] + "\n" + debug


def sty_chunks(path):
    """Chunks of a .sty file: {tag: bytes} — a GBST header + s16 version, then a 4-byte tag and a u32 size."""
    data = open(path, "rb").read()
    if data[:4] != b"GBST":
        raise RuntimeError("%s: not an STY file (%r)" % (path, data[:4]))
    out = {}
    pos = 6
    while pos + 8 <= len(data):
        tag = data[pos:pos + 4]
        size = struct.unpack_from("<I", data, pos + 4)[0]
        out[tag] = data[pos + 8:pos + 8 + size]
        pos += 8 + size
    return out


def atlas_from_sty(sty_path):
    """An atlas of 32×32 tiles of 64 px built straight from the .sty file — without the game and without dumps.

    Layout (the same as in the game's dump and in kunerd/arrie, adzierzanowski/gta2-map-editor):
    - TILE is pages of 256×256 bytes, a page = 4×4 tiles of 64×64, tile `t` is on page `t // 16`,
    - PALX[t] is the number of the colour palette, PPAL is pages of 64 palettes × 256 colours: colour `c` of palette `p` is
      at offset 4·(c·64 + p % 64) of page p // 64 (BGRA), index 0 = transparent.
    Returns numpy (ATLAS_SIZE, ATLAS_SIZE, 4) RGBA."""
    chunks = sty_chunks(sty_path)
    if b"TILE" not in chunks or b"PPAL" not in chunks or b"PALX" not in chunks:
        raise RuntimeError("%s: no TILE/PPAL/PALX chunks" % sty_path)
    tile = np.frombuffer(chunks[b"TILE"], dtype=np.uint8)
    ppal = np.frombuffer(chunks[b"PPAL"], dtype=np.uint8)
    palx = np.frombuffer(chunks[b"PALX"], dtype="<u2")
    atlas = np.zeros((ATLAS_SIZE, ATLAS_SIZE, 4), dtype=np.uint8)
    pages = min(tile.size // 0x10000, palx.size // 16, (ATLAS_SIZE // TILE_PX) ** 2 // 16)
    idx = np.arange(4)[None, :]
    for page_id in range(pages):
        page = tile[page_id * 0x10000:(page_id + 1) * 0x10000].reshape(256, 256)
        for ty in range(4):
            for tx in range(4):
                tid = 16 * page_id + ty * 4 + tx
                pal_id = int(palx[tid])
                base = (pal_id // 64) * 0x10000
                off = 4 * (np.arange(256) * 64 + (pal_id % 64))
                colours = ppal[base + off[:, None] + idx] if base + off[-1] + 4 <= ppal.size else None
                if colours is None:
                    continue
                sub = page[ty * TILE_PX:(ty + 1) * TILE_PX, tx * TILE_PX:(tx + 1) * TILE_PX]
                bgra = colours[sub]
                out = np.empty_like(bgra)
                out[..., 0] = bgra[..., 2]
                out[..., 1] = bgra[..., 1]
                out[..., 2] = bgra[..., 0]
                out[..., 3] = 255
                out[sub == 0, 3] = 0
                x0 = (tid % ATLAS_COLS) * TILE_PX
                y0 = (tid // ATLAS_COLS) * TILE_PX
                atlas[y0:y0 + TILE_PX, x0:x0 + TILE_PX] = out
    return atlas


def dump_atlas_with_game(style, dump_map, script, game_root, out_rgba, log_func=print):
    """Runs one hidden bake with REG2_3D_TILEATLAS in a temporary game folder (style = `style`)."""
    binary = game_binary()
    template = registry_template(game_root)
    if not binary or not template:
        return "no game build or registry for the atlas dump"
    registry = re.sub(r"(?m)^mapname\s*=.*$", "mapname = sz:%s.gmp" % dump_map, template)
    registry = re.sub(r"(?m)^scriptname\s*=.*$",
                      "scriptname = sz:%s" % (os.path.basename(script) if script else (dump_map + ".scr")), registry)
    registry = re.sub(r"(?m)^stylename\s*=.*$", "stylename = sz:%s.sty" % style, registry)
    if "skip_frontend" in registry:
        registry = re.sub(r"(?m)^skip_frontend\s*=.*$", "skip_frontend = dword:00000001", registry)
    else:
        registry = registry.replace("[HKLM\\SOFTWARE\\DMA Design Ltd\\GTA2\\Debug]",
                                    "[HKLM\\SOFTWARE\\DMA Design Ltd\\GTA2\\Debug]\n"
                                    "skip_frontend = dword:00000001", 1)
    tmp = tempfile.mkdtemp(prefix="reg2_editor3d_")
    try:
        src_data = os.path.join(game_root, "data")
        dst_data = os.path.join(tmp, "data")
        if sys.platform == "win32":
            subprocess.run(["cmd", "/c", "mklink", "/J", dst_data, src_data], check=False, capture_output=True)
        else:
            os.symlink(src_data, dst_data)
        player = os.path.join(tmp, "player")
        if os.path.isdir(os.path.join(game_root, "player")) and sys.platform != "win32":
            os.symlink(os.path.join(game_root, "player"), player)
        else:
            os.makedirs(player, exist_ok=True)
        with open(os.path.join(tmp, "gta2_registry.ini"), "w", encoding="latin1") as handle:
            handle.write(registry)
        env = dict(os.environ)
        env.update({
            "GTA2_NO_MESSAGEBOX": "1",
            "SDL_AUDIODRIVER": "dummy",
            "REG2_3D_HIDDEN": "1",
            "REG2_3D_NOKEY": "1",
            "REG2_3D_MAXFRAMES": "12",
            "REG2_3D_TILEATLAS": out_rgba,
        })
        log_path = os.path.join(tmp, "bake.log")
        with open(log_path, "w") as log:
            subprocess.run([binary], cwd=tmp, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=300, check=False)
        if not os.path.exists(out_rgba):
            tail = ""
            try:
                tail = "".join(open(log_path).readlines()[-6:])
            except OSError:
                pass
            return "the atlas dump was not created; log:\n" + tail
        return None
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def ensure_atlas(style, dump_map, script, game_root, sty_path=None, rebuild=False, log_func=print):
    """-> path of the cached PNG with the tile atlas of a style. The atlas is put together straight from the .sty file
    (`atlas_from_sty`); the game makes a dump only when the .sty has no TILE/PPAL/PALX chunks."""
    folder = os.path.join(cache_dir(), style)
    png = os.path.join(folder, "atlas.png")
    if os.path.exists(png) and not rebuild:
        return png
    os.makedirs(folder, exist_ok=True)
    from PIL import Image

    if sty_path:
        try:
            Image.fromarray(atlas_from_sty(sty_path), "RGBA").save(png)
            return png
        except Exception as error:
            log_func("atlas from %s failed (%s) — dumping with the game" % (os.path.basename(sty_path), error))

    raw = os.path.join(folder, "atlas_%d.rgba" % os.getpid())
    error = dump_atlas_with_game(style, dump_map, script, game_root, raw, log_func)
    if error:
        raise RuntimeError(error)
    data = np.fromfile(raw, dtype=np.uint8)
    if data.size != ATLAS_SIZE * ATLAS_SIZE * 4:
        os.remove(raw)
        raise RuntimeError("the atlas dump has %d bytes, expected %d" % (data.size, ATLAS_SIZE * ATLAS_SIZE * 4))
    Image.fromarray(data.reshape(ATLAS_SIZE, ATLAS_SIZE, 4), "RGBA").save(png)
    os.remove(raw)
    return png


# The fill data (Turn 662): the game paints the faces a map leaves out by itself (port/3D/face_fill.cpp, the same rule
# as auto_fill below), and lays the corrections of data/facefills_<map>.csv over them: a plain English CSV read at
# runtime (port/3D/world3d_bake.cpp), so a fix needs no rebuild. One row per face to paint; tile 0 takes the rule's face
# away; a row whose source is `rule` (older files hold the whole answer of the rule) is left out by the game:
#   x,y,level,face,tile,rotation,flip,slope,kind,source,shade
# face: left|right|top|bottom|lid|underside|diagonal; tile: 1..1023 in the map's .sty; rotation: 0..3 quarter turns
# of the tile; flip: 0|1 mirror; slope: flat|ramp (ramp = the face follows a ramp block's gradient slope); kind is a
# note for analysis and is ignored by the game's loader; shade: 0..7 = the game's face-shade group of
# the map face the tile was taken from (MapRenderer::set_shading_lev as FaceShadeGroups orders it: 0 the -x wall,
# 1 +x, 2 +y, 3 -y, 4 the lid), blank = the 3D takes the shade from the face's normal. Older files
# (x,y,level,side,tile,word) still read.
FACE_NAMES = ["left", "right", "top", "bottom", "lid", "underside", "diagonal"]
EDIT_COLUMNS = ["x", "y", "level", "face", "tile", "rotation", "flip", "slope", "kind", "source", "shade"]
SIDE_KINDS = ("wall", "wall", "wall", "wall", "lid", "under", "diag")
# A face's shade group (PortPass3D::FaceShadeGroups): the game paints a tile of a wall face in the colour of that
# wall's direction and a lid in the lid's own.
SIDE_GROUP = {SIDE_LEFT: 0, SIDE_RIGHT: 1, SIDE_BOTTOM: 2, SIDE_TOP: 3, SIDE_LID: 4}


def side_kind(side):
    return SIDE_KINDS[side] if 0 <= side < len(SIDE_KINDS) else "?"


def face_index(text):
    """A face's name (or the old 0..6 number) -> the side index."""
    text = str(text).strip().lower()
    if text in FACE_NAMES:
        return FACE_NAMES.index(text)
    if text == "under":
        return SIDE_UNDER
    if text == "diag":
        return SIDE_DIAG
    try:
        n = int(text)
    except ValueError:
        return -1
    return n if 0 <= n <= 6 else -1


def read_edits(path):
    """Reads the fill data: columns by name in any order; the older positional file (x,y,level,side,tile,word)
    also reads. `kind`/`source`/`mapword`/`mode`/`flags`/`stamp` are notes carried along when present."""
    edits = []
    if not os.path.exists(path):
        return edits
    with open(path, newline="") as handle:
        reader = csv.DictReader(handle)
        names = [str(name or "").strip().lower() for name in (reader.fieldnames or [])]
        reader.fieldnames = names
        new_format = "face" in names
        for row in reader:
            try:
                if new_format:
                    side = face_index(row.get("face"))
                    tile = int(str(row.get("tile") or "0").strip() or 0)
                    rotation = int(str(row.get("rotation") or "0").strip() or 0) & 3
                    flip = 1 if str(row.get("flip") or "0").strip() not in ("", "0") else 0
                    word = (tile & TILE_MASK) | (flip << 13) | (rotation << 14)
                    slope = str(row.get("slope") or "flat").strip().lower() or "flat"
                else:
                    side = int(row["side"])
                    tile = int(row["tile"])
                    word = int(str(row["word"]).strip(), 16) & 0xFFFF
                    slope = "flat"
                if side < 0:
                    continue
                record = {"x": int(row["x"]), "y": int(row["y"]), "level": int(row["level"]), "side": side,
                          "tile": tile, "word": word, "kind": side_kind(side), "mapword": 0,
                          "mode": (word >> 13) & 7, "flags": word & (BIT_WALL | BIT_BULLET | BIT_FLAT),
                          "slope": slope, "src": "", "stamp": ""}
                if row.get("kind"):
                    record["kind"] = str(row["kind"])
                if row.get("mapword"):
                    record["mapword"] = int(str(row["mapword"]).strip(), 16) & 0xFFFF
                if row.get("mode"):
                    record["mode"] = int(row["mode"])
                if row.get("flags"):
                    record["flags"] = int(str(row["flags"]).strip(), 16)
                record["src"] = str(row.get("source") or row.get("src") or "")
                record["stamp"] = str(row.get("stamp") or "")
                shade = str(row.get("shade") or "").strip()
                record["shade"] = int(shade) if shade else None
                edits.append(record)
            except (KeyError, ValueError, TypeError):
                continue
    return edits


def face_slope(m, i, side):
    """Geometry of a face on this block: `ramp` when the face follows a ramp block's slope, else `flat`."""
    if i < 0 or side > SIDE_LID:
        return "flat"
    return "ramp" if block_shape(m.slope[i]) == "ramp" else "flat"


def write_edits(path, edits):
    """Writes the fill data to its OWN FILE (never the .gmp/.sty): what, where and how, in English, with the full
    properties — tile, position, rotation, flip, slope. Written to a temp file and renamed."""
    os.makedirs(os.path.dirname(os.path.abspath(path)) or ".", exist_ok=True)
    temp = path + ".tmp"
    with open(temp, "w", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(EDIT_COLUMNS)
        for e in sorted(edits, key=lambda e: (e["level"], e["y"], e["x"], e["side"])):
            word = e["word"] & 0xFFFF
            side = e["side"]
            shade = e.get("shade")
            writer.writerow([e["x"], e["y"], e["level"], FACE_NAMES[side] if 0 <= side < len(FACE_NAMES) else "?",
                             word & TILE_MASK, (word >> 14) & 3, 1 if (word & 0x2000) else 0,
                             e.get("slope") or "flat", e.get("kind") or side_kind(side), e.get("src", ""),
                             "" if shade is None else int(shade)])
    os.replace(temp, path)


# =====================================================================================================================
#  View geometry (tile fractions -> atlas) and layers
# =====================================================================================================================


def has_room_below(m, i):
    """Is there free space under the block's lid (an underside seen from below: flat bridge, overpass, corridor)."""
    level = m.bl[i]
    if level <= 0:
        return False
    b = m.block_at(m.bx[i], m.by[i], level - 1)
    if b < 0:
        return True
    if (m.lid[b] & TILE_MASK) != 0:
        return False
    sb = m.slope[b] & 0xFC
    if sb != 0 and sb != 0xFC:
        return False  # a slope on the lower level takes up this space
    return True


def face_visible(m, i, side, opts):
    """Is the face visible in the view at all (for drawing and for picking)."""
    if opts.get("hidden_only") and topdown_sees(m, i, side):
        return False
    if opts.get("gaps_only"):
        gaps = opts.get("gap_set")
        if gaps is None or (m.bx[i], m.by[i], m.bl[i], side) not in gaps:
            return False
    shape = block_shape(m.slope[i])
    if side == SIDE_LID:
        tile = m.lid[i] & TILE_MASK
        if opts["empty"]:
            return tile == 0
        return True if shape != "flat" else tile != 0
    if side == SIDE_UNDER:
        if not opts["under"] or shape != "flat":
            return False
        if opts["empty"] and (m.lid[i] & TILE_MASK) != 0:
            return False
        return has_room_below(m, i)
    if side == SIDE_DIAG:
        return shape == "diag" and (m.slope[i] & 0xFC) in (0xB4, 0xB8, 0xBC, 0xC0)
    if shape == "diag" and diag_side_face(m.slope[i] & 0xFC, side):
        pass  # a vertical side wall of a diagonal block is drawn like a normal wall
    elif shape != "flat":
        return False
    w = m.word(i, side)
    tile = w & TILE_MASK
    if opts["empty"]:
        if tile != 0:
            return False
    elif tile == 0 and not face_collides(w):
        return False
    if opts["xray"]:
        return True
    nx = m.bx[i] + NEIGHBOUR[side][0]
    ny = m.by[i] + NEIGHBOUR[side][1]
    return m.cell_is_air(nx, ny, m.bl[i])


def traffic_signals(m):
    """The signals the game hangs over the arms of every traffic light zone when it starts the map (TrafficLight::Init); they are
    objects and not blocks, so the map itself does not show them. Returns [(low corner, high corner, colour), ...]."""
    out = []

    def ground(x, y):
        """The storey of the street at the cell, or None where there is no street."""
        for level in range(7, -1, -1):
            i = m.block_at(x, y, level) if 0 <= x < 256 and 0 <= y < 256 else -1
            if i >= 0 and m.slope[i] & 3 == 1 and m.lid[i] & TILE_MASK:
                return level
        return None
    for kind, x, y, w, h, _ in m.zones:
        level = ground(x, y) if kind == 2 else None
        if level is None:
            continue
        z = level + 3.0
        red, green = (1.0, 0.12, 0.08), (0.1, 0.95, 0.3)
        for cell, cx, cy, dx, dy, colour in (((x - 1, y + h - 1), x - 1, y + h // 2, -1, 0, red), ((x + w, y), x + w + 1, y + h // 2, 1, 0, red),
                                             ((x, y - 1), x + w // 2, y - 1, 0, -1, green), ((x + w - 1, y + h), x + w // 2, y + h + 1, 0, 1, green)):
            if ground(*cell) != level:
                continue
            a, b = (0.12, 0.2) if dx else (0.2, 0.12)
            out.append(((cx - a, cy - b, z - 0.35), (cx + a, cy + b, z + 0.35), (0.12, 0.13, 0.14)))
            fx, fy = cx + dx * 0.14, cy + dy * 0.14  # the lens, towards the traffic that comes in
            a, b = (0.03, 0.11) if dx else (0.11, 0.03)
            out.append(((fx - a, fy - b, z - 0.11), (fx + a, fy + b, z + 0.11), colour))
    return out


def thin_word(m, i, side):
    """A thin block (a post, a railing, a beam) has two pictures on one plane: when one of two opposite walls is `flat`, the
    other's stands on the flat one's plane (MapRenderer::DrawGradientSlope* and its like). -> the word that has to be drawn
    there as well, seen from behind; None: this wall itself is not where the map says; 0: an ordinary wall."""
    own, other = m.word(i, side), m.word(i, side ^ 1)
    if not own & TILE_MASK or not other & TILE_MASK:
        return 0
    if own & BIT_FLAT:
        return other
    return None if other & BIT_FLAT else 0


def topdown_lid_above(m, i):
    """Level of the nearest lid with a tile above the block (-1 if none): the 2D picture draws levels from the bottom up,
    so the lid of a higher level covers everything under it."""
    x, y = m.bx[i], m.by[i]
    for lv in range(m.bl[i] + 1, 8):
        j = m.block_at(x, y, lv)
        if j >= 0 and (m.lid[j] & TILE_MASK) != 0:
            return lv
    return -1


def topdown_sees(m, i, side):
    """Does the top-down camera (the game's 2D picture) see this face. It does not see: the underside of a lid (the 2D
    renderer never draws it), a face with tile 0 (GetTile(0) == 0) and anything under a higher lid in the same column."""
    if side == SIDE_UNDER:
        return False
    if side == SIDE_LID:
        word = m.lid[i]
    elif side == SIDE_DIAG:
        sb = m.slope[i] & 0xFC
        if sb not in (0xB4, 0xB8, 0xBC, 0xC0):
            return False
        word = diag_word_block(m, i, sb)
    else:
        word = m.word(i, side)
    if (word & TILE_MASK) == 0:
        return False
    return topdown_lid_above(m, i) < 0


def under_open_below(m, i):
    """The underside is seen from below when there is air under the lid and a floor (lid) lower in the same column: a bridge,
    an overpass, a gallery over a street. A solid with walls under it is a building's inside: no underside seen from there."""
    x, y = m.bx[i], m.by[i]
    for lv in range(m.bl[i] - 1, -1, -1):
        j = m.block_at(x, y, lv)
        if j < 0:
            continue
        if (m.lid[j] & TILE_MASK) != 0:
            return True
        if block_shape(m.slope[j]) != "flat":
            return False
        if any((m.word(j, s) & TILE_MASK) != 0 for s in range(4)):
            return False
    return False


def solid_wall(m, i, side):
    """A wall with art the eye cannot pass. One of a pair of opposite walls with BIT_FLAT is the thin see-through kind:
    a fence, a railing, the frame of a sign."""
    return (m.word(i, side) & TILE_MASK) != 0 and not (m.word(i, side) | m.word(i, side ^ 1)) & BIT_FLAT


def fill_record(m, hit, kind, src="rule", suggest=None, shade=None):
    """One fill record for a face: the tile and the mode the editor's smart suggestion picks, in the layout of the
    fill file (facefills_<map>.csv). `suggest` = (tile, mode) replaces the smart suggestion; `shade` = the face-shade
    group (0..7) of the map face the tile was taken from, None to let the 3D take it from the face's normal."""
    x, y, level, side = hit
    i = m.block_at(x, y, level)
    picked = suggest or suggestion_smart(m, hit)
    tile, mode = picked[0], picked[1]
    real = _real_tile(tile, m.common_lid_tile() if side in (SIDE_LID, SIDE_UNDER) else m.common_wall_tile())
    if (real & TILE_MASK) != (tile & TILE_MASK):
        mode = 0
    tile = real
    word = (tile & TILE_MASK) | ((mode & 7) << 13)
    return {"x": x, "y": y, "level": level, "side": side, "tile": tile, "word": word, "kind": kind,
            "mapword": face_map_word(m, i, side) if i >= 0 else 0, "mode": mode,
            "flags": word & (BIT_WALL | BIT_BULLET | BIT_FLAT), "slope": face_slope(m, i, side), "src": src,
            "stamp": "", "shade": shade}


def _real_tile(tile, fallback):
    """Sprite-range tiles (>= 992) are object/sprite ids, not surface art: a fill painted with one of those reads as
    a poster or a sprite lying on the wall, so a fill never takes one — it falls back to the map's common tile."""
    tile &= TILE_MASK
    return tile if 0 < tile < 992 else fallback


def style_alpha(folder, style):
    """Alpha channel of the style's tile atlas (32×32 tiles of 64 px), or None when there is nothing to make it from: which
    tiles have transparent pixels (a fence, a cable, a plant) and which cover the whole square."""
    # The style itself first: an atlas taken from the running game also shows the doors its scripts have put into it.
    sty = find_file(folder, style + ".sty")
    if sty:
        try:
            return atlas_from_sty(sty)[..., 3]
        except Exception:
            pass
    try:
        from PIL import Image

        return np.array(Image.open(os.path.join(cache_dir(), style, "atlas.png")).convert("RGBA"))[..., 3]
    except Exception:
        return None


def tile_cutout(alpha, tile):
    """Does the tile have at least one transparent pixel: such a tile is not a full texture, so its square will not cover
    that underside (it would be a full slab where the map draws only bars or leaves)."""
    if alpha is None:
        return False
    x0 = (tile % ATLAS_COLS) * TILE_PX
    y0 = (tile // ATLAS_COLS) * TILE_PX
    return bool((alpha[y0:y0 + TILE_PX, x0:x0 + TILE_PX] == 0).any())


def solid_lid(m, i, alpha):
    """A lid that cannot be seen through: a tile without transparent pixels, not a skeleton one (BIT_FLAT: a grate,
    a cable over a street), nor one of 992..1023, which the game gives to script doors (the map paints nothing with them)."""
    if i < 0:
        return False
    lid = m.lid[i]
    tile = lid & TILE_MASK
    return 0 < tile < 992 and not lid & BIT_FLAT and not tile_cutout(alpha, tile)


def nearest_solid_lid(m, level, alpha):
    """Every cell of a level -> the tile of the nearest opaque lid at that level (a multi-source BFS out of the cells
    whose lid is a full texture: no alpha, not the see-through flat bit). The twin of `nearest_lid_tiles`, which
    also counts a railing, a grate or a cable — the wrong tile for a floor."""
    key = ("solid", level, id(alpha))
    cached = m._nearest_lid.get(key)
    if cached is not None:
        return cached
    tile = {}
    queue = collections.deque()
    for y in range(256):
        for x in range(256):
            i = m.block_at(x, y, level)
            if solid_lid(m, i, alpha):
                tile[(x, y)] = m.lid[i] & TILE_MASK
                queue.append((x, y))
    while queue:
        x, y = queue.popleft()
        t = tile[(x, y)]
        for dx, dy in NEIGHBOUR:
            nx, ny = x + dx, y + dy
            if 0 <= nx < 256 and 0 <= ny < 256 and (nx, ny) not in tile:
                tile[(nx, ny)] = t
                queue.append((nx, ny))
    m._nearest_lid[key] = tile
    return tile


def floor_lid_tile(m, i, alpha):
    """-> (tile, mode) for a lid the map leaves empty under a deck: the full-texture lid of the same row or column
    one to three cells away (the street goes on there), then the nearest opaque lid of that level, then the deck's
    own lid one level up, then the map's common lid tile. Never a tile with alpha (a railing, a grate, a cable)."""
    x, y, level = m.bx[i], m.by[i], m.bl[i]
    for dist in (1, 2, 3):
        votes = {}
        for dx in range(-dist, dist + 1):
            rest = dist - abs(dx)
            for dy in ((rest, -rest) if rest else (0,)):
                j = m.block_at(x + dx, y + dy, level)
                if solid_lid(m, j, alpha):
                    key = (m.lid[j] & TILE_MASK, (m.lid[j] >> 13) & 7)
                    votes[key] = votes.get(key, 0) + 1
        if votes:
            return max(votes, key=lambda k: votes[k])
    near = nearest_solid_lid(m, level, alpha).get((x, y), 0)
    if near:
        return near, 0
    deck = m.block_at(x, y, level + 1)
    if solid_lid(m, deck, alpha):
        return m.lid[deck] & TILE_MASK, (m.lid[deck] >> 13) & 7
    return m.common_lid_tile(), 0


# The corners of ramp_corner_heights along each side of the cell, and the two sides of a diagonal block (0xB4, 0xB8, 0xBC,
# 0xC0 and the four with a slanted top) that belong to its solid half.
RAMP_EDGE = {SIDE_LEFT: (0, 3), SIDE_RIGHT: (1, 2), SIDE_TOP: (0, 1), SIDE_BOTTOM: (3, 2)}
DIAG_SOLID = ((SIDE_RIGHT, SIDE_BOTTOM), (SIDE_LEFT, SIDE_BOTTOM), (SIDE_RIGHT, SIDE_TOP), (SIDE_LEFT, SIDE_TOP))


def shifted(cells, dx=0, dy=0, dz=0):
    """For every cell of a [level, y, x] grid the value of the cell at that offset, False beyond the map."""
    out = np.zeros_like(cells)
    there = tuple(slice(max(d, 0), n + min(d, 0)) for d, n in zip((dz, dy, dx), cells.shape))
    here = tuple(slice(max(-d, 0), n - max(d, 0)) for d, n in zip((dz, dy, dx), cells.shape))
    out[here] = cells[there]
    return out


def hidden_faces(m):
    """The faces the 3D view needs and the map leaves out, as (x, y, level, side): the air that can be seen from under
    the open sky is closed on every side.

    The view spreads from the open air sideways and down: not through walls, lids and slopes, not into a storey with
    walls of its own that nobody can stand in (the map draws a block's walls for the eye outside it: a house), and into
    a cell without painted ground below only where a street, a track or a path without a tile leads in and no collider
    stops people. What it then borders on without a face is a wall of a house or a tunnel, a ceiling, or the ground
    under a bridge. Upwards it does not spread: a room gets its ceiling at the next storey."""
    lid, slope, slab, corner, art, bare, way, walled = (np.zeros((9, 256, 256), bool) for _ in range(8))
    wall, stop = ([np.zeros_like(lid) for _ in range(4)] for _ in range(2))  # per side: hides the view, stops people
    # A ramp block is solid from its storey bottom up to its slope, but the map paints only the slope: the side where
    # the slope reaches the storey ceiling (its high end) is a wall the eye cannot pass with no tile of its own.
    edge = [np.zeros_like(lid) for _ in range(4)]  # per side: ramp edge at the ceiling height, art or not
    painted_wall = [np.zeros_like(lid) for _ in range(4)]
    half = np.full(lid.shape, -1)  # which half of its cell a diagonal block fills
    for i in range(m.count):
        at = m.bl[i], m.by[i], m.bx[i]
        bits = slope_bits(m.slope[i])
        shape = block_shape(m.slope[i])
        painted = (m.lid[i] & TILE_MASK) != 0
        opaque = painted and not m.lid[i] & BIT_FLAT
        heights = ramp_corner_heights(slope_info(m.slope[i]) or (1, 0.0, 1.0)) if shape == "ramp" else None
        for side in range(4):
            stop[side][at] = m.word(i, side) & BIT_WALL
            painted_wall[side][at] = (m.word(i, side) & TILE_MASK) != 0
            if shape == "part":  # a pillar or a thin wall: only the side it covers from edge to edge
                x0, x1, y0, y1 = PARTIAL_SHAPES[bits]
                wall[side][at] = {SIDE_LEFT: (x0, y0, y1) == (0, 0, 1), SIDE_RIGHT: (x1, y0, y1) == (1, 0, 1),
                                  SIDE_TOP: (y0, x0, x1) == (0, 0, 1), SIDE_BOTTOM: (y1, x0, x1) == (1, 0, 1)}[side]
            else:
                edge[side][at] = shape == "ramp" and opaque and min(heights[c] for c in RAMP_EDGE[side]) >= 1
                wall[side][at] = solid_wall(m, i, side) or edge[side][at] or \
                    shape == "diag" and side in DIAG_SOLID[(bits - 0xB4 >> 2) % 4]
        if shape == "part":
            continue
        art[at] = painted or shape == "diag"
        bare[at] = not painted and m.slope[i] & 3 and shape != "diag"
        way[at] = m.arrows[i]
        lid[at] = opaque and shape == "flat"
        slope[at] = shape == "ramp"
        slab[at] = opaque and shape == "ramp"
        half[at] = (bits - 0xB4 >> 2) % 4 if shape == "diag" else -1
        corner[at] = opaque and shape == "diag" and not any(
            m.word(i, side) & BIT_FLAT and m.word(i, side) & TILE_MASK for side in range(4))
        ground = m.block_at(m.bx[i], m.by[i], m.bl[i] - 1)
        walled[at] = shape == "flat" and any(solid_wall(m, i, side) for side in range(4)) \
            and not (ground >= 0 and m.slope[ground] & 3)
    beside = [lambda cells, d=d: shifted(cells, *d) for d in NEIGHBOUR]
    wall = [wall[side] | beside[side](wall[side ^ 1]) for side in range(4)]
    stop = [stop[side] | beside[side](stop[side ^ 1]) for side in range(4)]
    tiled = [painted_wall[side] | beside[side](painted_wall[side ^ 1]) for side in range(4)]  # a wall with art
    roof = lid | shifted(np.logical_or.accumulate((lid | slab)[::-1])[::-1], dz=1)
    floor = slope & art | shifted(np.logical_or.accumulate(art), dz=-1)
    over_bare = shifted(bare, dz=-1) | bare & slope
    house = walled & roof
    # Off the roads and tracks nobody looks further than a dozen cells under a deck (lorne2e's whole country is one).
    near = floor | shifted(way, dz=-1) | way & slope
    for _ in range(12):
        for side in range(4):
            near = near | beside[side](near)
    over_bare &= near

    seen = floor & ~roof
    while True:
        reach = floor | shifted(seen & ~lid, dz=-1)
        more = shifted(seen & ~slab, dz=1) & ~lid & ~(bare & ~slope) & (floor | over_bare)
        for side in range(4):
            more |= beside[side](seen) & ~wall[side] & (reach | over_bare & ~stop[side])
        more &= ~house & ~seen
        if not more.any():
            break
        seen |= more

    closed = roof & ~seen & (house | ~floor)
    # The vertical side of a ramp block whose slope reaches the storey ceiling, open air on the other side: solid, but
    # the map draws only the slope (bil: the tunnel 115..118 x 149, level 2, ends at the ramp's own south face).
    ramp_side = [edge[side] & seen & beside[side](seen) & ~tiled[side] for side in range(4)]
    faces = [closed & beside[side](seen) & ~wall[side] | ramp_side[side] for side in range(4)]
    faces.append(bare & shifted(roof, dz=1) & (slope & seen | ~slope & shifted(seen & ~slab, dz=1)))
    # A diagonal block hangs over open air unless the one below fills the same half of the cell (a tower's corner).
    hanging = shifted(corner, dz=1) & (shifted(half, dz=1) != half)
    faces.append(shifted(seen & (lid | shifted(roof & ~seen | slab, dz=1) | hanging), dz=-1))
    # The outermost ring is the map's invisible barrier: filled, it stands in the sea as a wall.
    return [(int(x), int(y), int(level), side) for side, cells in enumerate(faces)
            for level, y, x in np.argwhere(cells[:8]) if 0 < x < 255 and 0 < y < 255]


def wall_tile(m, x, y, level, side):
    """The tile of a wall the eye cannot pass, 0 without one."""
    i = m.block_at(x, y, level)
    return _real_tile(m.word(i, side), 0) if i >= 0 and solid_wall(m, i, side) else 0


def facade_tile(m, hit):
    """The tile of a wall the map leaves out: the same wall a storey higher or lower, the wall beside it, the walls
    across the house, else the map's common wall."""
    x, y, level, side = hit
    dx, dy = NEIGHBOUR[side ^ 1]  # into the house

    def spots():
        for other in (*range(level + 1, 8), *range(level - 1, -1, -1)):
            yield x, y, other, side
        for k in range(1, 6):
            yield x - dy * k, y - dx * k, level, side
            yield x + dy * k, y + dx * k, level, side
        for k in range(9):
            for face in (side ^ 1, side, side ^ 2, side ^ 3):
                yield x + dx * k, y + dy * k, level, face

    return next(filter(None, (wall_tile(m, *spot) for spot in spots())), m.common_wall_tile())


def ceiling_tile(m, hit):
    """-> (tile, mode, shade) of an underside: the deck's own lid (a thin deck lies right on it, a storey lower), else
    the nearest wall around the storeys under it, else the map's common wall. `shade` is the face-shade group of the
    face the tile came from (SIDE_GROUP, None for the common wall): the top-down view paints that tile in that
    colour, so a ceiling of brick is as dark as the brick walls it hangs between."""
    x, y, level, _ = hit
    thin, thick = m.block_at(x, y, level - 1), m.block_at(x, y, level)
    for i in (thin if thin >= 0 and block_shape(m.slope[thin]) == "flat" else -1, thick):
        if i >= 0 and not m.lid[i] & BIT_FLAT and _real_tile(m.lid[i], 0):
            return m.lid[i] & TILE_MASK, (m.lid[i] >> 13) & 7, SIDE_GROUP[SIDE_LID]
    for low in range(level, -1, -1):
        for side, (dx, dy) in enumerate(NEIGHBOUR):
            for spot in ((x, y, low, side), (x + dx, y + dy, low, side ^ 1)):
                tile = wall_tile(m, *spot)
                if tile:
                    return tile, 0, SIDE_GROUP[spot[3]]
    return m.common_wall_tile(), 0, None


def deck_ceiling_above(m, i, alpha):
    """Is the storey above this block a deck ceiling: a flat lid, no wall art, an opaque tile — the road deck over a
    passage. A ramp is no ceiling: its block is solid from its storey bottom up to its slope, so the storey under it
    is the inside of the wedge (bil's ramp over the passage, 113..121 x 141..148) and a floor there is never seen."""
    j = m.block_at(m.bx[i], m.by[i], m.bl[i] + 1)
    if j < 0 or block_shape(m.slope[j]) != "flat":
        return False
    if any((m.word(j, s) & TILE_MASK) != 0 for s in range(4)):
        return False
    return solid_lid(m, j, alpha)


def under_deck_floors(m, alpha, filled, depth=3):
    """The ground under a deck that the flood cannot reach: an empty cube (no lid, no wall art of its own) whose
    storey above is a flat deck ceiling and whose slope carries no street arrows, so `hidden_faces` never steps into
    it. With something painted lower in its column it gets none: over a street or the sea it would be a slab in mid-air
    (mike1m's bridges). A group of them gets its ground along its rim only: the cells within `depth` steps of a painted floor or of a
    cell the flood already floored (lorne2e's empty storey under the whole country stays at its edges). The tile is
    the floor beside it (`floor_lid_tile`)."""
    todo = {}
    for i in range(m.count):
        x, y, level = m.bx[i], m.by[i], m.bl[i]
        if x in (0, 255) or y in (0, 255) or (x, y, level, SIDE_LID) in filled:
            continue
        if block_shape(m.slope[i]) != "flat" or (m.lid[i] & TILE_MASK) != 0:
            continue
        if any((m.word(i, sd) & TILE_MASK) != 0 for sd in range(4)):
            continue
        if any(j >= 0 and block_shape(m.slope[j]) != "part" and
               ((m.lid[j] & TILE_MASK) != 0 or block_shape(m.slope[j]) == "diag")
               for j in (m.block_at(x, y, low) for low in range(level))):
            continue  # painted ground lower down
        if deck_ceiling_above(m, i, alpha):
            todo[(x, y, level)] = i
    rim = {}
    queue = collections.deque()
    for cell in todo:
        x, y, level = cell
        if any(solid_lid(m, m.block_at(x + dx, y + dy, level), alpha) or (x + dx, y + dy, level, SIDE_LID) in filled
               for dx, dy in NEIGHBOUR):
            rim[cell] = 0
            queue.append(cell)
    while queue:
        cell = queue.popleft()
        if rim[cell] >= depth:
            continue
        for dx, dy in NEIGHBOUR:
            n = (cell[0] + dx, cell[1] + dy, cell[2])
            if n in todo and n not in rim:
                rim[n] = rim[cell] + 1
                queue.append(n)
    return [fill_record(m, (x, y, level, SIDE_LID), "bridge:road", suggest=floor_lid_tile(m, todo[(x, y, level)], alpha))
            for x, y, level in sorted(rim)]


def auto_fill(m, alpha=None):
    """The fill set: `hidden_faces` in the map's own tiles.
    The game does the same when it loads a map (port/3D/face_fill.cpp): a change here belongs there too, and
    autofill.py writes this answer to compare the game's with (REG2_3D_FILLDUMP).
    - `gap:wall`: the side of a house, a pier or a tunnel under a deck, in the tile of the same facade;
    - `gap:ceiling`: the underside of a deck, a roof or the storey above, in the deck's own tile;
    - `bridge:road`: the road, the rails, the water or the grass that goes on under a deck — and the ground of an
      empty cube under a deck ceiling that the flood cannot reach (`under_deck_floors`)."""
    faces = hidden_faces(m)
    out = []
    for hit in faces:
        side = hit[3]
        shade = None
        if side == SIDE_LID:
            kind, suggest = "bridge:road", floor_lid_tile(m, m.block_at(*hit[:3]), alpha)
        elif side == SIDE_UNDER:
            tile, mode, shade = ceiling_tile(m, hit)
            kind, suggest = "gap:ceiling", (tile, mode)
        else:
            kind, suggest = "gap:wall", (facade_tile(m, hit), 0)
        out.append(fill_record(m, hit, kind, suggest=suggest, shade=shade))
        if side < SIDE_LID:
            out[-1]["slope"] = "flat"  # a slope without a tile is inside the wall too
    out.extend(under_deck_floors(m, alpha, set(faces)))
    return out


def face_map_word(m, i, side):
    """A face's word straight from the map (no edits): a lid and its underside are `m.lid`, a diagonal the diagonal's word."""
    if side in (SIDE_LID, SIDE_UNDER):
        return m.lid[i]
    if side == SIDE_DIAG:
        sb = m.slope[i] & 0xFC
        return diag_word_block(m, i, sb) if sb in (0xB4, 0xB8, 0xBC, 0xC0) else 0
    return m.word(i, side)


def fill_region(m, hit, opts=None, limit=4000):
    """Bucket: faces in one plane, adjoining the picked one and with the same map tile — a row of walls along
    a wall or a whole surface of a lid / underside. Returns (list of hits, was it cut by the limit)."""
    opts = opts or GAP_OPTS
    x, y, level, side = hit
    i = m.block_at(x, y, level)
    if i < 0:
        return [], False
    if side in (SIDE_LEFT, SIDE_RIGHT):
        steps = ((0, -1), (0, 1))
    elif side in (SIDE_TOP, SIDE_BOTTOM):
        steps = ((-1, 0), (1, 0))
    elif side in (SIDE_LID, SIDE_UNDER):
        steps = ((-1, 0), (1, 0), (0, -1), (0, 1))
    else:
        return [hit], False
    tile0 = face_map_word(m, i, side) & TILE_MASK
    out = []
    stack = [hit]
    seen = {hit}
    while stack:
        hx, hy, hl, hs = stack.pop()
        j = m.block_at(hx, hy, hl)
        if j < 0 or (face_map_word(m, j, hs) & TILE_MASK) != tile0 or not face_visible(m, j, hs, opts):
            continue
        out.append((hx, hy, hl, hs))
        if len(out) >= limit:
            return out, True
        for dx, dy in steps:
            nb = (hx + dx, hy + dy, hl, hs)
            if nb not in seen:
                seen.add(nb)
                stack.append(nb)
    return out, False


GAP_KINDS = ("wall", "under", "diag", "lid")
GAP_NAMES = {"wall": "wall", "under": "underside", "diag": "diagonal", "lid": "lid"}
GAP_OPTS = {"levels": [True] * 8, "empty": False, "xray": False, "under": True, "hidden_only": False}
FACE_NORMALS = {SIDE_LEFT: (-1.0, 0.0, 0.0), SIDE_RIGHT: (1.0, 0.0, 0.0), SIDE_TOP: (0.0, -1.0, 0.0),
                SIDE_BOTTOM: (0.0, 1.0, 0.0), SIDE_LID: (0.0, 0.0, 1.0), SIDE_UNDER: (0.0, 0.0, -1.0)}


def face_has_art(e):
    """Does the edit really paint something (tile > 0)."""
    return e is not None and (e["word"] & TILE_MASK) != 0


def gap_faces(m, edits=None):
    """The editor's work list: faces that top-down does not see (or draws as nothing), that the 3D view shows and that
    have no texture. Painting is allowed only here — the game's 2D picture does not show these faces anyway.
    Returns [(hit, kind)] with kinds from GAP_KINDS."""
    edits = edits or {}
    out = []
    for i in range(m.count):
        x, y, level = m.bx[i], m.by[i], m.bl[i]
        shape = block_shape(m.slope[i])
        if shape == "flat":
            for side in range(4):
                if (m.word(i, side) & TILE_MASK) != 0:
                    continue
                hit = (x, y, level, side)
                if face_has_art(edits.get(hit)):
                    continue
                if face_visible(m, i, side, GAP_OPTS):
                    out.append((hit, "wall"))
            hit = (x, y, level, SIDE_UNDER)
            if not face_has_art(edits.get(hit)) and face_visible(m, i, SIDE_UNDER, GAP_OPTS) \
                    and under_open_below(m, i):
                out.append((hit, "under"))
        elif shape == "diag":
            sb = m.slope[i] & 0xFC
            if sb in (0xB4, 0xB8, 0xBC, 0xC0):
                hit = (x, y, level, SIDE_DIAG)
                if not face_has_art(edits.get(hit)) and (diag_word_block(m, i, sb) & TILE_MASK) == 0:
                    out.append((hit, "diag"))
        if shape == "flat" and (m.lid[i] & TILE_MASK) == 0 and not m.cell_is_air(x, y, level):
            hit = (x, y, level, SIDE_LID)
            if not face_has_art(edits.get(hit)) and topdown_lid_above(m, i) < 0:
                out.append((hit, "lid"))
    return out


def _uv_atlas(tile, cu, cv):
    tx = (tile % ATLAS_COLS) * TILE_PX
    ty = (tile // ATLAS_COLS) * TILE_PX
    inv = 1.0 / ATLAS_SIZE
    return ((tx + cu) * inv, (ty + cv) * inv)


def build_mesh(m, opts, areas=None):
    """Triangles of the map: returns {chunk key: numpy float32 (n, 5) [x,y,z,u,v]} (6 vertices per face). `areas`: only those
    squares, see MapData.blocks_in."""
    buffers = {}

    def buf(level, x, y):
        key = (level, y >> 5, x >> 5)
        b = buffers.get(key)
        if b is None:
            b = buffers[key] = []
        return b

    def tri(b, p0, p1, p2, uv0, uv1, uv2, tile):
        u0 = _uv_atlas(tile, uv0[0], uv0[1])
        u1 = _uv_atlas(tile, uv1[0], uv1[1])
        u2 = _uv_atlas(tile, uv2[0], uv2[1])
        b.extend((p0[0], p0[1], p0[2], u0[0], u0[1],
                  p1[0], p1[1], p1[2], u1[0], u1[1],
                  p2[0], p2[1], p2[2], u2[0], u2[1]))

    # A lid without a tile, such as the middle of a lamp post, is nothing in the game: only the views of what is missing show it.
    untextured = any(opts.get(mode) for mode in ("empty", "hidden_only", "gaps_only", "checker"))
    for i in m.blocks_in(areas):
        x, y, level = m.bx[i], m.by[i], m.bl[i]
        slope = m.slope[i]
        shape = block_shape(slope)
        sb = slope & 0xFC
        if shape == "flat":
            if face_visible(m, i, SIDE_LID, opts):
                w = m.lid[i]
                tile = w & TILE_MASK
                c = face_corners(x, y, level, SIDE_LID)
                uv = face_tile_uv(SIDE_LID, w)
                b = buf(level, x, y)
                tri(b, c[0], c[1], c[2], uv[0], uv[1], uv[2], tile)
                tri(b, c[0], c[2], c[3], uv[0], uv[2], uv[3], tile)
            for side in range(4):
                if not face_visible(m, i, side, opts):
                    continue
                w = m.word(i, side)
                tile = w & TILE_MASK
                back = 0 if untextured else thin_word(m, i, side)
                if back is None:
                    continue
                c = face_corners(x, y, level, side)
                uv = face_tile_uv(side, w)
                b = buf(level, x, y)
                if back:
                    dx, dy = NEIGHBOUR[side]  # a hair inside, so that the two do not fight
                    d = face_corners(x + dx * 0.99, y + dy * 0.99, level, side ^ 1)
                    e = face_tile_uv(side ^ 1, back | BIT_FLAT)
                    tri(b, d[0], d[1], d[2], e[0], e[1], e[2], back & TILE_MASK)
                    tri(b, d[0], d[2], d[3], e[0], e[2], e[3], back & TILE_MASK)
                tri(b, c[0], c[1], c[2], uv[0], uv[1], uv[2], tile)
                tri(b, c[0], c[2], c[3], uv[0], uv[2], uv[3], tile)
            if face_visible(m, i, SIDE_UNDER, opts) and ((m.lid[i] & TILE_MASK) != 0 or untextured):
                w = m.lid[i]
                tile = w & TILE_MASK
                c = face_corners(x, y, level, SIDE_UNDER)
                uv = face_tile_uv(SIDE_LID, w)
                b = buf(level, x, y)
                # reversed order: the underside faces down
                tri(b, c[0], c[2], c[1], uv[0], uv[2], uv[1], tile)
                tri(b, c[0], c[3], c[2], uv[0], uv[3], uv[2], tile)
        elif shape == "ramp":
            # Slope: the top surface is a quad between the corner heights (gGmpSlopes), the sides are trapezoids from z=level
            # to the slope surface (MapRenderer::DrawGradientSlope* → DrawLeftSide/RightSide/TopSide/Bottom).
            info = slope_info(slope) or (1, 0.0, 1.0)
            hs = ramp_corner_heights(info)
            base = float(level)
            b = buf(level, x, y)
            if face_visible(m, i, SIDE_LID, opts) and ((m.lid[i] & TILE_MASK) != 0 or untextured):
                w = m.lid[i]
                tile = w & TILE_MASK
                c = [[float(x), float(y), base + hs[0]], [float(x + 1), float(y), base + hs[1]],
                     [float(x + 1), float(y + 1), base + hs[2]], [float(x), float(y + 1), base + hs[3]]]
                uv = face_tile_uv(SIDE_LID, w)
                tri(b, c[0], c[1], c[2], uv[0], uv[1], uv[2], tile)
                tri(b, c[0], c[2], c[3], uv[0], uv[2], uv[3], tile)
            for side in range(4):
                if not opts.get("xray") and not m.cell_is_air(
                        x + NEIGHBOUR[side][0], y + NEIGHBOUR[side][1], level):
                    continue
                sw_ = m.word(i, side)
                if opts["empty"] and (sw_ & TILE_MASK) != 0:
                    continue
                if (sw_ & TILE_MASK) == 0 and not (opts["empty"] or opts.get("hidden_only")
                                                   or opts.get("gaps_only")):
                    continue
                st = sw_ & TILE_MASK
                suv = face_tile_uv(side, sw_)
                if side == SIDE_LEFT:
                    sc = [[x, y, base], [x, y, base + hs[0]], [x, y + 1, base + hs[3]], [x, y + 1, base]]
                elif side == SIDE_RIGHT:
                    sc = [[x + 1, y, base + hs[1]], [x + 1, y, base], [x + 1, y + 1, base], [x + 1, y + 1, base + hs[2]]]
                elif side == SIDE_TOP:
                    sc = [[x, y, base], [x + 1, y, base], [x + 1, y, base + hs[1]], [x, y, base + hs[0]]]
                else:
                    sc = [[x, y + 1, base + hs[3]], [x + 1, y + 1, base + hs[2]], [x + 1, y + 1, base], [x, y + 1, base]]
                tri(b, sc[0], sc[1], sc[2], suv[0], suv[1], suv[2], st)
                tri(b, sc[0], sc[2], sc[3], suv[0], suv[2], suv[3], st)
        elif shape == "diag":
            w = m.lid[i]
            tile = w & TILE_MASK
            b = buf(level, x, y)
            if sb in THREE_SIDED_TOPS and tile == 1023:
                # three-sided diagonal: the lid is the dummy 1023, the top gets the side wall's tile (Draw3SidedDiagonal*)
                corners3, src = THREE_SIDED_TOPS[sb]
                sw = m.left[i] if src == "left" else m.right[i]
                if face_visible(m, i, SIDE_LID, opts) and (sw & TILE_MASK) != 0:
                    c = face_corners(x, y, level, SIDE_LID)
                    uv3 = tri3_uvs((sw >> 13) & 7, THREE_SIDED_UVS)
                    tri(b, c[corners3[0]], c[corners3[1]], c[corners3[2]], uv3[0], uv3[1], uv3[2], sw & TILE_MASK)
            else:
                if face_visible(m, i, SIDE_LID, opts):
                    corners3, ftype = DIAG_LIDS.get(sb, ((0, 1, 2), "lid"))
                    c = face_corners(x, y, level, SIDE_LID)
                    uv = [[0.5, 0.5], [63.5, 0.5], [63.5, 63.5], [0.5, 63.5]]
                    table = FLAGS_DIAG_RIGHT if ftype == "right" else (FLAGS_DIAG_LEFT if ftype == "left" else FLAGS_LID)
                    apply_tile_flags(table[(w >> 13) & 7], uv)
                    tri(b, c[corners3[0]], c[corners3[1]], c[corners3[2]],
                        uv[corners3[0]], uv[corners3[1]], uv[corners3[2]], tile)
                if sb in (0xB4, 0xB8, 0xBC, 0xC0):
                    dw = diag_word_block(m, i, sb)
                    if face_visible(m, i, SIDE_DIAG, opts) and ((dw & TILE_MASK) != 0 or opts["empty"]
                                                                or opts.get("hidden_only") or opts.get("gaps_only")):
                        dc = diag_face_corners(x, y, level, sb)
                        duv = [[0.5, 0.5], [63.5, 0.5], [63.5, 63.5], [0.5, 63.5]]
                        left = sb in (0xB4, 0xBC)
                        apply_tile_flags((FLAGS_DIAG_LEFT if left else FLAGS_DIAG_RIGHT)[(dw >> 13) & 7], duv)
                        dt = dw & TILE_MASK
                        tri(b, dc[0], dc[1], dc[2], duv[0], duv[1], duv[2], dt)
                        tri(b, dc[0], dc[2], dc[3], duv[0], duv[2], duv[3], dt)
                elif sb in FOUR_SIDED_DIAG:
                    # four-sided diagonal: a slanted triangle with the side's tile (Draw4SidedDiagonal*)
                    (pts, src) = FOUR_SIDED_DIAG[sb]
                    sw = m.left[i] if src == "left" else m.right[i]
                    if (sw & TILE_MASK) != 0:
                        c3 = [[x + px, y + py, float(level) + (1.0 if top else 0.0)] for px, py, top in pts]
                        uv3 = tri4_uvs((sw >> 13) & 7)
                        tri(b, c3[0], c3[1], c3[2], uv3[0], uv3[1], uv3[2], sw & TILE_MASK)
            for side in range(4):
                if not diag_side_face(sb, side):
                    continue
                if not face_visible(m, i, side, opts):
                    continue
                sw = m.word(i, side)
                st = sw & TILE_MASK
                sc = face_corners(x, y, level, side)
                suv = face_tile_uv(side, sw)
                tri(b, sc[0], sc[1], sc[2], suv[0], suv[1], suv[2], st)
                tri(b, sc[0], sc[2], sc[3], suv[0], suv[2], suv[3], st)
        else:  # partial: a rectangle in the cell + its four walls (DrawPartialBlock*)
            px0, px1, py0, py1 = PARTIAL_SHAPES.get(sb, (0.0, 1.0, 0.0, 1.0))
            b = buf(level, x, y)
            if face_visible(m, i, SIDE_LID, opts) and ((m.lid[i] & TILE_MASK) != 0 or untextured):
                w = m.lid[i]
                tile = w & TILE_MASK
                full = face_tile_uv(SIDE_LID, w)
                c = [[x + px0, y + py0, level + 1.0], [x + px1, y + py0, level + 1.0],
                     [x + px1, y + py1, level + 1.0], [x + px0, y + py1, level + 1.0]]
                uv = []
                for fx, fy in ((px0, py0), (px1, py0), (px1, py1), (px0, py1)):
                    # bilinear in the tile square (corner order as in face_tile_uv)
                    u = ((1 - fx) * (1 - fy) * full[0][0] + fx * (1 - fy) * full[1][0] + fx * fy * full[2][0] +
                         (1 - fx) * fy * full[3][0])
                    v = ((1 - fx) * (1 - fy) * full[0][1] + fx * (1 - fy) * full[1][1] + fx * fy * full[2][1] +
                         (1 - fx) * fy * full[3][1])
                    uv.append([u, v])
                tri(b, c[0], c[1], c[2], uv[0], uv[1], uv[2], tile)
                tri(b, c[0], c[2], c[3], uv[0], uv[2], uv[3], tile)
            for side in range(4):
                sw = m.word(i, side)
                if (sw & TILE_MASK) == 0 and not opts["empty"]:
                    continue
                if opts["empty"] and (sw & TILE_MASK) != 0:
                    continue
                sc = partial_face_corners(x, y, level, side, px0, px1, py0, py1)
                suv = face_tile_uv(side, sw)
                tri(b, sc[0], sc[1], sc[2], suv[0], suv[1], suv[2], sw & TILE_MASK)
                tri(b, sc[0], sc[2], sc[3], suv[0], suv[2], suv[3], sw & TILE_MASK)
    return {k: np.asarray(v, dtype=np.float32).reshape(-1, 5) for k, v in buffers.items() if v}


def load_tridump(path):
    """The mesh straight from the game (REG2_3D_TRIDUMP=<csv>): no shape rules at all — these are the triangles
    MapRenderer itself drew. Columns: 3×(x,y,z), 3×(u,v in tile pixels), normal, tile, alpha, bake, shade.
    Returns numpy float32 (n, 5): [x, y, z, atlas u, atlas v]."""
    rows = np.loadtxt(path, delimiter=",", skiprows=1, usecols=(0, 1, 2, 3, 4, 5, 6, 7, 8,
                                                                9, 10, 11, 12, 13, 14, 18), dtype=np.float64)
    if rows.ndim == 1:
        rows = rows.reshape(1, -1)
    out = np.empty((rows.shape[0] * 3, 5), dtype=np.float32)
    for c in range(3):
        out[c::3, 0:3] = rows[:, c * 3:(c + 1) * 3]
        out[c::3, 3:5] = rows[:, 9 + c * 2:11 + c * 2]
    tiles = np.repeat(rows[:, 15].astype(np.int64), 3)
    inv = 1.0 / ATLAS_SIZE
    out[:, 3] = ((tiles % ATLAS_COLS) * TILE_PX + out[:, 3]) * inv
    out[:, 4] = ((tiles // ATLAS_COLS) * TILE_PX + out[:, 4]) * inv
    return out


def game_mesh_chunks(verts):
    """Splits the triangles of load_tridump into chunks (level, y>>5, x>>5) — the same layout as build_mesh."""
    if verts is None or verts.shape[0] == 0:
        return {}
    tri = verts.reshape(-1, 3, 5)
    cx = tri[:, :, 0].mean(axis=1)
    cy = tri[:, :, 1].mean(axis=1)
    cz = tri[:, :, 2].mean(axis=1)
    level = np.clip(np.floor(cz), 0, 7).astype(np.int64)
    key = (level << 16) | ((cy.astype(np.int64) >> 5) << 8) | (cx.astype(np.int64) >> 5)
    out = {}
    order = np.argsort(key, kind="stable")
    sorted_key = key[order]
    bounds = np.flatnonzero(np.diff(sorted_key)) + 1
    starts = np.concatenate(([0], bounds))
    ends = np.concatenate((bounds, [sorted_key.size]))
    for a, b in zip(starts, ends):
        k = int(sorted_key[a])
        out[(k >> 16, (k >> 8) & 0xFF, k & 0xFF)] = tri[order[a:b]].reshape(-1, 5)
    return out


def diag_word_block(m, i, shape):
    return m.left[i] if shape in (0xB4, 0xBC) else m.right[i]


def build_edit_layer(m, edits, opts=None, areas=None):
    """Triangles of the edits (laid 0.02 off the face so they do not fight with the map): {key: numpy (n,5)}. `areas`: only
    those squares, see MapData.blocks_in; `opts["gone"]`: cells whose block was taken away, with what was painted on it."""
    gone = (opts or {}).get("gone") or ()
    buffers = {}

    def buf(level, x, y):
        key = (level, y >> 5, x >> 5)
        b = buffers.get(key)
        if b is None:
            b = buffers[key] = []
        return b

    def tri(b, p0, p1, p2, uv0, uv1, uv2, tile):
        u0 = _uv_atlas(tile, uv0[0], uv0[1])
        u1 = _uv_atlas(tile, uv1[0], uv1[1])
        u2 = _uv_atlas(tile, uv2[0], uv2[1])
        b.extend((p0[0], p0[1], p0[2], u0[0], u0[1], p1[0], p1[1], p1[2], u1[0], u1[1],
                  p2[0], p2[1], p2[2], u2[0], u2[1]))

    for (x, y, level, side), e in edits.items():
        if (areas is not None and (y >> 5, x >> 5) not in areas) or (x, y, level) in gone:
            continue
        i = m.block_at(x, y, level)
        if i < 0 and side != SIDE_UNDER:
            continue  # a fill on a storey the map leaves empty: only its underside plane (the lid from below)
        if opts is not None and opts.get("hidden_only") and i >= 0 and topdown_sees(m, i, side):
            continue
        if opts is not None and opts.get("gaps_only"):
            gaps = opts.get("gap_set")
            if gaps is None or (x, y, level, side) not in gaps:
                continue
        shape = "flat" if i < 0 else block_shape(m.slope[i])
        ramp = e.get("slope") == "ramp" and shape == "ramp" and side <= SIDE_LID
        if shape != "flat" and not ramp and side not in (SIDE_UNDER, SIDE_DIAG):
            continue  # the face of a shaped block is not the cell square — do not draw a square in the air
        w = e["word"]
        tile = w & TILE_MASK
        sb = 0 if i < 0 else m.slope[i] & 0xFC
        if side == SIDE_DIAG:
            if sb not in (0xB4, 0xB8, 0xBC, 0xC0):
                continue
            c = diag_face_corners(x, y, level, sb)
            uv = [[0.5, 0.5], [63.5, 0.5], [63.5, 63.5], [0.5, 63.5]]
            left = sb in (0xB4, 0xBC)
            apply_tile_flags((FLAGS_DIAG_LEFT if left else FLAGS_DIAG_RIGHT)[(w >> 13) & 7], uv)
            cx = 0.5 * (c[0][0] + c[2][0])
            cy = 0.5 * (c[0][1] + c[2][1])
            nx, ny = (y + 0.5) - cy, -((x + 0.5) - cx)
            nl = math.hypot(nx, ny) or 1.0
            off = (nx / nl * 0.03, ny / nl * 0.03, 0.0)
        else:
            if side == SIDE_UNDER:
                c, cidx = under_corners(0 if i < 0 else m.slope[i], x, y, level)
                uvq = face_tile_uv(SIDE_LID, w)
                uv = [uvq[k] for k in cidx]
                off = (0.0, 0.0, -0.03)
            else:
                c = ramp_face_corners(m.slope[i], x, y, level, side) if ramp \
                    else face_corners(x, y, level, side)
                uv = face_tile_uv(SIDE_LID if side == SIDE_LID else side, w)
            if side == SIDE_UNDER:
                pass
            elif side == SIDE_LID:
                off = (0.0, 0.0, 0.03)
            else:
                n = [(-1, 0, 0), (1, 0, 0), (0, -1, 0), (0, 1, 0)][side]
                off = (n[0] * 0.03, n[1] * 0.03, 0.0)
        c = [[p[0] + off[0], p[1] + off[1], p[2] + off[2]] for p in c]
        b = buf(level, x, y)
        if side == SIDE_UNDER:
            tri(b, c[0], c[2], c[1], uv[0], uv[2], uv[1], tile)
            if len(c) > 3:
                tri(b, c[0], c[3], c[2], uv[0], uv[3], uv[2], tile)
        else:
            tri(b, c[0], c[1], c[2], uv[0], uv[1], uv[2], tile)
            tri(b, c[0], c[2], c[3], uv[0], uv[2], uv[3], tile)
    return {k: np.asarray(v, dtype=np.float32).reshape(-1, 5) for k, v in buffers.items() if v}


# =====================================================================================================================
#  OpenGL view: camera, drawing, picking faces
# =====================================================================================================================

VERT_SRC = """#version 330 core
in vec3 aPos; in vec2 aUv;
uniform mat4 uViewProj;
out vec2 vUv; out vec3 vWorld;
void main() { vUv = aUv; vWorld = aPos; gl_Position = uViewProj * vec4(aPos, 1.0); }"""

FRAG_SRC = """#version 330 core
uniform sampler2D uTex;
uniform vec3 uEye; uniform vec3 uLight; uniform float uGamma; uniform float uFog; uniform float uFar;
uniform vec3 uFogCol;
in vec2 vUv; in vec3 vWorld;
out vec4 outColor;
void main() {
  vec4 c = texture(uTex, vUv);
  if (c.a < 0.5) discard;
  vec3 col = pow(c.rgb, vec3(1.0 / uGamma));
  vec3 n = normalize(cross(dFdx(vWorld), dFdy(vWorld)));
  if (!gl_FrontFacing) n = -n;
  float diff = max(dot(n, normalize(uLight)), 0.0);
  col *= 0.62 + 0.38 * diff;
  if (uFog > 0.5) {
    float f = clamp(length(uEye - vWorld) / uFar, 0.0, 1.0);
    col = mix(col, uFogCol, f * f);
  }
  outColor = vec4(col, 1.0);
}"""

SOLID_VERT_SRC = """#version 330 core
in vec3 aPos;
uniform mat4 uViewProj;
void main() { gl_Position = uViewProj * vec4(aPos, 1.0); }"""

SOLID_FRAG_SRC = """#version 330 core
uniform vec4 uColor;
out vec4 outColor;
void main() { outColor = uColor; }"""


def frustum_planes(cam, fwd, right, up, fov_deg, aspect, near, far):
    """The six view planes (normal, d): a point p is inside when dot(n, p) + d >= 0."""
    th = math.tan(math.radians(fov_deg) * 0.5)
    tx = th * aspect
    f, r, u = np.asarray(fwd, float), np.asarray(right, float), np.asarray(up, float)
    c = np.asarray(cam, float)
    cf, cr, cu = float(f @ c), float(r @ c), float(u @ c)
    out = []
    for n, d in ((f, -(cf + near)), (-f, cf + far),
                 (tx * f - r, -(tx * cf - cr)), (tx * f + r, -(tx * cf + cr)),
                 (th * f - u, -(th * cf - cu)), (th * f + u, -(th * cf + cu))):
        ln = float(np.linalg.norm(n))
        if ln > 1e-9:
            out.append((tuple(float(v / ln) for v in n), float(d / ln)))
    return out


def aabb_outside(bmin, bmax, planes):
    """Is the box entirely behind one of the view planes (to cull chunks)."""
    for n, d in planes:
        x = bmax[0] if n[0] > 0.0 else bmin[0]
        y = bmax[1] if n[1] > 0.0 else bmin[1]
        z = bmax[2] if n[2] > 0.0 else bmin[2]
        if n[0] * x + n[1] * y + n[2] * z + d < 0.0:
            return True
    return False


def set_uniform(prog, name, *values):
    """setUniformValue by location: PySide6 does not take the name as str, and a single float/int has to be
    passed through setUniformValue1f/1i (the template overload silently sets nothing)."""
    loc = prog.uniformLocation(name.encode() if isinstance(name, str) else name)
    if loc < 0:
        return
    if len(values) == 1:
        value = values[0]
        if isinstance(value, QtGui.QMatrix4x4):
            prog.setUniformValue(loc, value)
        elif isinstance(value, bool):
            prog.setUniformValue1f(loc, 1.0 if value else 0.0)
        elif isinstance(value, int):
            prog.setUniformValue1i(loc, int(value))
        else:
            prog.setUniformValue1f(loc, float(value))
    elif len(values) == 2:
        prog.setUniformValue(loc, float(values[0]), float(values[1]))
    elif len(values) == 3:
        prog.setUniformValue(loc, float(values[0]), float(values[1]), float(values[2]))
    elif len(values) == 4:
        prog.setUniformValue(loc, float(values[0]), float(values[1]), float(values[2]), float(values[3]))


def make_program(vs, fs, attrs):
    """A Qt shader program: attributes at the given locations (aPos 0, aUv 1, aNrm 1...)."""
    prog = QtOpenGL.QOpenGLShaderProgram()
    if not prog.addShaderFromSourceCode(QtOpenGL.QOpenGLShader.ShaderTypeBit.Vertex, vs):
        raise RuntimeError("vertex: " + prog.log())
    if not prog.addShaderFromSourceCode(QtOpenGL.QOpenGLShader.ShaderTypeBit.Fragment, fs):
        raise RuntimeError("fragment: " + prog.log())
    for name, loc in attrs:
        prog.bindAttributeLocation(name.encode() if isinstance(name, str) else name, loc)
    if not prog.link():
        raise RuntimeError("link: " + prog.log())
    return prog


def mat_perspective(fovy_deg, aspect, near, far):
    f = 1.0 / math.tan(math.radians(fovy_deg) * 0.5)
    nf = 1.0 / (near - far)
    return np.array([f / aspect, 0, 0, 0,
                     0, f, 0, 0,
                     0, 0, (far + near) * nf, -1,
                     0, 0, 2 * far * near * nf, 0], dtype=np.float32)


def mat_look_at(eye, target, up):
    f = np.array(target, dtype=np.float64) - np.array(eye, dtype=np.float64)
    f /= (np.linalg.norm(f) or 1.0)
    r = np.cross(up, f)
    r /= (np.linalg.norm(r) or 1.0)
    u = np.cross(f, r)
    return np.array([r[0], u[0], f[0], 0,
                     r[1], u[1], f[1], 0,
                     r[2], u[2], f[2], 0,
                     -np.dot(r, eye), -np.dot(u, eye), -np.dot(f, eye), 1], dtype=np.float32)


def box_geometry(low, high, gap=0.03):
    """A box a little larger than its corners say -> (triangles of its sides, lines of its edges)."""
    (x0, y0, z0), (x1, y1, z1) = [v - gap for v in low], [v + gap for v in high]
    c = [(x, y, z) for z in (z0, z1) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))]
    sides = [(0, 1, 2, 3), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
    edges = [(k, (k + 1) % 4) for k in range(4)] + [(4 + k, 4 + (k + 1) % 4) for k in range(4)] + [(k, k + 4) for k in range(4)]
    return (np.asarray([c[s[k]] for s in sides for k in (0, 1, 2, 0, 2, 3)], dtype=np.float32),
            np.asarray([c[k] for e in edges for k in e], dtype=np.float32))


class MapView(QOpenGLWidget):
    """The map view: free camera, face picking (DDA), highlight of the selection and of the spawn points."""

    picked = QtCore.Signal(object)
    _gl_logged = False

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setFocusPolicy(QtCore.Qt.StrongFocus)
        self.setMinimumSize(480, 320)
        self.map = None
        self.opts = {"levels": [True] * 8, "empty": False, "xray": False, "under": True, "fog": True,
                     "hidden_only": False, "gaps_only": False, "gap_set": None, "checker": False,
                     "speed": 14.0, "far": 220.0, "fov": 75.0, "gamma": 1.0}
        self.edits = {}
        self.chunks = []
        self.edit_chunks = []
        self.atlas_image = None
        self._atlas_dirty = False
        self._pending = False
        self._areas = None  # the squares to build anew, None = all of them
        self.boxes = []  # what a tool marks: ((x0, y0, z0), (x1, y1, z1), (red, green, blue), how solid 0..1)
        self.spawns = []
        self.signals = []  # the traffic signals the game adds, see traffic_signals
        self.game_mesh = None
        self.tex = None
        self.vao = None
        self.extra_buf = None
        self.prog = None
        self.prog_solid = None
        self._hooked_ctx = None
        self.cam = np.array([128.0, 128.0, 26.0])
        self.yaw = 0.0
        self.pitch = -0.35
        self.keys = set()
        self.selection = []
        self._press = None
        self._moved = 0.0
        self.fps = 0.0
        self._frames = 0
        self._last_tick = QtCore.QElapsedTimer()
        self._last_tick.start()

    # -- camera --------------------------------------------------------------------------------------------------------

    def basis(self):
        cp, sp = math.cos(self.pitch), math.sin(self.pitch)
        cy, sy = math.cos(self.yaw), math.sin(self.yaw)
        fwd = np.array([sy * cp, cy * cp, sp])
        right = np.array([-cy, sy, 0.0])  # y runs south, so with z up east is to the left of somebody who looks along it
        up = np.array([-sy * sp, -cy * sp, cp])
        return fwd, right, up

    def view_proj(self, w, h):
        fwd, _right, up = self.basis()
        proj = mat_perspective(self.opts["fov"], max(1, w) / max(1, h), 0.05, max(self.opts["far"] * 2.0, 400.0))
        view = mat_look_at(self.cam, self.cam + fwd, up)
        return (proj.reshape(4, 4) @ view.reshape(4, 4)).T.flatten(), fwd

    def screen_ray(self, px, py):
        w, h = max(1, self.width()), max(1, self.height())
        fwd, right, up = self.basis()
        tan_half = math.tan(math.radians(self.opts["fov"]) * 0.5)
        aspect = w / h
        ndc_x = (px / w) * 2.0 - 1.0
        ndc_y = 1.0 - (py / h) * 2.0
        d = fwd + right * (ndc_x * tan_half * aspect) + up * (ndc_y * tan_half)
        d = d / (np.linalg.norm(d) or 1.0)
        return self.cam.copy(), d

    # -- data ----------------------------------------------------------------------------------------------------------

    def set_atlas_image(self, image):
        self.atlas_image = image
        self._atlas_dirty = True
        self.update()

    def set_map(self, m, edits, spawns):
        self.map = m
        self.edits = edits
        self.spawns = spawns
        self.signals = traffic_signals(m)
        self.rebuild()

    def rebuild(self, areas=None):
        """New geometry to upload to the card; uploaded in paintGL, where the GL context is certain to be valid. `areas`: only
        those squares of the map changed, see MapData.blocks_in."""
        if self.map is None:
            return
        if areas is None or not self._pending:
            self._areas = areas if areas is None else set(areas)
        elif self._areas is not None:
            self._areas |= areas
        self._pending = True
        self.update()

    def _do_rebuild(self):
        self._pending = False
        areas, self._areas = self._areas, None
        if areas is not None and self.game_mesh is None:
            def split(chunks):
                stale = [c for c in chunks if (int(c[7][1]) >> 5, int(c[7][0]) >> 5) in areas]
                for chunk in stale:
                    chunk[0].destroy()
                return [c for c in chunks if c not in stale]
            self.chunks = split(self.chunks) + self._upload(build_mesh(self.map, self.opts, areas))
            self.edit_chunks = split(self.edit_chunks) + self._upload(build_edit_layer(self.map, self.edits, self.opts, areas))
            return
        for chunk in self.chunks + self.edit_chunks:
            chunk[0].destroy()
        self.chunks = []
        self.edit_chunks = []
        if getattr(self, "game_mesh", None) is not None:
            self.chunks = self._upload(game_mesh_chunks(self.game_mesh))
        else:
            self.chunks = self._upload(build_mesh(self.map, self.opts))
        self.edit_chunks = self._upload(build_edit_layer(self.map, self.edits, self.opts))

    def _upload(self, buffers):
        out = []
        for key, arr in buffers.items():
            level, cy, cx = key
            buf = QtOpenGL.QOpenGLBuffer(QtOpenGL.QOpenGLBuffer.Type.VertexBuffer)
            buf.create()
            buf.bind()
            buf.setUsagePattern(QtOpenGL.QOpenGLBuffer.UsagePattern.StaticDraw)
            buf.allocate(arr.tobytes(), arr.nbytes)
            buf.release()
            x0, y0 = float(cx * 32), float(cy * 32)
            # (buffer, vertex count, level, centre xyz, radius, AABB min, AABB max)
            out.append((buf, arr.shape[0], level, x0 + 16.0, y0 + 16.0, float(level) + 0.5, 23.0,
                        (x0, y0, float(level) - 0.05), (x0 + 32.0, y0 + 32.0, float(level) + 1.05)))
        return out

    # -- GL ------------------------------------------------------------------------------------------------------------

    @staticmethod
    def _log_gl(handle):
        """One line to the log: does the view run on the graphics card or on a software rasteriser."""
        try:
            from OpenGL import GL as _GL
            vendor = _GL.glGetString(_GL.GL_VENDOR)
            renderer = _GL.glGetString(_GL.GL_RENDERER)
            version = _GL.glGetString(_GL.GL_VERSION)
            text = "%s | %s | %s" % (vendor, renderer, version)
        except Exception:
            text = "OpenGL %d.%d %s" % (handle.format().majorVersion(), handle.format().minorVersion(),
                                        handle.format().profile())
        sys.stderr.write("[editor3d] GL: %s\n" % text)
        sys.stderr.flush()

    def initializeGL(self):
        if not MapView._gl_logged:
            MapView._gl_logged = True
            self._log_gl(self)
        # Qt calls initializeGL again when it replaces the GL context (first show of the window, moving the widget).
        # Objects of the previous context are dead then: atlas, geometry and VAO have to be made anew,
        # otherwise sampling the texture gives black.
        self.prog = make_program(VERT_SRC, FRAG_SRC, [("aPos", 0), ("aUv", 1)])
        self.prog_solid = make_program(SOLID_VERT_SRC, SOLID_FRAG_SRC, [("aPos", 0)])
        self.tex = None
        self.vao = None
        self.extra_buf = None
        self.chunks = []
        self.edit_chunks = []
        self._pending = True
        self._atlas_dirty = self.atlas_image is not None
        self.context().functions().glEnable(GL_DEPTH_TEST)
        if self._hooked_ctx is not self.context():
            self._hooked_ctx = self.context()
            self.context().aboutToBeDestroyed.connect(self.release_gl)

    def release_gl(self):
        """Frees the GL objects before the context goes away (otherwise the cleanup on closing the window reaches into
        a dead context and crashes the program)."""
        try:
            self.makeCurrent()
        except Exception:
            pass
        for chunk in self.chunks + self.edit_chunks:
            chunk[0].destroy()
        self.chunks = []
        self.edit_chunks = []
        if self.tex is not None:
            self.tex.destroy()
            self.tex = None
        if self.extra_buf is not None:
            self.extra_buf.destroy()
            self.extra_buf = None
        if self.vao is not None:
            self.vao.destroy()
            self.vao = None
        self.prog = None
        self.prog_solid = None
        self._hooked_ctx = None
        try:
            self.doneCurrent()
        except Exception:
            pass

    def _ensure_gl_objects(self):
        if self.vao is None:
            self.vao = QtOpenGL.QOpenGLVertexArrayObject()
            self.vao.create()
        if self.extra_buf is None:
            self.extra_buf = QtOpenGL.QOpenGLBuffer(QtOpenGL.QOpenGLBuffer.Type.VertexBuffer)
            self.extra_buf.create()

    def _qimage_rgba(self, img):
        img = img.convertedTo(QtGui.QImage.Format_RGBA8888)
        w, h = img.size()
        bpl = img.bytesPerLine()
        raw = np.frombuffer(bytes(img.constBits()), dtype=np.uint8).reshape(h, bpl)
        return raw[:, :w * 4].reshape(h, w, 4).copy()

    @staticmethod
    def _make_rgba_image(img):
        return img.convertedTo(QtGui.QImage.Format_RGBA8888)

    def _upload_atlas(self):
        img = getattr(self, "atlas_image", None)
        if img is None:
            return
        img = img.convertedTo(QtGui.QImage.Format_RGBA8888).copy()
        if self.opts.get("checker", False):
            # tile 0 (empty word) = pink checkerboard: shows faces without a tile in the map (otherwise they are transparent,
            # as in the game's 2D picture — and that is how they looked in the web version)
            painter = QtGui.QPainter(img)
            for yy in range(0, TILE_PX, 8):
                for xx in range(0, TILE_PX, 8):
                    colour = QtGui.QColor(255, 0, 255) if ((xx // 8 + yy // 8) % 2 == 0) else QtGui.QColor(45, 0, 45)
                    painter.fillRect(xx, yy, 8, 8, colour)
            painter.end()
        if self.tex is not None:
            self.tex.destroy()
        self.tex = QtOpenGL.QOpenGLTexture(img)
        self.tex.setMinMagFilters(QtOpenGL.QOpenGLTexture.Filter.Linear, QtOpenGL.QOpenGLTexture.Filter.Nearest)
        self.tex.setWrapMode(QtOpenGL.QOpenGLTexture.WrapMode.ClampToEdge)
        self._atlas_dirty = False

    def _matrices(self, w, h, eye_override=None, target_override=None):
        fwd, _right, up = self.basis()
        proj = QtGui.QMatrix4x4()
        proj.scale(-1.0, 1.0, 1.0)  # the map's axes are left-handed: without it every sign reads backwards
        proj.perspective(self.opts["fov"], max(1, w) / max(1, h), 0.05, max(self.opts["far"] * 2.0, 400.0))
        view = QtGui.QMatrix4x4()
        eye = eye_override if eye_override is not None else self.cam
        target = target_override if target_override is not None else (self.cam + fwd)
        view.lookAt(QtGui.QVector3D(float(eye[0]), float(eye[1]), float(eye[2])),
                    QtGui.QVector3D(float(target[0]), float(target[1]), float(target[2])),
                    QtGui.QVector3D(float(up[0]), float(up[1]), float(up[2])))
        return proj * view

    def paintGL(self):
        w, h = max(1, self.width()), max(1, self.height())
        dpr = self.devicePixelRatioF()
        f = self.context().functions()
        f.glViewport(0, 0, int(w * dpr), int(h * dpr))
        f.glClearColor(0.07, 0.09, 0.12, 1.0)
        f.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT)
        if self.prog is None:
            return
        self._ensure_gl_objects()
        if getattr(self, "_atlas_dirty", False):
            self._upload_atlas()
        if getattr(self, "_pending", False):
            self._do_rebuild()
        mvp = self._matrices(w, h)
        self.vao.bind()
        prog = self.prog
        prog.bind()
        set_uniform(prog, "uViewProj", mvp)
        set_uniform(prog, "uEye", float(self.cam[0]), float(self.cam[1]), float(self.cam[2]))
        set_uniform(prog, "uLight", 0.42, 0.38, 0.82)
        set_uniform(prog, "uGamma", float(self.opts["gamma"]))
        set_uniform(prog, "uFog", 1.0 if self.opts["fog"] else 0.0)
        set_uniform(prog, "uFar", float(self.opts["far"]))
        set_uniform(prog, "uFogCol", 0.07, 0.09, 0.12)
        set_uniform(prog, "uTex", 0)
        if self.tex is not None:
            self.tex.bind(0)
        drawn = 0
        far = float(self.opts["far"]) + 48.0
        far2 = far * far
        fwd, right, up = self.basis()
        planes = frustum_planes(self.cam, fwd, right, up, self.opts["fov"], max(1, w) / max(1, h),
                                0.05, far)
        cx, cy, cz = float(self.cam[0]), float(self.cam[1]), float(self.cam[2])
        levels = self.opts["levels"]
        visible = []
        for chunk in self.chunks:
            if not levels[chunk[2]]:
                continue
            dx, dy, dz = chunk[3] - cx, chunk[4] - cy, chunk[5] - cz
            d2 = dx * dx + dy * dy + dz * dz
            reach = far2 + chunk[6] * chunk[6]
            if d2 > reach:
                continue
            if aabb_outside(chunk[7], chunk[8], planes):
                continue
            visible.append((d2, chunk))
        visible.sort(key=lambda item: item[0])
        for _d2, chunk in visible:
            self._draw_buffer(prog, chunk[0], chunk[1])
            drawn += chunk[1] // 6
        for chunk in self.edit_chunks:
            if not levels[chunk[2]]:
                continue
            self._draw_buffer(prog, chunk[0], chunk[1])

        # --- selection and spawn points ---
        ps = self.prog_solid
        ps.bind()
        set_uniform(ps, "uViewProj", mvp)
        f.glEnable(GL_BLEND)
        f.glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA)
        for sel in self.selection:
            pts = self._sel_quad(sel)
            if pts is None:
                continue
            set_uniform(ps, "uColor", 1.0, 0.72, 0.25, 0.45)
            self._draw_extra(ps, np.asarray(pts, dtype=np.float32).reshape(6, 3))
        for sx, sy, sz in self.spawns:
            set_uniform(ps, "uColor", 1.0, 0.25, 0.85, 0.9)
            pts = []
            for a, b in (((-0.35, 0), (0.35, 0)), ((0, -0.35), (0, 0.35))):
                pts += [(sx + a[0], sy + a[1], sz), (sx + b[0], sy + b[1], sz),
                        (sx + b[0], sy + b[1], sz + 4.0), (sx + b[0], sy + b[1], sz + 4.0),
                        (sx + a[0], sy + a[1], sz + 4.0), (sx + a[0], sy + a[1], sz)]
            self._draw_extra(ps, np.asarray(pts, dtype=np.float32))
        for low, high, colour in self.signals:
            set_uniform(ps, "uColor", *colour, 1.0)
            self._draw_extra(ps, box_geometry(low, high)[0])
        for low, high, colour, solid in self.boxes:
            sides, edges = box_geometry(low, high)
            if solid:
                f.glDepthMask(False)
                set_uniform(ps, "uColor", *colour, solid)
                self._draw_extra(ps, sides)
                f.glDepthMask(True)
            set_uniform(ps, "uColor", *colour, 1.0)
            self._draw_extra(ps, edges, GL_LINES)
            f.glDisable(GL_DEPTH_TEST)  # and faintly what stands behind something
            set_uniform(ps, "uColor", *colour, 0.25)
            self._draw_extra(ps, edges, GL_LINES)
            f.glEnable(GL_DEPTH_TEST)
        f.glDisable(GL_BLEND)

        self.drawn_faces = drawn
        self._frames += 1
        ms = self._last_tick.elapsed()
        if ms > 500:
            self.fps = self._frames * 1000.0 / ms
            self._frames = 0
            self._last_tick.restart()

    def _draw_buffer(self, prog, buf, n):
        buf.bind()
        prog.enableAttributeArray(0)
        prog.setAttributeBuffer(0, GL_FLOAT, 0, 3, 20)
        prog.enableAttributeArray(1)
        prog.setAttributeBuffer(1, GL_FLOAT, 12, 2, 20)
        self.context().functions().glDrawArrays(GL_TRIANGLES, 0, n)
        buf.release()

    def _draw_extra(self, prog, arr, kind=GL_TRIANGLES):
        self.extra_buf.bind()
        self.extra_buf.allocate(arr.tobytes(), arr.nbytes)
        prog.enableAttributeArray(0)
        prog.setAttributeBuffer(0, GL_FLOAT, 0, 3, 12)
        prog.disableAttributeArray(1)
        self.context().functions().glDrawArrays(kind, 0, arr.shape[0])
        self.extra_buf.release()

    def _sel_quad(self, sel):
        x, y, level, side = sel
        m = self.map
        i = m.block_at(x, y, level) if m else -1
        if i < 0:
            return None
        sb = m.slope[i] & 0xFC
        if side == SIDE_DIAG:
            if sb not in (0xB4, 0xB8, 0xBC, 0xC0):
                return None
            c = diag_face_corners(x, y, level, sb)
            cx = 0.5 * (c[0][0] + c[2][0])
            cy = 0.5 * (c[0][1] + c[2][1])
            nx, ny = (y + 0.5) - cy, -((x + 0.5) - cx)
            nl = math.hypot(nx, ny) or 1.0
            off = (nx / nl * 0.05, ny / nl * 0.05, 0.0)
        else:
            c = face_corners(x, y, level, side)
            if side == SIDE_UNDER:
                off = (0.0, 0.0, -0.05)
            elif side == SIDE_LID:
                off = (0.0, 0.0, 0.05)
            elif side == SIDE_DIAG:
                return None
            else:
                n = [(-1, 0, 0), (1, 0, 0), (0, -1, 0), (0, 1, 0)][side]
                off = (n[0] * 0.05, n[1] * 0.05, 0.0)
        c = [[p[0] + off[0], p[1] + off[1], p[2] + off[2]] for p in c]
        return [c[0], c[1], c[2], c[0], c[2], c[3]]

    # -- input ---------------------------------------------------------------------------------------------------------

    def keyPressEvent(self, ev):
        self.keys.add(ev.key())
        super().keyPressEvent(ev)

    def keyReleaseEvent(self, ev):
        self.keys.discard(ev.key())
        super().keyReleaseEvent(ev)

    def focusOutEvent(self, ev):
        self.keys.clear()
        super().focusOutEvent(ev)

    def step_camera(self, dt):
        fwd, right, _up = self.basis()
        k = self.keys
        fast = 4.0 if (QtCore.Qt.Key_Shift in k) else 1.0
        speed = self.opts["speed"] * fast * dt
        flat = np.array([fwd[0], fwd[1], fwd[2]])
        if QtCore.Qt.Key_W in k or QtCore.Qt.Key_Up in k:
            self.cam += flat * speed
        if QtCore.Qt.Key_S in k or QtCore.Qt.Key_Down in k:
            self.cam -= flat * speed
        if QtCore.Qt.Key_A in k or QtCore.Qt.Key_Left in k:
            self.cam -= right * speed
        if QtCore.Qt.Key_D in k or QtCore.Qt.Key_Right in k:
            self.cam += right * speed
        if QtCore.Qt.Key_E in k or QtCore.Qt.Key_PageUp in k:
            self.cam[2] += speed
        if QtCore.Qt.Key_Q in k or QtCore.Qt.Key_PageDown in k:
            self.cam[2] -= speed

    def mousePressEvent(self, ev):
        if ev.button() == QtCore.Qt.LeftButton:
            self._press = (ev.position().x(), ev.position().y())
            self._moved = 0.0

    def mouseMoveEvent(self, ev):
        if self._press is not None:
            dx = ev.position().x() - self._press[0]
            dy = ev.position().y() - self._press[1]
            self._press = (ev.position().x(), ev.position().y())
            if abs(dx) + abs(dy) > 0.0:
                self._moved += abs(dx) + abs(dy)
            if self._moved > 4.0:
                self.yaw += dx * 0.005
                self.pitch = max(-1.55, min(1.55, self.pitch - dy * 0.005))
                self.update()

    def mouseReleaseEvent(self, ev):
        if ev.button() == QtCore.Qt.LeftButton and self._press is not None:
            was_drag = self._moved > 4.0
            self._press = None
            if not was_drag:
                hit = self.pick_at(ev.position().x(), ev.position().y())
                add = bool(ev.modifiers() & QtCore.Qt.ShiftModifier)
                self.picked.emit((hit, add))

    def wheelEvent(self, ev):
        if ev.modifiers() & QtCore.Qt.ShiftModifier:
            self.opts["speed"] = max(1.0, min(80.0, self.opts["speed"] * (0.85 if ev.angleDelta().y() > 0 else 1.18)))
        else:
            self.cam[2] += (ev.angleDelta().y() / 120.0) * max(0.6, self.opts["speed"] * 0.2)
        self.update()

    # -- picking (DDA over cells) --------------------------------------------------------------------------------------

    def pick_at(self, px, py):
        if self.map is None:
            return None
        origin, d = self.screen_ray(px, py)
        return self.ray_pick(origin, d)

    def ray_pick(self, origin, d):
        m = self.map
        x, y, z = int(math.floor(origin[0])), int(math.floor(origin[1])), int(math.floor(origin[2]))
        step = [1 if d[i] > 0 else -1 for i in range(3)]
        tiny = 1e-9
        t_delta = [abs(1.0 / (d[i] if abs(d[i]) > tiny else tiny)) for i in range(3)]
        nxt = [x + 1 if d[0] > 0 else x, y + 1 if d[1] > 0 else y, z + 1 if d[2] > 0 else z]
        t_max = [(nxt[i] - origin[i]) / (d[i] if abs(d[i]) > tiny else tiny) for i in range(3)]
        t_max = [max(0.0, t) for t in t_max]

        def test(bx, by, bz, side):
            i = m.block_at(bx, by, bz)
            if i < 0:
                return None
            if side == SIDE_LID and (m.lid[i] & TILE_MASK) == 0 and not m.cell_is_air(bx, by, bz) \
                    and not self.opts.get("hidden_only") and not self.opts.get("gaps_only"):
                return (bx, by, bz, side)   # a lid without a tile: invisible in 2D, but it can be clicked
            if not face_visible(m, i, side, self.opts):
                return None
            return (bx, by, bz, side)

        for _ in range(6000):
            if t_max[0] < t_max[1] and t_max[0] < t_max[2]:
                if step[0] > 0:
                    hit = test(x, y, z, SIDE_RIGHT) or test(x + 1, y, z, SIDE_LEFT)
                else:
                    hit = test(x, y, z, SIDE_LEFT) or test(x - 1, y, z, SIDE_RIGHT)
                if hit:
                    return hit
                x += step[0]
                t_max[0] += t_delta[0]
            elif t_max[1] < t_max[2]:
                if step[1] > 0:
                    hit = test(x, y, z, SIDE_BOTTOM) or test(x, y + 1, z, SIDE_TOP)
                else:
                    hit = test(x, y, z, SIDE_TOP) or test(x, y - 1, z, SIDE_BOTTOM)
                if hit:
                    return hit
                y += step[1]
                t_max[1] += t_delta[1]
            else:
                if step[2] > 0:
                    hit = test(x, y, z + 1, SIDE_UNDER)
                else:
                    hit = test(x, y, z - 1, SIDE_LID)
                if hit:
                    return hit
                z += step[2]
                t_max[2] += t_delta[2]
            if z < -1 or (step[2] > 0 and z > 8):
                return None
            if step[0] < 0 and x < 0 or step[0] > 0 and x > 255:
                return None
            if step[1] < 0 and y < 0 or step[1] > 0 and y > 255:
                return None
        return None


# =====================================================================================================================
#  Model viewer (GLB from assets/models) — a separate entry in the File menu
# =====================================================================================================================

# =====================================================================================================================
#  Tile palette and the editor window
# =====================================================================================================================


class PaletteWidget(QtWidgets.QWidget):
    tileChosen = QtCore.Signal(int)
    tileActivated = QtCore.Signal(int)

    def __init__(self, parent=None):
        super().__init__(parent)
        self.image = None
        self.selected = 1
        self.cell = 52
        self.label_h = 14
        self.cols = 16
        self.setMinimumSize(self.cols * self.cell, self.cell + self.label_h)
        self.setSizePolicy(QtWidgets.QSizePolicy.Preferred, QtWidgets.QSizePolicy.Fixed)

    def set_image(self, image):
        self.image = image
        self.update()

    def set_selected(self, tile):
        self.selected = tile
        self.update()

    def row_height(self):
        return self.cell + self.label_h

    def paintEvent(self, _ev):
        painter = QtGui.QPainter(self)
        painter.fillRect(self.rect(), QtGui.QColor(12, 16, 22))
        if self.image is None:
            return
        vis = self.visibleRegion().boundingRect()
        row_h = self.row_height()
        first_row = max(0, vis.top() // row_h)
        last_row = min(63, vis.bottom() // row_h + 1)
        for row in range(first_row, last_row + 1):
            for col in range(self.cols):
                t = row * self.cols + col
                if t < 1 or t > 1023:
                    continue
                cx, cy = col * self.cell, row * row_h
                sx, sy = (t % ATLAS_COLS) * TILE_PX, (t // ATLAS_COLS) * TILE_PX
                painter.fillRect(cx + 1, cy + 1, self.cell - 2, self.cell - 2, QtGui.QColor(26, 33, 43))
                painter.drawImage(QtCore.QRectF(cx + 2, cy + 2, self.cell - 4, self.cell - 4), self.image,
                                  QtCore.QRectF(sx, sy, TILE_PX, TILE_PX))
                painter.setPen(QtGui.QColor(139, 151, 168))
                painter.drawText(QtCore.QRectF(cx, cy + self.cell - 2, self.cell, self.label_h),
                                 QtCore.Qt.AlignHCenter | QtCore.Qt.AlignVCenter, str(t))
                if t == self.selected:
                    painter.setPen(QtGui.QPen(QtGui.QColor(255, 179, 71), 2))
                    painter.drawRect(cx + 1, cy + 1, self.cell - 3, self.cell - 3)

    def sizeHint(self):
        return QtCore.QSize(self.cols * self.cell, 64 * self.row_height())

    def tile_at(self, pos):
        row_h = self.row_height()
        col, row = pos.x() // self.cell, pos.y() // row_h
        if col < 0 or col >= self.cols or row < 0 or row >= 64:
            return 0
        t = row * self.cols + col
        return t if 1 <= t <= 1023 else 0

    def mousePressEvent(self, ev):
        t = self.tile_at(ev.position().toPoint())
        if t:
            self.set_selected(t)
            self.tileChosen.emit(t)

    def mouseDoubleClickEvent(self, ev):
        t = self.tile_at(ev.position().toPoint())
        if t:
            self.set_selected(t)
            self.tileChosen.emit(t)
            self.tileActivated.emit(t)


def mode_rotate(mode):
    """Rotates a tile by a quarter turn (bits 14-15 of the word; bit 13 is the mirror)."""
    return (mode & 1) | ((((mode >> 1) + 1) % 4) << 1)


def nearest_lid_tiles(m, level):
    """Every cell of a level -> the tile of the nearest lid drawn at that level (a multi-source BFS out of the
    cells whose lid has a tile). A fill on a wide bridge deck or under a roof gets the road or pavement beside it,
    instead of the map's most common lid tile, which is a green field tile and reads as a stain on a street."""
    cached = m._nearest_lid.get(level)
    if cached is not None:
        return cached
    tile = {}
    queue = collections.deque()
    for y in range(256):
        for x in range(256):
            i = m.block_at(x, y, level)
            if i >= 0 and (m.lid[i] & TILE_MASK) != 0:
                tile[(x, y)] = m.lid[i] & TILE_MASK
                queue.append((x, y))
    while queue:
        x, y = queue.popleft()
        t = tile[(x, y)]
        for dx, dy in NEIGHBOUR:
            nx, ny = x + dx, y + dy
            if 0 <= nx < 256 and 0 <= ny < 256 and (nx, ny) not in tile:
                tile[(nx, ny)] = t
                queue.append((nx, ny))
    m._nearest_lid[level] = tile
    return tile


def suggestion_ceiling(m, hit):
    """A tile from the ceiling above the picked face: (tile, mode, description) or None."""
    x, y, level, side = hit
    if side in (SIDE_LEFT, SIDE_RIGHT, SIDE_TOP, SIDE_BOTTOM):
        nx, ny = x + NEIGHBOUR[side][0], y + NEIGHBOUR[side][1]
        cands = [(nx, ny, level + 1), (x, y, level + 1), (x, y, level), (nx, ny, level)]
    elif side == SIDE_DIAG:
        cands = [(x, y, level + 1), (x, y, level)]
    elif side == SIDE_UNDER:
        cands = [(x, y, level)]  # an underside takes the tile of its own lid
    else:
        cands = [(x, y, level + 1), (x, y, level - 1)]
    for cx, cy, lv in cands:
        i = m.block_at(cx, cy, lv)
        if i >= 0 and (m.lid[i] & TILE_MASK) != 0:
            w = m.lid[i]
            return w & TILE_MASK, (w >> 13) & 7, "ceiling %d,%d,%d" % (cx, cy, lv)
    return None


def suggestion_smart(m, hit):
    """Smart fill-in: another wall of this block, then the neighbour on the other side, then the ceiling, last
    the map's most common wall tile. Returns (tile, mode, description)."""
    x, y, level, side = hit
    i = m.block_at(x, y, level)
    if side in (SIDE_LID, SIDE_UNDER):
        # a surface: its own lid, then the lids of neighbours in the same plane (it is the same surface)
        if i >= 0 and (m.lid[i] & TILE_MASK) != 0:
            return m.lid[i] & TILE_MASK, (m.lid[i] >> 13) & 7, "lid of this block"
        votes = {}
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            j = m.block_at(x + dx, y + dy, level)
            if j >= 0 and (m.lid[j] & TILE_MASK) != 0:
                key = (m.lid[j] & TILE_MASK, (m.lid[j] >> 13) & 7)
                votes[key] = votes.get(key, 0) + 1
        if votes:
            best = max(votes, key=lambda k: votes[k])
            return best[0], best[1], "neighbouring lid in the same plane"
        votes = {}
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1), (2, 0), (-2, 0), (0, 2), (0, -2),
                       (3, 0), (-3, 0), (0, 3), (0, -3)):
            j = m.block_at(x + dx, y + dy, level)
            if j >= 0 and (m.lid[j] & TILE_MASK) != 0:
                key = (m.lid[j] & TILE_MASK, (m.lid[j] >> 13) & 7)
                votes[key] = votes.get(key, 0) + 1
        if votes:
            best = max(votes, key=lambda k: votes[k])
            return best[0], best[1], "nearby lid (2 cells)"
        near = nearest_lid_tiles(m, level).get((x, y), 0)
        if near:
            return near, 0, "nearest painted lid on this level"
        return m.common_lid_tile(), 0, "most common lid tile of the map"
    if i >= 0:
        for other in range(4):
            w = m.word(i, other)
            if (w & (BIT_WALL | BIT_BULLET)) != 0 and (w & TILE_MASK) != 0 and other != side:
                return w & TILE_MASK, (w >> 13) & 7, "another wall of this block"
        if (m.lid[i] & TILE_MASK) != 0:
            w = m.lid[i]
            return w & TILE_MASK, (w >> 13) & 7, "lid of this block"
    if side in (SIDE_LEFT, SIDE_RIGHT, SIDE_TOP, SIDE_BOTTOM):
        # the same facade first: a wall in the same row (up to 8 cells either way)
        steps = ((0, 1), (0, -1)) if side in (SIDE_LEFT, SIDE_RIGHT) else ((1, 0), (-1, 0))
        for dist in range(1, 9):
            for dx, dy in steps:
                j = m.block_at(x + dx * dist, y + dy * dist, level)
                if j >= 0:
                    w = m.word(j, side)
                    if (w & TILE_MASK) != 0:
                        return w & TILE_MASK, (w >> 13) & 7, "nearby wall in the same row"
    if side in (SIDE_LEFT, SIDE_RIGHT, SIDE_TOP, SIDE_BOTTOM):
        nx, ny = x + NEIGHBOUR[side][0], y + NEIGHBOUR[side][1]
        j = m.block_at(nx, ny, level)
        if j >= 0:
            w = m.word(j, side ^ 1)
            if (w & TILE_MASK) != 0:
                return w & TILE_MASK, (w >> 13) & 7, "neighbour %d,%d" % (nx, ny)
    c = suggestion_ceiling(m, hit)
    if c is not None:
        return c
    return m.common_wall_tile(), 0, "most common wall tile of the map"


class EditorWindow(QtWidgets.QMainWindow):
    models_wanted = QtCore.Signal()  # "Model viewer" in the editor embedded in the SDK
    opened = QtCore.Signal()  # another map is shown

    def __init__(self, args, embedded=False):
        super().__init__()
        self.args = args
        self.embedded = embedded
        self.game_root = _gamedata.game_dir(args.data)
        self.data_dir = os.path.join(self.game_root, "data")
        self.maps = list_maps(self.data_dir)
        self.map_name = args.map or ("bil" if "bil" in self.maps else (self.maps[0] if self.maps else None))
        self.map = None
        self.edits = {}
        self.rule = {}
        self.edits_path = None
        self.selection = []
        self.undo_stack = []
        self.redo_stack = []
        self.clipboard = None
        self.eyedropper = False
        self.tile_src = "palette"  # where the tile came from: goes into the edits file
        self.spawn_points = []
        self._tick_count = 0
        self.gaps = []
        self.recent = []
        self.gap_counts = {k: 0 for k in GAP_KINDS}
        self.gap_rows = []
        self._gap_cam = np.zeros(3)
        # Another panel that works on the same view, such as the SDK's block editor. While `tool.active()` it gets the clicks,
        # `tool.picked(hit, add)`, and the keys, `tool.command(name)`: undo, redo, copy, paste, apply, remove, eyedropper, find.
        self.tool = None
        self._settle = QtCore.QTimer(self)
        self._settle.setSingleShot(True)
        self._settle.setInterval(700)
        self._settle.timeout.connect(self.settle)

        self.view = MapView(self)
        self.setCentralWidget(self.view)
        self.view.picked.connect(self.on_picked)

        self._build_menu()
        self._build_panel()
        self.status_map = QtWidgets.QLabel("—")
        self.status_cam = QtWidgets.QLabel("—")
        self.status_count = QtWidgets.QLabel("—")
        self.status_fps = QtWidgets.QLabel("—")
        self.status_gaps = QtWidgets.QLabel("")
        self.status_msg = QtWidgets.QLabel("")
        for lbl in (self.status_map, self.status_cam, self.status_count, self.status_fps, self.status_gaps,
                    self.status_msg):
            self.statusBar().addWidget(lbl, 0 if lbl is not self.status_msg else 1)
        self.resize(1480, 900)

        self.timer = QtCore.QTimer(self)
        self.timer.timeout.connect(self._tick)
        self.timer.start(16)
        self._clock = QtCore.QElapsedTimer()
        self._clock.start()

        if embedded:
            pass  # the SDK chooses the map
        elif self.map_name:
            self.open_map(self.map_name)
        else:
            self.msg("No .gmp files in %s" % self.data_dir)

    # -- menu ----------------------------------------------------------------------------------------------------------

    def _build_menu(self):
        bar = self.menuBar()
        m_file = bar.addMenu("File")
        act = m_file.addAction("Open map…")
        act.setShortcut(QtGui.QKeySequence("Ctrl+O"))
        act.triggered.connect(self.choose_map)
        self.act_save = m_file.addAction("Save edits")
        self.act_save.setShortcut(QtGui.QKeySequence("Ctrl+S"))
        self.act_save.triggered.connect(lambda: self.save_edits(True))
        act = m_file.addAction("Load edits from file")
        act.triggered.connect(self.reload_edits)
        act = m_file.addAction("Export report (JSON)…")
        act.triggered.connect(self.export_report)
        m_file.addSeparator()
        act = m_file.addAction("Model viewer…")
        act.setShortcut(QtGui.QKeySequence("Ctrl+M"))
        act.triggered.connect(self.open_model_viewer)
        if not self.embedded:
            m_file.addSeparator()
            act = m_file.addAction("Quit")
            act.setShortcut(QtGui.QKeySequence("Ctrl+Q"))
            act.triggered.connect(self.close)

        m_edit = bar.addMenu("Edit")
        act = m_edit.addAction("Undo")
        act.setShortcut(QtGui.QKeySequence("Ctrl+Z"))
        act.triggered.connect(self.undo)
        act = m_edit.addAction("Redo")
        act.setShortcut(QtGui.QKeySequence("Ctrl+Y"))
        act.triggered.connect(self.redo)
        m_edit.addSeparator()
        act = m_edit.addAction("Apply tile")
        act.setShortcut(QtGui.QKeySequence("Return"))
        act.triggered.connect(self.apply_to_selection)
        act = m_edit.addAction("Remove edit")
        act.setShortcut(QtGui.QKeySequence("Delete"))
        act.triggered.connect(self.remove_from_selection)
        act = m_edit.addAction("Rotate tile by 90°")
        act.setShortcut(QtGui.QKeySequence("R"))
        act.triggered.connect(lambda: self.transform_selection("rotate"))
        act = m_edit.addAction("Mirror")
        act.setShortcut(QtGui.QKeySequence("L"))
        act.triggered.connect(lambda: self.transform_selection("mirror"))
        m_edit.addSeparator()
        act = m_edit.addAction("Copy tile")
        act.setShortcut(QtGui.QKeySequence("Ctrl+C"))
        act.triggered.connect(self.copy_tile)
        act = m_edit.addAction("Paste tile")
        act.setShortcut(QtGui.QKeySequence("Ctrl+V"))
        act.triggered.connect(self.paste_tile)
        m_edit.addSeparator()
        act = m_edit.addAction("Eyedropper: take a tile from the map (I)")
        act.setShortcut(QtGui.QKeySequence("I"))
        act.triggered.connect(lambda: self.set_eyedropper(True))
        m_edit.addSeparator()
        act = m_edit.addAction("Bucket fill: repeat over the wall / surface")
        act.setShortcut(QtGui.QKeySequence("B"))
        act.triggered.connect(self.bucket_fill)
        act = m_edit.addAction("Smart tile")
        act.setShortcut(QtGui.QKeySequence("Z"))
        act.triggered.connect(self.tile_smart)
        act = m_edit.addAction("Tile from ceiling")
        act.setShortcut(QtGui.QKeySequence("C"))
        act.triggered.connect(self.tile_from_ceiling)
        m_edit.addSeparator()
        act = m_edit.addAction("Next gap (not seen by top-down)")
        act.setShortcut(QtGui.QKeySequence("N"))
        act.triggered.connect(lambda: self.gap_next(1))
        act = m_edit.addAction("Fill gaps (not seen by top-down)…")
        act.triggered.connect(self.gap_fill)
        act = m_edit.addAction("Recount gaps")
        act.triggered.connect(self.refresh_gaps)
        m_edit.addSeparator()
        act = m_edit.addAction("Fill empty collision walls (smart)…")
        act.triggered.connect(self.auto_fill_collision_walls)
        act = m_edit.addAction("Clear all edits…")
        act.triggered.connect(self.clear_edits)

        m_view = bar.addMenu("View")
        self.level_actions = []
        sub = m_view.addMenu("Levels")
        for lv in range(8):
            a = sub.addAction("Level %d" % lv)
            a.setCheckable(True)
            a.setChecked(True)
            a.setShortcut(QtGui.QKeySequence(str(lv + 1)))
            a.triggered.connect(lambda _=False, l=lv: self.toggle_level(l))
            self.level_actions.append(a)
        m_view.addSeparator()
        for label, yaw, pitch in (("Isometric", 0.78, -0.62), ("From above", math.pi, -1.55), ("Street level", 0.0, -0.05)):
            a = m_view.addAction(label)
            a.triggered.connect(lambda _=False, y=yaw, p=pitch: self.set_view(y, p))
        act = m_view.addAction("Go to spawn point")
        act.triggered.connect(self.goto_spawn)
        act = m_view.addAction("Go to picked face")
        act.setShortcut(QtGui.QKeySequence("F"))
        act.triggered.connect(self.goto_pick)
        m_view.addSeparator()
        self.act_empty = m_view.addAction("Only faces without texture")
        self.act_empty.setCheckable(True)
        self.act_empty.triggered.connect(self.options_changed)
        self.act_xray = m_view.addAction("X-ray (faces inside solids)")
        self.act_xray.setCheckable(True)
        self.act_xray.triggered.connect(self.options_changed)
        self.act_under = m_view.addAction("Undersides of lids (bridges from below)")
        self.act_under.setCheckable(True)
        self.act_under.setChecked(True)
        self.act_under.triggered.connect(self.options_changed)
        self.act_hidden = m_view.addAction("Only what top-down does not see")
        self.act_hidden.setCheckable(True)
        self.act_hidden.setShortcut(QtGui.QKeySequence("H"))
        self.act_hidden.triggered.connect(self.options_changed)
        self.act_gaps = m_view.addAction("Only gaps (unseen, without texture)")
        self.act_gaps.setCheckable(True)
        self.act_gaps.setShortcut(QtGui.QKeySequence("G"))
        self.act_gaps.triggered.connect(self.options_changed)
        self.act_checker = m_view.addAction("Checkerboard on faces without a tile (gaps)")
        self.act_checker.setCheckable(True)
        self.act_checker.setChecked(False)
        self.act_checker.setShortcut(QtGui.QKeySequence("T"))
        self.act_checker.triggered.connect(self.options_changed)
        self.act_fog = m_view.addAction("Fog")
        self.act_fog.setCheckable(True)
        self.act_fog.setChecked(True)
        self.act_fog.triggered.connect(self.options_changed)

        m_opts = bar.addMenu("Options")
        act = m_opts.addAction("View settings…")
        act.triggered.connect(self.edit_options)

        m_help = bar.addMenu("Help")
        act = m_help.addAction("Keyboard shortcuts")
        act.triggered.connect(self.show_shortcuts)
        act = m_help.addAction("About the editor")
        act.triggered.connect(self.show_about)

    # -- side panel ----------------------------------------------------------------------------------------------------

    def _build_panel(self):
        dock = self.paint_dock = QtWidgets.QDockWidget("Edit", self)
        dock.setAllowedAreas(QtCore.Qt.RightDockWidgetArea | QtCore.Qt.LeftDockWidgetArea)
        dock.setMinimumWidth(330)
        panel = QtWidgets.QWidget(dock)
        lay = QtWidgets.QVBoxLayout(panel)
        lay.setContentsMargins(6, 6, 6, 6)

        self.info = QtWidgets.QLabel("Click the map to pick a face (Shift+click = multiple selection).")
        self.info.setWordWrap(True)
        self.info.setMinimumHeight(104)
        self.info.setFont(QtGui.QFontDatabase.systemFont(QtGui.QFontDatabase.FixedFont))
        lay.addWidget(self.info)

        row = QtWidgets.QHBoxLayout()
        row.addWidget(QtWidgets.QLabel("Tile"))
        self.tile_spin = QtWidgets.QSpinBox()
        self.tile_spin.setRange(0, 1023)
        self.tile_spin.setValue(1)
        row.addWidget(self.tile_spin)
        row.addWidget(QtWidgets.QLabel("Rotation"))
        self.mode_combo = QtWidgets.QComboBox()
        for m in range(8):
            self.mode_combo.addItem(str(m), m)
        row.addWidget(self.mode_combo)
        lay.addLayout(row)

        row = QtWidgets.QHBoxLayout()
        self.chk_wall = QtWidgets.QCheckBox("wall")
        self.chk_bullet = QtWidgets.QCheckBox("bullet")
        self.chk_flat = QtWidgets.QCheckBox("flat")
        for c in (self.chk_wall, self.chk_bullet, self.chk_flat):
            row.addWidget(c)
        lay.addLayout(row)

        grid = QtWidgets.QGridLayout()
        self.btn_apply = QtWidgets.QPushButton("Apply")
        self.btn_remove = QtWidgets.QPushButton("Remove edit")
        self.btn_ceil = QtWidgets.QPushButton("From ceiling")
        self.btn_smart = QtWidgets.QPushButton("Smart")
        self.btn_rot = QtWidgets.QPushButton("Rotate 90°")
        self.btn_mirror = QtWidgets.QPushButton("Mirror")
        self.btn_copy = QtWidgets.QPushButton("Copy")
        self.btn_paste = QtWidgets.QPushButton("Paste")
        self.btn_eyedrop = QtWidgets.QPushButton("Eyedropper: take from map")
        self.btn_eyedrop.setCheckable(True)
        for i, b in enumerate((self.btn_apply, self.btn_remove, self.btn_ceil, self.btn_smart, self.btn_rot,
                               self.btn_mirror, self.btn_copy, self.btn_paste)):
            grid.addWidget(b, i // 2, i % 2)
        lay.addLayout(grid)
        lay.addWidget(self.btn_eyedrop)
        self.btn_apply.clicked.connect(self.apply_to_selection)
        self.btn_remove.clicked.connect(self.remove_from_selection)
        self.btn_ceil.clicked.connect(self.tile_from_ceiling)
        self.btn_smart.clicked.connect(self.tile_smart)
        self.btn_rot.clicked.connect(lambda: self.transform_selection("rotate"))
        self.btn_mirror.clicked.connect(lambda: self.transform_selection("mirror"))
        self.btn_copy.clicked.connect(self.copy_tile)
        self.btn_paste.clicked.connect(self.paste_tile)
        self.btn_eyedrop.toggled.connect(self.set_eyedropper)

        lay.addWidget(QtWidgets.QLabel("Selection"))
        self.sel_list = QtWidgets.QListWidget()
        self.sel_list.setMaximumHeight(110)
        self.sel_list.itemClicked.connect(self._selection_clicked)
        lay.addWidget(self.sel_list)

        lay.addWidget(QtWidgets.QLabel("Map edits"))
        self.edit_list = QtWidgets.QListWidget()
        self.edit_list.setMaximumHeight(130)
        self.edit_list.itemClicked.connect(self._edit_clicked)
        lay.addWidget(self.edit_list)

        lay.addWidget(QtWidgets.QLabel("Gaps — what top-down does not see"))
        self.gap_label = QtWidgets.QLabel("—")
        self.gap_label.setWordWrap(True)
        lay.addWidget(self.gap_label)
        gap_row = QtWidgets.QHBoxLayout()
        self.btn_gap_next = QtWidgets.QPushButton("Next gap (N)")
        self.btn_gap_fill = QtWidgets.QPushButton("Fill…")
        gap_row.addWidget(self.btn_gap_next)
        gap_row.addWidget(self.btn_gap_fill)
        lay.addLayout(gap_row)
        self.gap_kind = QtWidgets.QComboBox()
        for label, kind in (("all gaps", None), ("walls", "wall"), ("undersides", "under"), ("diagonals", "diag")):
            self.gap_kind.addItem(label, kind)
        self.gap_kind.currentIndexChanged.connect(lambda _i: self.refresh_gap_list())
        lay.addWidget(self.gap_kind)
        self.gap_list = QtWidgets.QListWidget()
        self.gap_list.setMaximumHeight(140)
        self.gap_list.itemClicked.connect(self._gap_clicked)
        lay.addWidget(self.gap_list)
        self.btn_gap_next.clicked.connect(lambda: self.gap_next(1))
        self.btn_gap_fill.clicked.connect(self.gap_fill)

        lay.addWidget(QtWidgets.QLabel("Recent tiles"))
        self.recent_list = QtWidgets.QListWidget()
        self.recent_list.setViewMode(QtWidgets.QListWidget.IconMode)
        self.recent_list.setFlow(QtWidgets.QListWidget.LeftToRight)
        self.recent_list.setResizeMode(QtWidgets.QListWidget.Adjust)
        self.recent_list.setIconSize(QtCore.QSize(44, 44))
        self.recent_list.setFixedHeight(66)
        self.recent_list.setSpacing(2)
        self.recent_list.itemClicked.connect(self._recent_clicked)
        lay.addWidget(self.recent_list)

        pal_hdr = QtWidgets.QHBoxLayout()
        pal_hdr.addWidget(QtWidgets.QLabel("Tile palette"))
        self.palette_search = QtWidgets.QLineEdit()
        self.palette_search.setPlaceholderText("tile number…")
        self.palette_search.setMaximumWidth(120)
        pal_hdr.addWidget(self.palette_search)
        lay.addLayout(pal_hdr)
        self.palette = PaletteWidget()
        self.palette.tileChosen.connect(self._palette_chosen)
        self.palette.tileActivated.connect(lambda _t: self.apply_to_selection())
        self.palette_scroll = QtWidgets.QScrollArea()
        self.palette_scroll.setWidget(self.palette)
        self.palette_scroll.setWidgetResizable(False)
        self.palette_scroll.setMinimumHeight(180)
        lay.addWidget(self.palette_scroll, 1)
        self.palette_search.editingFinished.connect(self._palette_search)

        scroll = QtWidgets.QScrollArea()
        scroll.setWidgetResizable(True)
        scroll.setWidget(panel)
        dock.setWidget(scroll)
        self.addDockWidget(QtCore.Qt.RightDockWidgetArea, dock)
        scroll.setMinimumWidth(340)

    # -- opening a map -------------------------------------------------------------------------------------------------

    def choose_map(self):
        name, ok = QtWidgets.QInputDialog.getItem(self, "Open map", "Map:", self.maps,
                                                  self.maps.index(self.map_name) if self.map_name in self.maps else 0,
                                                  False)
        if ok and name:
            self.open_map(name)

    def open_map(self, name):
        """A map from the game data."""
        try:
            style, script = resolve_map(self.data_dir, name)
        except Exception as error:
            QtWidgets.QMessageBox.critical(self, "Could not open the map", str(error))
            return False
        edits = self.args.edits if (self.args.edits and name == (self.args.map or self.map_name)) \
            else os.path.join(self.data_dir, "facefills_%s.csv" % name)
        return self.open_level(name, find_file(self.data_dir, name + ".gmp"), style, script, edits,
                               getattr(self.args, "mesh", None) or find_file(self.data_dir, "mesh3d_%s.csv" % name))

    def open_level(self, name, gmp, style, script, edits_path, mesh_path=None, mapfile=None):
        """A map from anywhere, in a style from the game data; painted faces go to `edits_path`. `mapfile`: the map as it is
        now, when that is not what the file says. -> did it work"""
        try:
            sty_path = find_file(self.data_dir, style + ".sty")
            atlas = ensure_atlas(style, name, script, self.game_root, sty_path=sty_path,
                                 rebuild=self.args.rebuild_atlas, log_func=lambda *_a: None)
            m = MapData(gmp, mapfile)
        except Exception as error:
            QtWidgets.QMessageBox.critical(self, "Could not open the map", str(error))
            return False
        self._settle.stop()
        self.map = m
        self.map_name = name
        self.style = style
        self.view.opts["gone"] = None
        self.view.boxes = []
        self.spawn_points = read_spawns(script)
        self.edits_path = edits_path
        self.rule = {(e["x"], e["y"], e["level"], e["side"]): e
                     for e in auto_fill(m, style_alpha(self.data_dir, style))}
        self.load_edits()
        self.selection = []
        self.undo_stack = []
        self.redo_stack = []
        img = QtGui.QImage(atlas)
        if img.isNull():
            QtWidgets.QMessageBox.critical(self, "Tile atlas", "Could not load %s" % atlas)
            return False
        self.view.set_atlas_image(img)
        self.palette.set_image(img)
        self.recent = []
        self._fill_recent()
        self.mesh_path = mesh_path if mesh_path and os.path.exists(mesh_path) else None
        if self.mesh_path:
            try:
                if getattr(self, "_mesh_loaded", None) != self.mesh_path:
                    self._mesh_loaded = self.mesh_path
                    self._mesh_verts = load_tridump(self.mesh_path)
                self.view.game_mesh = self._mesh_verts
            except Exception as error:
                self.view.game_mesh = None
                self.msg("The mesh from the game did not load (%s) — using the editor's geometry" % error)
        else:
            self.view.game_mesh = None
        self.view.set_map(self.map, self.edits, self.resolve_spawns())
        self.setWindowTitle("reG2-3D — map editor: %s" % name)
        self.act_under.setChecked(self.view.opts["under"])
        self.act_empty.setChecked(self.view.opts["empty"])
        self.act_xray.setChecked(self.view.opts["xray"])
        self.act_fog.setChecked(self.view.opts["fog"])
        self.refresh_edit_list()
        self.refresh_selection()
        self.refresh_gaps()
        self.status_map.setText("%s · style %s · %s blocks · edits: %s" % (name, style, m.count, self.edits_path))
        self.msg("Loaded %s: %d blocks, %d edits, %d spawn points, %d gaps, geometry: %s" %
                 (name, m.count, len(self.edits), len(self.spawn_points), len(self.gaps),
                  ("from the game (%s)" % os.path.basename(self.mesh_path)) if self.view.game_mesh is not None
                  else "from the editor (shapes)"))
        self.opened.emit()
        return True

    def show_blocks(self, mapfile, cells, gone=None):
        """The blocks of `cells` {(x, y)} are others now: draws them at once, and soon after what the whole map is needed for.
        `gone`: the cells (x, y, level) that lost their block."""
        self.map = self.view.map = MapData(self.map.path, mapfile)
        self.view.opts["gone"] = gone
        touched = {(x + dx, y + dy) for x, y in cells for dx, dy in ((0, 0), *NEIGHBOUR)}
        self.view.rebuild({(y >> 5, x >> 5) for x, y in touched if 0 <= x < 256 and 0 <= y < 256})
        self.selection = [hit for hit in self.selection if self.map.block_at(*hit[:3]) >= 0]
        self.view.selection = list(self.selection)
        self._settle.start()

    def settle(self):
        """After `show_blocks`: the faces the game's rule paints, the gaps, the spawn points on the ground of now."""
        self._settle.stop()
        if self.map is None:
            return
        self.rule = {(e["x"], e["y"], e["level"], e["side"]): e
                     for e in auto_fill(self.map, style_alpha(self.data_dir, self.style))}
        self.load_edits()
        self.undo_stack, self.redo_stack = [], []  # they hold the faces of the map before
        self.view.edits = self.edits
        self.view.spawns = self.resolve_spawns()
        self.view.signals = traffic_signals(self.map)
        self.refresh_edit_list()
        self.refresh_selection()
        self.refresh_gaps()
        self.view.rebuild()

    def to_tool(self, command):
        """Whether another panel took the command, see `tool`."""
        return self.tool is not None and self.tool.active() and self.tool.command(command) is not False

    def resolve_spawns(self):
        """Spawn points from the .scr as positions in cells; a 'ground' z (large) takes the ground from the map."""
        out = []
        if self.map is None:
            return out
        for s in self.spawn_points:
            z = s["z"] if 0.0 <= s["z"] < 8.0 else None
            if z is None:
                cx, cy = int(math.floor(s["x"])), int(math.floor(s["y"]))
                for lv in range(0, 5):
                    i = self.map.block_at(cx, cy, lv)
                    if i >= 0 and (self.map.lid[i] & TILE_MASK) != 0:
                        z = lv + 1.0
                        break
            if z is None:
                z = 1.0
            out.append((s["x"], s["y"], z))
        return out

    # -- picking and edits ---------------------------------------------------------------------------------------------

    def on_picked(self, payload):
        hit, add = payload
        if self.tool is not None and self.tool.active():
            self.tool.picked(hit, add)
            return
        if self.eyedropper:
            self.set_eyedropper(False)
            if hit is not None:
                w = self.current_word(hit)
                tile = w & TILE_MASK
                if tile:
                    self.tile_src = "picked"
                    self.tile_spin.setValue(tile)
                    self.mode_combo.setCurrentIndex((w >> 13) & 7)
                    self.palette.set_selected(tile)
                    self.msg("Eyedropper: tile %d (mode %d) from %s" % (tile, (w >> 13) & 7, self._hit_text(hit)))
                else:
                    self.msg("This face has no tile in the map")
            return
        if hit is None:
            if not add:
                self.selection = []
        elif add:
            if hit in self.selection:
                self.selection.remove(hit)
            else:
                self.selection.append(hit)
        else:
            self.selection = [hit]
        self.refresh_selection()

    def _hit_text(self, hit):
        x, y, level, side = hit
        return "%d,%d lvl %d %s" % (x, y, level, SIDE_SHORT[side])

    def current_word(self, hit):
        e = self.edits.get(hit)
        if e is not None:
            return e["word"]
        x, y, level, side = hit
        i = self.map.block_at(x, y, level)
        if i < 0:
            return 0
        if side in (SIDE_LID, SIDE_UNDER):
            return self.map.lid[i]
        if side == SIDE_DIAG:
            sb = self.map.slope[i] & 0xFC
            return diag_word_block(self.map, i, sb) if sb in (0xB4, 0xB8, 0xBC, 0xC0) else 0
        return self.map.word(i, side)

    def refresh_selection(self):
        self.view.selection = list(self.selection)
        self.view.update()
        self.sel_list.clear()
        for hit in self.selection:
            self.sel_list.addItem(self._hit_text(hit))
        if not self.selection:
            self.info.setText("Click the map to pick a face (Shift+click = multiple selection).")
            return
        hit = self.selection[-1]
        x, y, level, side = hit
        i = self.map.block_at(x, y, level)
        w = self.current_word(hit)
        e = self.edits.get(hit)
        shape = block_shape(self.map.slope[i]) if i >= 0 else "?"
        lines = ["cell     x %d  y %d  level %d" % (x, y, level),
                 "face     %s" % SIDE_NAMES[side],
                 "word     0x%04x  tile %d  mode %d" % (w, w & TILE_MASK, (w >> 13) & 7),
                 "flags    wall %d  bullet %d  flat %d" % (1 if w & BIT_WALL else 0, 1 if w & BIT_BULLET else 0,
                                                          1 if w & BIT_FLAT else 0),
                 "shape    %s (0x%02x)" % (shape, self.map.slope[i] if i >= 0 else 0),
                 ("EDIT     tile %d  0x%04x" % (e["tile"], e["word"])) if e else "no edit"]
        if i >= 0:
            lines.append("top-down %s" % ("SEES this face (2D will change)" if topdown_sees(self.map, i, side)
                                          else "does not see it — safe to paint"))
        if len(self.selection) > 1:
            lines.insert(0, "%d faces selected (last:)" % len(self.selection))
        self.info.setText("\n".join(lines))
        self.tile_spin.setValue(w & TILE_MASK)
        self.mode_combo.setCurrentIndex((w >> 13) & 7)
        self.palette.set_selected(w & TILE_MASK)
        self.chk_wall.setChecked(bool(w & BIT_WALL))
        self.chk_bullet.setChecked(bool(w & BIT_BULLET))
        self.chk_flat.setChecked(bool(w & BIT_FLAT))

    def word_from_inputs(self, base=0):
        tile = self.tile_spin.value() & TILE_MASK
        word = tile | ((self.mode_combo.currentIndex() & 7) << 13)
        if self.chk_wall.isChecked():
            word |= BIT_WALL
        if self.chk_bullet.isChecked():
            word |= BIT_BULLET
        if self.chk_flat.isChecked():
            word |= BIT_FLAT
        return word

    def make_edit(self, hit, word, src):
        """An edit record with a full description of the face (a file for analysis): what, where, which tile, rotation, flags,
        the map's word before the edit and where the tile came from."""
        x, y, level, side = hit
        i = self.map.block_at(x, y, level) if self.map is not None else -1
        mapword = face_map_word(self.map, i, side) if i >= 0 else 0
        word &= 0xFFFF
        return {"x": x, "y": y, "level": level, "side": side, "tile": word & TILE_MASK, "word": word,
                "kind": side_kind(side), "mapword": mapword, "mode": (word >> 13) & 7,
                "flags": word & (BIT_WALL | BIT_BULLET | BIT_FLAT), "slope": face_slope(self.map, i, side), "src": src,
                "stamp": time.strftime("%Y-%m-%dT%H:%M:%S")}

    def _push_undo(self):
        self.undo_stack.append({k: dict(v) for k, v in self.edits.items()})
        if len(self.undo_stack) > 200:
            self.undo_stack.pop(0)
        self.redo_stack.clear()

    def set_edit(self, hit, word, record=True):
        if record:
            self._push_undo()
        x, y, level, side = hit
        self.edits[hit] = self.make_edit(hit, word, "hand")
        self.after_edits()

    def remove_edit(self, hit):
        if hit not in self.edits:
            return
        self._push_undo()
        del self.edits[hit]
        self.after_edits(True)

    def after_edits(self, rescan_gaps=False):
        self.view.edits = self.edits
        self.view.rebuild()
        self.refresh_edit_list()
        self.refresh_selection()
        self.save_edits(False)
        if rescan_gaps:
            self.refresh_gaps()
        else:
            self.prune_gaps()

    def apply_to_selection(self):
        if self.to_tool("apply"):
            return
        if not self.selection:
            self.msg("Pick a face first")
            return
        word = self.word_from_inputs()
        self._push_undo()
        seen = 0
        for hit in self.selection:
            x, y, level, side = hit
            i = self.map.block_at(x, y, level)
            if i >= 0 and topdown_sees(self.map, i, side):
                seen += 1
            self.edits[hit] = self.make_edit(hit, word, self.tile_src)
        self.after_edits()
        self.note_tile(word & TILE_MASK)
        msg = "Applied tile %d to %d faces" % (word & TILE_MASK, len(self.selection))
        if seen:
            msg += " — note: %d of them are visible in top-down (the 2D picture will change)" % seen
        self.msg(msg)

    def vis_opts(self):
        """View options without the H/G filters: for working out adjacency (bucket) and suggestions."""
        o = dict(self.view.opts)
        o["hidden_only"] = False
        o["gaps_only"] = False
        return o

    def bucket_fill(self):
        """Bucket: the same tile over the whole plane adjoining the picked face (a row of walls, the surface of a lid
        or an underside). One Ctrl+Z undoes it all."""
        if not self.selection:
            self.msg("Pick a face first")
            return
        hit = self.selection[-1]
        region, cut = fill_region(self.map, hit, self.vis_opts())
        if len(region) <= 1:
            self.apply_to_selection()
            return
        if len(region) > 200:
            reply = QtWidgets.QMessageBox.question(
                self, "Bucket fill", "This plane has %d faces. Paint them all with tile %d?" %
                (len(region), self.tile_spin.value()))
            if reply != QtWidgets.QMessageBox.Yes:
                return
        word = self.word_from_inputs()
        self._push_undo()
        for hx, hy, hl, hs in region:
            self.edits[(hx, hy, hl, hs)] = self.make_edit((hx, hy, hl, hs), word, "bucket")
        self.after_edits()
        self.note_tile(word & TILE_MASK)
        self.msg("Bucket fill: tile %d on %d faces%s" % (word & TILE_MASK, len(region),
                                                     " (cut to %d)" % len(region) if cut else ""))

    def note_tile(self, tile):
        """The strip of recently used tiles above the palette."""
        if tile <= 0:
            return
        if tile in self.recent:
            self.recent.remove(tile)
        self.recent.insert(0, tile)
        del self.recent[16:]
        self._fill_recent()

    def _fill_recent(self):
        self.recent_list.clear()
        img = self.view.atlas_image
        for t in self.recent:
            if img is None:
                self.recent_list.addItem(str(t))
                continue
            crop = img.copy((t % ATLAS_COLS) * TILE_PX, (t // ATLAS_COLS) * TILE_PX, TILE_PX, TILE_PX)
            item = QtWidgets.QListWidgetItem(QtGui.QIcon(QtGui.QPixmap.fromImage(crop)), str(t))
            item.setToolTip("tile %d" % t)
            self.recent_list.addItem(item)

    def _recent_clicked(self, item):
        row = self.recent_list.row(item)
        if 0 <= row < len(self.recent):
            tile = self.recent[row]
            self.tile_src = "palette"
            self.tile_spin.setValue(tile)
            self.palette.set_selected(tile)
            self.msg("Tile %d" % tile)

    def remove_from_selection(self):
        if self.to_tool("remove"):
            return
        if not self.selection:
            return
        self._push_undo()
        for hit in self.selection:
            self.edits.pop(hit, None)
        self.after_edits(True)

    def transform_selection(self, kind):
        if not self.selection:
            return
        self._push_undo()
        for hit in self.selection:
            w = self.current_word(hit)
            mode = (w >> 13) & 7
            tile = w & TILE_MASK
            base = w & (TILE_MASK | BIT_WALL | BIT_BULLET | BIT_FLAT)
            mode = mode_rotate(mode) if kind == "rotate" else (mode ^ 1)
            word = base | (mode << 13) | tile
            x, y, level, side = hit
            self.edits[hit] = self.make_edit(hit, word, "rotate" if kind == "rotate" else "flip")
        self.after_edits()

    def tile_from_ceiling(self):
        if not self.selection:
            self.msg("Pick a face first")
            return
        hit = self.selection[-1]
        got = suggestion_ceiling(self.map, hit)
        if got is None:
            self.msg("No ceiling with a tile found above this face")
            return
        tile, mode, where = got
        self.tile_src = "ceiling"
        self.tile_spin.setValue(tile)
        self.mode_combo.setCurrentIndex(mode)
        self.palette.set_selected(tile)
        self.note_tile(tile)
        self.msg("Ceiling: tile %d (mode %d) from %s" % (tile, mode, where))

    def tile_smart(self):
        if not self.selection:
            self.msg("Pick a face first")
            return
        hit = self.selection[-1]
        tile, mode, where = suggestion_smart(self.map, hit)
        self.tile_src = "smart"
        self.tile_spin.setValue(tile)
        self.mode_combo.setCurrentIndex(mode)
        self.palette.set_selected(tile)
        self.note_tile(tile)
        self.msg("Smart: tile %d (mode %d) — %s" % (tile, mode, where))

    def copy_tile(self):
        if self.to_tool("copy"):
            return
        if not self.selection:
            return
        w = self.current_word(self.selection[-1])
        self.clipboard = w
        self.msg("Copied 0x%04x (tile %d, mode %d)" % (w, w & TILE_MASK, (w >> 13) & 7))

    def paste_tile(self):
        if self.to_tool("paste"):
            return
        if self.clipboard is None or not self.selection:
            return
        w = self.clipboard
        self._push_undo()
        for hit in self.selection:
            x, y, level, side = hit
            self.edits[hit] = self.make_edit(hit, w, "clipboard")
        self.after_edits()
        self.msg("Pasted on %d faces" % len(self.selection))

    def set_eyedropper(self, on):
        if on and self.to_tool("eyedropper"):
            return
        self.eyedropper = bool(on)
        if self.btn_eyedrop.isChecked() != self.eyedropper:
            self.btn_eyedrop.setChecked(self.eyedropper)

    def auto_fill_collision_walls(self):
        """Every flat wall with collision and no tile gets a tile from the smart fill-in."""
        m = self.map
        if m is None:
            return
        todo = []
        for i in range(m.count):
            if block_shape(m.slope[i]) != "flat":
                continue
            x, y, level = m.bx[i], m.by[i], m.bl[i]
            if x == 0 or y == 0 or x == 255 or y == 255:
                continue
            for side in range(4):
                w = m.word(i, side)
                if not face_collides(w) or (w & TILE_MASK) != 0:
                    continue
                nx, ny = x + NEIGHBOUR[side][0], y + NEIGHBOUR[side][1]
                if not m.cell_is_air(nx, ny, level):
                    continue
                hit = (x, y, level, side)
                if hit in self.edits:
                    continue
                todo.append((hit, w))
        if not todo:
            QtWidgets.QMessageBox.information(self, "Empty collision walls", "No collision walls without a tile.")
            return
        reply = QtWidgets.QMessageBox.question(
            self, "Fill empty collision walls",
            "Found %d walls with collision and without a tile.\nAdd edits for them (tile from the smart suggestion)?" %
            len(todo))
        if reply != QtWidgets.QMessageBox.Yes:
            return
        self._push_undo()
        for hit, w in todo:
            tile, mode, _where = suggestion_smart(m, hit)
            if not tile:
                continue
            word = (w & ~(TILE_MASK | 0xE000)) | tile | (mode << 13)
            x, y, level, side = hit
            self.edits[hit] = self.make_edit(hit, word, "auto:hint")
        self.after_edits(True)
        self.msg("Filled %d walls" % len(todo))

    # -- gaps: what top-down does not see ------------------------------------------------------------------------------

    def refresh_gaps(self):
        """A full scan of the map: faces visible in 3D that the 2D picture does not draw and that have no texture."""
        if self.map is None:
            return
        self.gaps = gap_faces(self.map, self.edits)
        self._gaps_changed()

    def prune_gaps(self):
        """After a single edit the list changes only at that face — no scan of the whole map."""
        if not self.gaps:
            return
        kept = [(hit, kind) for hit, kind in self.gaps if not face_has_art(self.edits.get(hit))]
        if len(kept) != len(self.gaps):
            self.gaps = kept
            self._gaps_changed()

    def _gaps_changed(self):
        counts = {k: 0 for k in GAP_KINDS}
        for _hit, kind in self.gaps:
            counts[kind] += 1
        self.gap_counts = counts
        self.gap_label.setText("gaps in total %d: walls %d · undersides %d · diagonals %d" %
                               (len(self.gaps), counts["wall"], counts["under"], counts["diag"]))
        self.status_gaps.setText("gaps %d (walls %d · undersides %d · diagonals %d)" %
                                 (len(self.gaps), counts["wall"], counts["under"], counts["diag"]))
        self.btn_gap_next.setText("Next gap (%d)" % len(self.gaps))
        self.view.opts["gap_set"] = {hit for hit, _k in self.gaps}
        if self.view.opts.get("gaps_only"):
            self.view.rebuild()
        self.refresh_gap_list()

    def refresh_gap_list(self):
        """The gap list from the nearest to the camera — what you are flying around right now."""
        cam = self.view.cam
        if not self.gaps:
            self.gap_rows = []
            self.gap_list.clear()
            return
        kind = self.gap_kind.currentData()
        rows = [g for g in self.gaps if kind is None or g[1] == kind]
        self.gap_rows = sorted(rows, key=lambda g: (g[0][0] + 0.5 - cam[0]) ** 2 + (g[0][1] + 0.5 - cam[1]) ** 2
                               + (g[0][2] + 0.5 - cam[2]) ** 2)[:200]
        self._gap_cam = cam.copy()
        self.gap_list.clear()
        for hit, kind in self.gap_rows:
            self.gap_list.addItem("%s · %s" % (GAP_NAMES[kind], self._hit_text(hit)))

    @staticmethod
    def face_centre(hit, lift=0.08):
        """The centre of a face moved `lift` off its plane (for the camera)."""
        x, y, level, side = hit
        c = np.array([x + 0.5, y + 0.5, level + 0.5], dtype=float)
        if side == SIDE_LID:
            c[2] = level + 1.0
        elif side == SIDE_UNDER:
            c[2] = float(level)
        n = FACE_NORMALS.get(side)
        if n is not None:
            c = c + np.array(n, dtype=float) * lift
        return c

    def _gap_clicked(self, item):
        row = self.gap_list.row(item)
        if 0 <= row < len(self.gap_rows):
            hit = self.gap_rows[row][0]
            self.selection = [hit]
            self.refresh_selection()
            self.goto_hit(hit)

    def gap_next(self, delta=1):
        if not self.gaps:
            self.msg("No gaps — every face that top-down does not see has a texture")
            return
        if not self.gap_rows or float(np.linalg.norm(self._gap_cam - self.view.cam)) > 6.0:
            self.refresh_gap_list()
        rows = self.gap_rows
        if not rows:
            self.msg("No gaps of this kind")
            return
        hits = [h for h, _k in rows]
        row = 0
        if self.selection and self.selection[-1] in hits:
            row = (hits.index(self.selection[-1]) + delta) % len(hits)
        hit = rows[row][0]
        self.selection = [hit]
        self.refresh_selection()
        self.gap_list.setCurrentRow(row)
        self.goto_hit(hit)
        self.msg("Gap: %s" % self._hit_text(hit))

    def goto_hit(self, hit, dist=7.0):
        """The camera in front of the picked face (looking at it from its outer side)."""
        x, y, level, side = hit
        centre = self.face_centre(hit)
        n = FACE_NORMALS.get(side)
        if n is None:
            fwd, _r, _u = self.view.basis()
            self.view.cam = centre - fwd * dist
        else:
            self.view.cam = centre + np.array(n) * dist
            self.view.pitch = math.asin(max(-1.0, min(1.0, -n[2])))
            self.view.yaw = math.atan2(-n[0], -n[1])
        self.view.update()

    def gap_fill(self):
        """Fills the missing faces (only those top-down does not see) with the suggested tile."""
        if not self.gaps:
            self.msg("No gaps to fill")
            return
        counts = self.gap_counts
        dlg = QtWidgets.QDialog(self)
        dlg.setWindowTitle("Fill gaps")
        lay = QtWidgets.QVBoxLayout(dlg)
        info = QtWidgets.QLabel(
            "Only faces that top-down does not draw — the map's 2D picture does not change.\n"
            "Tiles: wall and diagonal as suggested (another wall / neighbour / ceiling / the map's most common tile),\n"
            "underside — the tile of the block's lid. One Ctrl+Z undoes it all.")
        info.setWordWrap(True)
        lay.addWidget(info)
        boxes = {}
        for kind in GAP_KINDS:
            cb = QtWidgets.QCheckBox("%s (%d)" % (GAP_NAMES[kind], counts[kind]))
            cb.setChecked(counts[kind] > 0)
            cb.setEnabled(counts[kind] > 0)
            lay.addWidget(cb)
            boxes[kind] = cb
        buttons = QtWidgets.QDialogButtonBox(QtWidgets.QDialogButtonBox.Ok | QtWidgets.QDialogButtonBox.Cancel)
        buttons.accepted.connect(dlg.accept)
        buttons.rejected.connect(dlg.reject)
        lay.addWidget(buttons)
        if dlg.exec() != QtWidgets.QDialog.Accepted:
            return
        chosen = {k for k, cb in boxes.items() if cb.isChecked()}
        if chosen:
            self.apply_gaps(chosen)

    def apply_gaps(self, kinds):
        """Adds edits for the gaps of the given kinds (one undo step). Returns the number of faces."""
        todo = [(hit, kind) for hit, kind in self.gaps if kind in kinds]
        if not todo:
            return 0
        self._push_undo()
        done = 0
        for hit, kind in todo:
            x, y, level, side = hit
            i = self.map.block_at(x, y, level)
            if i < 0:
                continue
            if kind == "under" and (self.map.lid[i] & TILE_MASK) != 0:
                word = self.map.lid[i]
                src = "gaps:lid"
            else:
                src = "gaps:hint"
                tile, mode, _where = suggestion_smart(self.map, hit)
                if not tile:
                    continue
                base = self.current_word(hit)
                word = (base & ~(TILE_MASK | 0xE000)) | tile | (mode << 13)
            self.edits[hit] = self.make_edit(hit, word, src)
            done += 1
        self.after_edits(True)
        self.msg("Filled %d gaps (%s)" % (done, ", ".join(GAP_NAMES[k] for k in GAP_KINDS if k in kinds)))
        return done

    def clear_edits(self):
        if not self.edits:
            return
        if QtWidgets.QMessageBox.question(self, "Clear edits", "Remove all edits of this map?") \
                != QtWidgets.QMessageBox.Yes:
            return
        self._push_undo()
        self.edits = {hit: dict(e) for hit, e in self.rule.items()}
        self.after_edits(True)

    def undo(self):
        if self.to_tool("undo"):
            return
        if not self.undo_stack:
            return
        self.redo_stack.append({k: dict(v) for k, v in self.edits.items()})
        self.edits = self.undo_stack.pop()
        self.after_edits(True)

    def redo(self):
        if self.to_tool("redo"):
            return
        if not self.redo_stack:
            return
        self.undo_stack.append({k: dict(v) for k, v in self.edits.items()})
        self.edits = self.redo_stack.pop()
        self.after_edits(True)

    def load_edits(self):
        """The faces as the game paints them: the rule's, with the file's corrections over them."""
        self.edits = {hit: dict(e) for hit, e in self.rule.items()}
        for e in read_edits(self.edits_path):
            hit = (e["x"], e["y"], e["level"], e["side"])
            if e["src"] == "rule":
                continue
            if e["tile"]:
                self.edits[hit] = e
            else:
                self.edits.pop(hit, None)

    def corrections(self):
        """What the file holds: the faces painted here, and with tile 0 the rule's faces taken away."""
        rows = [e for e in self.edits.values() if e.get("src") != "rule"]
        return rows + [dict(e, tile=0, word=0, src="hand") for hit, e in self.rule.items() if hit not in self.edits]

    def save_edits(self, announce):
        if self.edits_path is None:
            return
        try:
            rows = self.corrections()
            write_edits(self.edits_path, rows)
            if announce:
                self.msg("Saved %d corrections -> %s" % (len(rows), self.edits_path))
        except Exception as error:
            self.msg("Save error: %s" % error)

    def reload_edits(self):
        if self.edits_path is None:
            return
        self.load_edits()
        self.after_edits(True)
        self.msg("Loaded %d edits from %s" % (len(self.edits), self.edits_path))

    def export_report(self):
        path, _f = QtWidgets.QFileDialog.getSaveFileName(self, "Export report", "edits3d_%s_report.json" % self.map_name,
                                                          "JSON (*.json)")
        if not path:
            return
        rows = []
        for hit, e in sorted(self.edits.items()):
            i = self.map.block_at(e["x"], e["y"], e["level"])
            base = self.current_map_word(i, e["side"]) if i >= 0 else 0
            rows.append({"x": e["x"], "y": e["y"], "level": e["level"], "side": e["side"],
                         "sideName": SIDE_SHORT[e["side"]], "kind": e.get("kind", side_kind(e["side"])),
                         "tile": e["tile"], "word": "%04x" % e["word"],
                         "mode": (e["word"] >> 13) & 7,
                         "flip": bool(e["word"] & 0x2000), "rotation": (e["word"] >> 14) & 3,
                         "wall": bool(e["word"] & BIT_WALL), "bulletWall": bool(e["word"] & BIT_BULLET),
                         "flat": bool(e["word"] & BIT_FLAT),
                         "mapWord": "%04x" % base, "mapTile": base & TILE_MASK, "src": e.get("src", ""),
                         "stamp": e.get("stamp", "")})
        with open(path, "w", encoding="utf-8") as handle:
            json.dump({"map": self.map_name, "edits": rows}, handle, indent=1)
        self.msg("Report: %d edits -> %s" % (len(rows), path))

    def current_map_word(self, i, side):
        if side in (SIDE_LID, SIDE_UNDER):
            return self.map.lid[i]
        if side == SIDE_DIAG:
            sb = self.map.slope[i] & 0xFC
            return diag_word_block(self.map, i, sb) if sb in (0xB4, 0xB8, 0xBC, 0xC0) else 0
        return self.map.word(i, side)

    def refresh_edit_list(self):
        self.edit_list.clear()
        for hit in sorted(self.edits.keys(), key=lambda h: (h[2], h[1], h[0], h[3])):
            e = self.edits[hit]
            self.edit_list.addItem("%d,%d lvl %d %s · tile %d · %04x" %
                                   (hit[0], hit[1], hit[2], SIDE_SHORT[hit[3]], e["tile"], e["word"]))

    def _selection_clicked(self, item):
        row = self.sel_list.row(item)
        if 0 <= row < len(self.selection):
            self.selection = [self.selection[row]]
            self.refresh_selection()

    def _edit_clicked(self, item):
        row = self.edit_list.row(item)
        keys = sorted(self.edits.keys(), key=lambda h: (h[2], h[1], h[0], h[3]))
        if 0 <= row < len(keys):
            self.selection = [keys[row]]
            self.refresh_selection()
            self.goto_hit(keys[row])

    def _palette_chosen(self, tile):
        self.tile_spin.setValue(tile)
        self.tile_src = "palette"
        self.note_tile(tile)

    def _palette_search(self):
        try:
            t = int(self.palette_search.text().strip())
        except ValueError:
            return
        if 1 <= t <= 1023:
            self.tile_spin.setValue(t)
            self.palette.set_selected(t)
            self.palette_scroll.verticalScrollBar().setValue((t // self.palette.cols) * self.palette.row_height() - 30)

    # -- view ----------------------------------------------------------------------------------------------------------

    def toggle_level(self, lv):
        self.view.opts["levels"][lv] = self.level_actions[lv].isChecked()
        self.view.update()

    def set_view(self, yaw, pitch):
        self.view.yaw = yaw
        self.view.pitch = pitch
        self.view.update()

    def goto_spawn(self):
        if not self.view.spawns:
            self.msg("This map has no spawn point in its .scr")
            return
        sx, sy, sz = self.view.spawns[0]
        self.view.cam = np.array([sx - 8.0, sy - 12.0, sz + 6.0])
        self.view.yaw = 0.6
        self.view.pitch = -0.45
        self.view.update()

    def goto_pick(self):
        if self.to_tool("find"):
            return
        if not self.selection:
            return
        x, y, level, side = self.selection[-1]
        fwd, _r, _u = self.view.basis()
        self.view.cam = np.array([x + 0.5, y + 0.5, level + 0.5]) - fwd * 6.0
        self.view.update()

    def options_changed(self):
        self.view.opts["empty"] = self.act_empty.isChecked()
        self.view.opts["xray"] = self.act_xray.isChecked()
        self.view.opts["under"] = self.act_under.isChecked()
        self.view.opts["fog"] = self.act_fog.isChecked()
        self.view.opts["hidden_only"] = self.act_hidden.isChecked()
        if self.view.opts.get("checker", False) != self.act_checker.isChecked():
            self.view.opts["checker"] = self.act_checker.isChecked()
            self.view._atlas_dirty = True
        self.view.opts["gaps_only"] = self.act_gaps.isChecked()
        self.view.opts["gap_set"] = {hit for hit, _k in self.gaps}
        self.view.rebuild()
        self.view.update()

    def edit_options(self):
        dlg = QtWidgets.QDialog(self)
        dlg.setWindowTitle("View settings")
        form = QtWidgets.QFormLayout(dlg)
        sp_speed = QtWidgets.QDoubleSpinBox()
        sp_speed.setRange(1.0, 80.0)
        sp_speed.setValue(self.view.opts["speed"])
        sp_far = QtWidgets.QDoubleSpinBox()
        sp_far.setRange(30.0, 600.0)
        sp_far.setValue(self.view.opts["far"])
        sp_fov = QtWidgets.QDoubleSpinBox()
        sp_fov.setRange(40.0, 120.0)
        sp_fov.setValue(self.view.opts["fov"])
        sp_gamma = QtWidgets.QDoubleSpinBox()
        sp_gamma.setRange(0.4, 2.5)
        sp_gamma.setSingleStep(0.05)
        sp_gamma.setValue(self.view.opts["gamma"])
        form.addRow("Camera speed", sp_speed)
        form.addRow("View distance", sp_far)
        form.addRow("FOV", sp_fov)
        form.addRow("Brightness", sp_gamma)
        buttons = QtWidgets.QDialogButtonBox(QtWidgets.QDialogButtonBox.Ok | QtWidgets.QDialogButtonBox.Cancel)
        buttons.accepted.connect(dlg.accept)
        buttons.rejected.connect(dlg.reject)
        form.addRow(buttons)
        if dlg.exec() == QtWidgets.QDialog.Accepted:
            self.view.opts["speed"] = sp_speed.value()
            self.view.opts["far"] = sp_far.value()
            self.view.opts["fov"] = sp_fov.value()
            self.view.opts["gamma"] = sp_gamma.value()
            self.view.update()

    def open_model_viewer(self):
        if self.embedded:
            self.models_wanted.emit()
            return
        if not os.path.isdir(os.path.join(ROOT, "sdk")):  # the SDK is not part of the repository
            QtWidgets.QMessageBox.information(self, "Models", (
                "The model viewer window is part of the SDK, which is not here.\n"
                "Viewer in the browser: python3 tools/models/modelviewer.py"))
            return
        sys.path.insert(0, os.path.join(ROOT, "sdk"))
        from workspaces.models import ModelsPanel  # sdk
        dlg = QtWidgets.QDialog(self)
        dlg.setWindowTitle("reG2-3D — model viewer")
        dlg.resize(1180, 740)
        lay = QtWidgets.QVBoxLayout(dlg)
        lay.setContentsMargins(0, 0, 0, 0)
        lay.addWidget(ModelsPanel(dlg))
        dlg.show()
        self._model_dialog = dlg

    def show_shortcuts(self):
        QtWidgets.QMessageBox.information(self, "Shortcuts", (
            "W/A/S/D or arrows — fly, Shift — faster, E/Q — up/down, wheel — height\n"
            "(Shift+wheel — speed)\n"
            "LMB drag — turn the camera, LMB click — pick a face, Shift+LMB — multiple selection\n"
            "I — eyedropper (take a tile from the map), R — rotate 90°, L — mirror, Enter — apply,\n"
            "Shift+Enter — apply and go to the next gap, Z — smart tile, C — tile from ceiling,\n"
            "B — bucket fill (this tile over the whole wall / surface), T — checkerboard on gaps,\n"
            "Del — remove edit, F — go to the face, Ctrl+C / Ctrl+V — copy / paste,\n"
            "N / Shift+N — next / previous gap, H — only what top-down does not see, G — only gaps,\n"
            "1..8 — levels, Ctrl+Z / Ctrl+Y — undo / redo, Ctrl+S — save, Ctrl+O — map, Ctrl+M — model viewer"))

    def show_about(self):
        QtWidgets.QMessageBox.information(self, "About the editor", (
            "reG2-3D — 3D map editor (standalone application, PySide6 + OpenGL).\n\n"
            "The map is read from <data>/<map>.gmp; tiles from the atlas made by the game (REG2_3D_TILEATLAS).\n"
            "Fill data: <data>/facefills_<map>.csv (x,y,level,face,tile,rotation,flip,slope,kind,source) — the map and style files never change;\n"
            "the game's bake reads the same rows in port/3D/world3d_bake.cpp.\n\n"
            "All the work is where the top-down camera sees nothing: faces with tile 0 (the 2D picture draws only\n"
            "tiles != 0), undersides of lids (the 2D picture never draws them) and what the lid of a higher level covers.\n"
            "The \"Gaps\" panel counts these faces and steps through them (N), and H shows only them in the view."))

    # -- loop ----------------------------------------------------------------------------------------------------------

    def _tick(self):
        dt = min(0.1, self._clock.restart() / 1000.0)
        self.view.step_camera(dt)
        if self.view.keys:
            self.view.update()
        cam = self.view.cam
        if self._tick_count % 10 == 0:
            self.status_cam.setText("x %.1f y %.1f z %.1f · yaw %.2f · pitch %.2f" %
                                    (cam[0], cam[1], cam[2], self.view.yaw, self.view.pitch))
            faces = getattr(self.view, "drawn_faces", 0)
            self.status_count.setText("%s faces" % str(int(faces)).replace(",", " "))
            self.status_fps.setText("%.0f fps" % getattr(self.view, "fps", 0.0))
        self._tick_count += 1

    def msg(self, text):
        self.status_msg.setText(text)

    def closeEvent(self, ev):
        try:
            self.view.release_gl()
        except Exception:
            pass
        super().closeEvent(ev)

    def keyPressEvent(self, ev):
        if ev.key() in (QtCore.Qt.Key_Return, QtCore.Qt.Key_Enter):
            self.apply_to_selection()
            if ev.modifiers() & QtCore.Qt.ShiftModifier:
                self.gap_next(1)
        elif ev.key() in (QtCore.Qt.Key_Delete,):
            self.remove_from_selection()
        elif ev.key() == QtCore.Qt.Key_F:
            self.goto_pick()
        elif ev.key() == QtCore.Qt.Key_Z:
            self.tile_smart()
        elif ev.key() == QtCore.Qt.Key_C:
            self.tile_from_ceiling()
        elif ev.key() == QtCore.Qt.Key_B:
            self.bucket_fill()
        elif ev.key() == QtCore.Qt.Key_N:
            self.gap_next(1 if not (ev.modifiers() & QtCore.Qt.ShiftModifier) else -1)
        elif ev.key() == QtCore.Qt.Key_H:
            self.act_hidden.setChecked(not self.act_hidden.isChecked())
            self.options_changed()
        elif ev.key() == QtCore.Qt.Key_G:
            self.act_gaps.setChecked(not self.act_gaps.isChecked())
            self.options_changed()
        elif ev.key() == QtCore.Qt.Key_T:
            self.act_checker.setChecked(not self.act_checker.isChecked())
            self.options_changed()
        else:
            super().keyPressEvent(ev)


# =====================================================================================================================
#  main
# =====================================================================================================================


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--map", default=None, help="map name without extension (bil, ste, wil, ...)")
    parser.add_argument("--data", default=None, help="game folder (or its data); default: the per-user reG2")
    parser.add_argument("--edits", default=None, help="fill file (default <data>/facefills_<map>.csv)")
    parser.add_argument("--rebuild-atlas", action="store_true", help="make the tile atlas again with the game")
    parser.add_argument("--mesh", default=None,
                        help="mesh from the game (REG2_3D_TRIDUMP=<csv>): instead of working out shapes in the editor, draw "
                             "what MapRenderer drew; default <data>/mesh3d_<map>.csv when it lies next to the map")
    args = parser.parse_args(argv)

    QtCore.QCoreApplication.setAttribute(QtCore.Qt.AA_UseDesktopOpenGL)  # the graphics card, not ANGLE/software
    app = QtWidgets.QApplication(sys.argv[:1])
    app.setApplicationName("reG2-3D map editor")
    fmt = QtGui.QSurfaceFormat()
    fmt.setVersion(3, 3)
    fmt.setProfile(QtGui.QSurfaceFormat.CoreProfile)
    fmt.setDepthBufferSize(24)
    fmt.setSwapBehavior(QtGui.QSurfaceFormat.DoubleBuffer)
    fmt.setSwapInterval(1)
    QtGui.QSurfaceFormat.setDefaultFormat(fmt)
    win = EditorWindow(args)
    win.show()
    return app.exec()


if __name__ == "__main__":
    sys.exit(main())
