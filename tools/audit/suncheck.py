#!/usr/bin/env python3
"""Does the sun reach this part of the level? — cast the bake's own triangles at the sun, offline.

`REG2_3D_TRIDUMP=<file.csv>` writes every triangle the 3D world is drawn from (the same mesh the sun's depth map is
rendered from). With it this tool answers the question a screenshot cannot: "is this floor in the shade of a
building, or is the shadow pass wrong?" — it samples the upward faces of one level inside a box, shoots a ray at the
sun from each sample and reports how much of that floor the sun reaches, plus how far away the occluder is.

    # 13:00 on the level-2 street around the player's cell (159,139)
    python3 tools/audit/suncheck.py --tridump /tmp/tris.csv --level 2 --box 156,162,138,145 \
        --sun -0.324,-0.563,0.760

The sun direction is the one the game hands the shader (`[lightdbg] sun dir x y z`, or `REG2_3D_LIGHTDBG=1`), so the
numbers here and the `REG2_3D_TDSHADOWVIEW=1` picture are about the same sun.
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)

import argparse
import csv

import numpy as np


def load_tris(path):
    rows = []
    with open(path, newline="") as handle:
        reader = csv.reader(handle)
        header = next(reader)
        for row in reader:
            if len(row) < 18:
                continue
            rows.append([float(v) for v in row[:21]])
    tri = np.array(rows)
    return tri[:, 0:3], tri[:, 3:6], tri[:, 6:9], tri[:, 15:18], tri[:, 2]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--tridump", required=True, help="REG2_3D_TRIDUMP csv")
    ap.add_argument("--sun", required=True, help="direction to the sun, x,y,z")
    ap.add_argument("--level", type=float, required=True, help="the z of the floor to test (a level number)")
    ap.add_argument("--box", required=True, help="x0,x1,y0,y1 of the area to sample, in cells")
    ap.add_argument("--step", type=float, default=0.5, help="sample spacing in cells (default 0.5)")
    args = ap.parse_args()

    a, b, c, nrm, z = load_tris(args.tridump)
    x0, x1, y0, y1 = [float(v) for v in args.box.split(",")]
    floor = (nrm[:, 2] > 0.9) & (np.abs(z - args.level) < 0.05)
    fa, fb, fc = a[floor], b[floor], c[floor]
    print("triangles: %d in the bake, %d upward at level %.0f" % (len(a), int(floor.sum()), args.level))

    # The casters: everything above the floor, a little beyond the box so a tall wall outside it still counts.
    keep = (a[:, 2] >= args.level - 0.1) & (a[:, 2] <= args.level + 14.0) & (a[:, 0] >= x0 - 24) & \
           (a[:, 0] <= x1 + 24) & (a[:, 1] >= y0 - 24) & (a[:, 1] <= y1 + 24)
    a, b, c = a[keep], b[keep], c[keep]
    e1, e2 = b - a, c - a
    d = np.array([float(v) for v in args.sun.split(",")])
    d /= np.linalg.norm(d)

    # Sample points: a grid on the floor's own plane, kept where the floor really exists.
    xs = np.arange(x0, x1, args.step)
    ys = np.arange(y0, y1, args.step)
    gx, gy = np.meshgrid(xs, ys)
    pts = np.stack([gx.ravel(), gy.ravel(), np.full(gx.size, args.level)], axis=1)
    has_floor = np.zeros(len(pts), dtype=bool)
    for i in range(len(fa)):
        ax, ay = fa[i, 0], fa[i, 1]
        bx, by = fb[i, 0], fb[i, 1]
        cx, cy = fc[i, 0], fc[i, 1]
        has_floor |= _inside(pts[:, 0], pts[:, 1], ax, ay, bx, by, cx, cy)
    pts = pts[has_floor]
    if len(pts) == 0:
        print("no floor of that level inside the box")
        return
    print("floor samples: %d (%.0f%% of the grid)" % (len(pts), 100.0 * len(pts) / gx.size))

    h = np.cross(d, e2)
    det = (e1 * h).sum(1)
    inv = np.where(np.abs(det) > 1e-9, 1.0 / np.where(det == 0, 1, det), 0.0)
    lit = 0
    shadow = []
    for p in pts:
        s = p - a
        u = inv * (s * h).sum(1)
        q = np.cross(s, e1)
        v = inv * (d * q).sum(1)
        t = inv * (e2 * q).sum(1)
        hit = (u >= -1e-6) & (v >= -1e-6) & (u + v <= 1 + 1e-6) & (t > 0.05)
        if hit.any():
            shadow.append(float(t[hit].min()))
        else:
            lit += 1
            shadow.append(0.0)
    shadow = np.array(shadow)
    print("lit: %.1f%%  shadowed: %.1f%%" % (100.0 * lit / len(pts), 100.0 * (len(pts) - lit) / len(pts)))
    covered = shadow[shadow > 0.0]
    if len(covered):
        q = np.quantile(covered, [0.1, 0.5, 0.9])
        print("shadow length where it is shadowed: 10%% %.2f, median %.2f, 90%% %.2f cells"
              % (q[0], q[1], q[2]))


def _inside(px, py, ax, ay, bx, by, cx, cy):
    def side(x0, y0, x1, y1):
        return (x1 - x0) * (py - y0) - (y1 - y0) * (px - x0)

    d0 = side(ax, ay, bx, by)
    d1 = side(bx, by, cx, cy)
    d2 = side(cx, cy, ax, ay)
    neg = (d0 < 0) | (d1 < 0) | (d2 < 0)
    pos = (d0 > 0) | (d1 > 0) | (d2 > 0)
    return ~(neg & pos)


if __name__ == "__main__":
    main()
