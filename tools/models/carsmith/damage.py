#!/usr/bin/env python3
"""The damage: what each of the game's five damage bits does to a car, read off the sprite's own damage art.

The game patches a "delta" over the car's sprite for every damaged part: the four corners (bits 0..3: rear right, rear
left, front left, front right, as Car::DamageArea sets them) and the windscreen (bit 4). The difference between the whole
and the patched sprite says, for this very car, how far a crumple reaches and where its folds and burnt patches are.
Two fields per bit come out of it:

    depth   0..1, how far the sheet metal has caved in: the reach of the patch, its dark folds deeper, its light ones ridges
    tone    how much darker (or barer) the paint is there: the brightness of the patched sprite over that of the whole one

    python3 tools/models/carsmith/damage.py --sty ste.sty       # measure again -> damage.npz

`attributes` reads both at the vertices of a model. They travel as WEIGHTS_0 (depth of bits 0..3) and JOINTS_0 (tone of
bits 0..3 in the low byte, 128 = unchanged; high byte of the first two: depth and tone of bit 4), which a car, having no
skeleton, leaves free. port/3D/shader/models.vert.glsl moves the vertices; `crush` below is the same formula for the
previews. The outline in the sprite never changes, so the body caves in downwards and hardly sideways.
"""
import os

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
FILE = os.path.join(HERE, "damage.npz")
BEND, SHADE = .0018, .13            # an edge is split where the fold leaves the straight line by this many cells, or the tone by this much
EDGE, EDGE_PARTS = .032, .045       # cells: the longest edge a face may have where the metal folds: the body, the rest
DROP, DROP_MAX, PUSH = .19, .075, .016      # share of the height and cells a full dent goes down, cells it goes in
SKIP = ("car_tyre", "car_rim", "car_trim_cabin")       # what refine leaves as it is
SKIN = ("car_trim_cabin_lining", "car_trim_cabin_roof")     # but for what lies right under the metal and would come through it
_store = None


def _blur(a, s):
    r = max(1, int(np.ceil(3 * s)))
    k = np.exp(-.5 * (np.arange(-r, r + 1) / s) ** 2)
    k /= k.sum()
    for ax in (-1, -2):
        a = np.apply_along_axis(lambda q: np.convolve(np.pad(q, r, mode="edge"), k, "valid"), ax, a)
    return a


def field(whole, hit):
    """depth, tone (both h x w) of one patch; `whole`, `hit` = RGBA pictures of the same size."""
    seen = (whole[..., 3] > 0).astype(float)
    a, b = [p[..., :3].astype(float) @ [.299, .587, .114] / 255 * seen for p in (whole, hit)]
    changed = (np.abs(whole[..., :3].astype(int) - hit[..., :3].astype(int)).sum(-1) > 24) * seen
    if not changed.any():
        return None

    def smooth(q, s):       # over the car's own pixels only
        return _blur(q * seen, s) / np.maximum(_blur(seen, s), .05)
    reach = np.clip(smooth(changed, 1.3) * 1.25 - .15, 0, 1)
    d = (b - a) * changed
    folds = smooth(d, .7) - smooth(d, 2.4)
    strong = np.clip(smooth(np.abs(d), 2.0) / .16, 0, 1)
    depth = np.clip(reach * (.16 + .36 * strong - folds / .13 * .42), 0, 1)
    soft = smooth(changed, .7)
    tone = 1 + (np.clip(((smooth(b, .45) + .03) / (smooth(a, .45) + .03)) ** 1.25, .12, 1.8) - 1) * np.clip(soft * 1.3, 0, 1)
    return depth, tone


def measure(sty):
    import sys
    root = os.path.dirname(os.path.dirname(HERE))
    sys.path[:0] = [root, os.path.join(root, "atlas"), os.path.join(root, "cars")]
    import car_atlas
    art = car_atlas.StyleArt(sty)
    out = {}
    for c in art.cars:
        s = c["sprite"]
        pal = art.own_palette(s)
        whole = np.array(art.render(s, pal))
        v, u = np.where(whole[..., 3] > 0)
        box = np.s_[v.min():v.max() + 1, u.min():u.max() + 1]
        maps = np.zeros((2, 5) + whole[box].shape[:2], np.uint8)
        maps[1] = 128
        for bit in range(5):
            got = field(whole[box], np.array(art.render(s, pal, [(bit, False)]))[box])
            if got:
                maps[0, bit], maps[1, bit] = np.round(got[0] * 255), np.clip(np.round(got[1] * 128), 0, 255)
        if maps[0].any():
            out[str(c["model"])] = maps
    np.savez_compressed(FILE, **out)
    print("%d of %d cars have damage art -> %s (%d kB)" % (len(out), len(art.cars), FILE, os.path.getsize(FILE) // 1024))


def maps(car):
    global _store
    if _store is None:
        _store = dict(np.load(FILE))
    return _store.get(str(car))


def sample(m, p, size):
    """The ten fields at the points p of a car `size` = (width, length): the sprite is stored tail first, right = +x."""
    h, w = m.shape[-2:]
    u = np.clip((p[:, 0] / size[0] + .5) * w - .5, 0, w - 1.001)
    v = np.clip((.5 - p[:, 2] / size[1]) * h - .5, 0, h - 1.001)
    i, j = v.astype(int), u.astype(int)
    fv, fu = v - i, u - j
    q = m.astype(float)
    return (q[..., i, j] * (1 - fv) * (1 - fu) + q[..., i + 1, j] * fv * (1 - fu) + q[..., i, j + 1] * (1 - fv) * fu + q[..., i + 1, j + 1] * fv * fu)


def _lift(y, top):
    """How much of a dent a point at the height y takes: none at the sill, all of it from the belt up (as the shader has it)."""
    up = np.clip((y / top - .16) / .55, 0, 1)
    return up * up * (3 - 2 * up)


def refine(mesh, car, size):
    """Halve the long edges where the metal folds, unless the fold is straight along them. An edge is judged by its own
    two ends and the map between them, so neighbours stay joined. What is judged is what the shader does with the map:
    the depth times the lift of the height, and the tone only where it shows (paint, cloth and glass). The cabin
    bends with its own vertices, its lining and its roof as finely as the metal over them."""
    m = maps(car)
    if m is None:
        return
    top = mesh.bounds()[1][1]
    drop = min(top * DROP, DROP_MAX) / 255.0
    for name, chunks in mesh.parts.items():
        skin = name.startswith(SKIN)
        if not skin and any(k in name for k in SKIP):
            continue
        body = "paint" in name or "canvas" in name
        edge = EDGE if body or skin else EDGE_PARTS
        shade = SHADE if body or "glass" in name else np.inf
        for c, (p, n, u) in enumerate(chunks):
            for _ in range(3):
                t = p.reshape(-1, 3, 3)
                a, b = t, t[:, [1, 2, 0]]
                far = np.linalg.norm(a - b, axis=2) > edge
                cut = far & (np.maximum(a[..., 1], b[..., 1]) > .10)
                i, j = np.where(cut)
                a, b = a[i, j], b[i, j]
                if len(a):
                    fa, fb = sample(m, a, size), sample(m, b, size)
                    la, lb = _lift(a[:, 1], top), _lift(b[:, 1], top)
                    bend, tone = [], []
                    for s in (.25, .5, .75):
                        q = a + (b - a) * s
                        f = sample(m, q, size)
                        bend.append(np.abs(f[0] * _lift(q[:, 1], top) - fa[0] * la - (fb[0] * lb - fa[0] * la) * s).max(0))
                        tone.append(np.abs(f[1] - fa[1] - (fb[1] - fa[1]) * s).max(0))
                    cut[i, j] = (np.maximum.reduce(bend) * drop > BEND) | (np.maximum.reduce(tone) / 128.0 > shade)
                if not cut.any():
                    break
                p, n, u = _split(cut, p, n, u)
            chunks[c] = (p, n, u)


def _split(cut, *soups):
    """Each triangle by the edges marked in `cut` (edge k runs from corner k to k + 1)."""
    # corners 0..2, middles 3..5
    table = {0: [(0, 1, 2)], 1: [(0, 3, 2), (3, 1, 2)], 2: [(0, 1, 4), (0, 4, 2)], 4: [(0, 1, 5), (5, 1, 2)],
             3: [(3, 1, 4), (0, 3, 4), (0, 4, 2)], 6: [(4, 2, 5), (0, 1, 4), (0, 4, 5)], 5: [(0, 3, 5), (3, 1, 2), (3, 2, 5)],
             7: [(0, 3, 5), (3, 1, 4), (5, 4, 2), (3, 4, 5)]}
    code = cut @ np.array([1, 2, 4])
    out = []
    for q in soups:
        t = q.reshape(len(cut), 3, -1)
        six = np.concatenate([t, (t + t[:, [1, 2, 0]]) / 2], 1)
        out.append(np.concatenate([six[code == k][:, np.array(f)].reshape(-1, t.shape[2]) for k, f in table.items()]))
    p, n, u = out
    return p, n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9), u


def attributes(car, p, size):
    """JOINTS_0 (uint16) and WEIGHTS_0 (uint8) of the vertices p, or None for a car without damage art."""
    m = maps(car)
    if m is None:
        return None
    s = np.round(sample(m, p, size)).astype(int)
    joints = s[1, :4].T.copy()
    joints[:, 0] += 256 * s[0, 4]
    joints[:, 1] += 256 * s[1, 4]
    return joints.astype("<u2"), s[0, :4].T.astype(np.uint8)


def crush(joints, weights, p, top, bits):
    """The vertex shader's own sums: the moved points and the tone of the paint."""
    on = np.array([(bits >> k) & 1 for k in range(5)], float)
    depth = np.c_[weights / 255., (joints[:, 0] >> 8) / 255.] * on
    tone = np.c_[joints & 255, joints[:, 1] >> 8][:, [0, 1, 2, 3, 4]] / 128.
    up = np.clip((p[:, 1] / top - .16) / .55, 0, 1)
    up = up * up * (3 - 2 * up)
    d = np.minimum(depth.sum(1), 1) * up
    q = p.copy()
    q[:, 1] -= d * min(top * DROP, DROP_MAX)
    q[:, 0] -= np.clip(p[:, 0] / .12, -1, 1) * d * PUSH
    q[:, 2] -= np.clip(p[:, 2] / .20, -1, 1) * d * PUSH
    return q, np.prod(1 + (tone - 1) * on, 1), d


if __name__ == "__main__":
    import argparse
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--sty", required=True, help="the game's ste.sty")
    measure(ap.parse_args().sty)
