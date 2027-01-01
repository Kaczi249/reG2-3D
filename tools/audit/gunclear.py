#!/usr/bin/env python3
"""How deep the gun in the player's hands is inside his body, seen from outside.

    python3 tools/audit/gunclear.py <pose.obj> [more.obj ...]

The OBJ files are the test API's (`pose on`, then `pose write <file>`, port/3D/frame3d.cpp): the body as it is drawn in that
frame and the gun. For every point of the gun's skin the nearest skin of the body is looked for; behind that skin it is inside.
The hands are left out, they are to touch it. Printed: the deepest point in millimetres of a man of 1.80 m, how much of the gun's
skin is inside by more than 2 mm, and the material it is deepest in.
"""
import sys

import numpy as np

TALL = 1800.0


def load(path):
    points, groups, group, cloth, names = [], {"body": [], "hand": [], "gun": []}, "body", 0, []
    for line in open(path):
        kind, _, rest = line.partition(" ")
        if kind == "v":
            points.append(rest.split())
        elif kind == "f":
            groups[group].append([int(x) - 1 for x in rest.split()] + [cloth])
        elif kind == "g":
            group = rest.strip()
        elif kind == "usemtl":
            names.append(rest.strip())
            cloth = len(names) - 1
    return np.array(points, np.float32), {k: np.array(v, int).reshape(-1, 4) for k, v in groups.items()}, names


def spread(p, faces, step):
    """Points all over the faces, no further apart than about `step`, and the faces they are on."""
    a, b, c = (p[faces[:, k]] for k in range(3))
    size = np.maximum(np.linalg.norm(b - a, axis=1), np.linalg.norm(c - a, axis=1))
    out, of = [], []
    for n in range(1, 13):
        mine = np.flatnonzero(np.clip(np.ceil(size / step), 1, 12) == n)
        for i in range(n):
            for j in range(n - i):
                u, v = (i + 1 / 3) / n, (j + 1 / 3) / n
                out.append(a[mine] + (b[mine] - a[mine]) * u + (c[mine] - a[mine]) * v)
                of.append(mine)
    return np.concatenate(out), np.concatenate(of)


def depth(path):
    p, groups, names = load(path)
    body, gun = groups["body"], groups["gun"]
    used = p[np.unique(body[:, :3])]
    scale = TALL / (used[:, 1].max() - used[:, 1].min())
    probe, _ = spread(p, gun, 0.006)
    probe = probe[:: max(1, len(probe) // 1800)]
    skin, of = spread(p, body, 0.004)
    low, high = probe.min(0) - 0.03, probe.max(0) + 0.03
    near = ((skin > low) & (skin < high)).all(1)
    skin, of = skin[near], of[near]
    a, b, c = (p[body[:, k]] for k in range(3))
    normal = np.cross(b - a, c - a)
    normal /= np.linalg.norm(normal, axis=1)[:, None] + 1e-12
    inside, where = np.zeros(len(probe)), np.zeros(len(probe), int)
    if len(skin):
        for k in range(0, len(probe), 200):
            q = probe[k:k + 200]
            d = (q * q).sum(1)[:, None] + (skin * skin).sum(1)[None] - 2.0 * q @ skin.T
            best = d.argmin(1)
            off = ((q - skin[best]) * normal[of[best]]).sum(1)
            # Behind a face but far to its side is beside an edge, not inside.
            far = np.sqrt(np.maximum(d[np.arange(len(q)), best], 0.0))
            inside[k:k + 200] = np.where(-off > 0.5 * far, far, 0.0)
            where[k:k + 200] = body[of[best], 3]
    worst = inside.argmax()
    return inside.max() * scale, (inside * scale > 2.0).mean(), names[where[worst]], probe[worst]


if __name__ == "__main__":
    for path in sys.argv[1:]:
        most, share, name, at = depth(path)
        print("%-28s %5.1f mm deep, %4.1f%% of the gun inside, in %s at %.3f %.3f %.3f" % (path.split("/")[-1], most, 100 * share, name, *at))
