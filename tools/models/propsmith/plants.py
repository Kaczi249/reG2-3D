"""The broadleaf the map's foliage blocks turn into (tree_0): trunk, limbs, and a crown of leaf cards on dark lobes.

About 1.9 cells across and 2.2 high at scale 1 (AddMapTreeModels scales it to the blocks it replaces). The cards cut
their leaves from assets/atlases/veg.rgba (tools/atlas/veg_atlas.py), tiles 0 and 1; a u below 0 = the material's colour.
"""
import math

import numpy as np

import kit
from kit import colour, core

# centre and radius of each lobe of the crown: a ring of five leaning out, two on top, one in the middle
LOBES = [((.50, 1.36, .10), .40), ((.10, 1.30, .52), .39), ((-.44, 1.40, .30), .40), ((-.40, 1.28, -.36), .39), ((.22, 1.38, -.48), .40),
         ((.16, 1.76, .14), .38), ((-.18, 1.72, -.12), .37), ((0, 1.44, 0), .46)]


def lobe(m, mat, c, r, rnd, seg=8, rows=5):
    """The shade inside a clump: a lumpy low ball the cards stand on, so the sky never shows through its middle."""
    v = np.linspace(0, math.pi, rows)
    a = np.arange(seg) * 2 * math.pi / seg
    k = r * rnd.uniform(.88, 1.06, (rows, seg))
    k[0], k[-1] = r, r * .8
    p = np.stack([np.sin(v)[:, None] * np.cos(a) * k, np.cos(v)[:, None] * k * .86, np.sin(v)[:, None] * np.sin(a) * k], 2) + np.array(c)
    m.grid(mat, p, close_v=True, flip=False)


def crown_normal(p):
    """The light sees one round crown with lobes in it, not every card's own tilt."""
    q = p - np.array([0, 1.22, 0])
    return q * np.array([1, 1.15, 1])


def tree():
    rnd = np.random.default_rng(11)
    bark, leaf, shade = colour("veg_bark", 66, 54, 38), colour("veg_leaf", 64, 77, 38), colour("veg_leaf_dark", 26, 33, 14)
    m = core.Mesh()
    # the trunk: flared at the root, a little bent, fluted
    path = kit.curve([(0, -.004, 0), (.012, .22, .006), (-.012, .58, .012), (.01, .98, 0)], 9)
    n = 15
    a = np.arange(n) * 2 * math.pi / n
    rows = []
    for k, c in enumerate(path):
        t = k / (len(path) - 1)
        r = .082 - .026 * t + .085 * math.exp(-t * 11)
        flute = 1 + (.07 + .07 * math.exp(-t * 11)) * np.cos(a * 5 + .4)
        rows.append(np.stack([c[0] + np.cos(a) * r * flute, np.full(n, c[1]), c[2] + np.sin(a) * r * flute], 1))
    m.grid(bark, np.array(rows), close_v=True, flip=True)
    top = np.array(path[-1])
    for c, r in LOBES[:7]:                                                 # a limb into every lobe
        c = np.array(c)
        start = top + np.array([0, -.30 if c[1] < 1.5 else -.05, 0])
        mid = start * .5 + c * .5 + np.array([0, -.06, 0])
        core.sweep(m, bark, np.array(kit.curve([start, mid, c], 5)), (0, 0, 1) if abs(c[2]) < .3 else (1, 0, 0),
                   core.rrect(.030, .030, .013, 1))
    for c, r in LOBES:
        lobe(m, shade, c, r * .74, rnd)
    # leaf cards: an even spiral over each lobe, only where no other lobe covers it
    for c, r in LOBES:
        c = np.array(c)
        count = 34
        for i in range(count):
            y = 1 - 2 * (i + .5) / count
            if y < -.80:
                continue
            t = i * 2.39996 + rnd.uniform(-.2, .2)
            d = np.array([math.sqrt(1 - y * y) * math.cos(t), y * .9, math.sqrt(1 - y * y) * math.sin(t)])
            p = c + d * r * rnd.uniform(.86, 1.0)
            if any(np.linalg.norm(p - np.array(o)) < q * .70 for o, q in LOBES if q != r or not np.allclose(o, c)):
                continue
            face = d + rnd.normal(0, .30, 3) + np.array([0, .12, 0])
            face /= np.linalg.norm(face)
            u = np.cross(face, rnd.normal(0, 1, 3))
            u /= np.linalg.norm(u)
            v = np.cross(face, u)
            s = rnd.uniform(.17, .225)
            bend = -d * s * .30                                            # the card's rim droops towards the lobe
            quad = [p - u * s - v * s + bend, p + u * s - v * s + bend, p + u * s + v * s + bend, p - u * s + v * s + bend]
            col = 0 if rnd.random() < .7 else 1
            e = .004
            uv = [(col * .5 + e, e), (col * .5 + .5 - e, e), (col * .5 + .5 - e, .5 - e), (col * .5 + e, .5 - e)]
            pos, tex = [], []
            for k in range(4):                                             # a shallow tent, not a flat plane
                j = (k + 1) % 4
                pos += [p, quad[k], quad[j]]
                tex += [(col * .5 + .25, .25), uv[k], uv[j]]
            nrm = np.array([crown_normal(q) * .6 + d * .8 for q in pos])
            m.tris(leaf, pos, nrm / np.linalg.norm(nrm, axis=1)[:, None], tex)
    return m


MODELS = {"tree_0": tree}
