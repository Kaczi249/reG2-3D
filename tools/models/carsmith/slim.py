"""Take out the triangles nobody can see the lack of.

The lattice of the body is as fine on a flat panel as on a wing, and every part is swept with evenly spaced points.
Here a vertex is pulled onto a neighbour when the surface stays where it was (TOL, cells: 1/64 is one pixel of the
sprite) and the shading too (TURN, between the two vertex normals). Edges of a piece, creases and colour borders stay
to the point, so nothing opens between two materials. Runs before damage.refine, which adds points where metal folds.
"""
import numpy as np

TOL = .00045
TURN = np.cos(np.radians(5.0))
FACET = np.cos(np.radians(14.0))     # how far a rebuilt triangle may lean from the one it replaces
SHARP = .05                          # no triangle thinner than this (its height by its longest side) unless it was one


# What a material may lose, as (TOL x, TURN degrees, FACET degrees). The body and its glass are looked at from a
# car's length and catch the light: they keep the strict numbers above. Fittings are small and seen in passing; the
# upholstery is seen through the glass or from the driver's seat, where a pleat a tenth of a pixel deep is lost anyway.
CLASSES = (
    (("cabin_seat", "cabin_lining", "cabin_carpet", "cabin_roof", "cabin_panel", "cabin_rubber"), (4.0, 15.0, 26.0)),
    (("cabin",), (2.2, 10.0, 20.0)),
    (("paint", "glass", "canvas", "emblem", "lamp"), (1.0, 5.0, 14.0)),
    (("car_chrome", "car_bumper"), (1.0, 6.0, 12.0)),       # (a polished bar shows every triangle left askew on it)
    (("",), (2.0, 9.0, 18.0)),
)


def limits(name):
    return next(v for keys, v in CLASSES if any(k in name for k in keys))


def slim(mesh, passes=14):
    """Every material of the mesh; returns (triangles before, after)."""
    before = mesh.count()
    for name, chunks in mesh.parts.items():
        p, n, u = [np.concatenate([c[k] for c in chunks]) for k in range(3)]
        k, turn, facet = limits(name)
        mesh.parts[name] = [_reduce(p, n, u, passes + (6 if k > 1 else 0), TOL * k, np.cos(np.radians(turn)), np.cos(np.radians(facet)))]
    return before, mesh.count()


def _face(p, t):
    g = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])
    a = np.linalg.norm(g, axis=1)
    return g / np.maximum(a, 1e-15)[:, None], a


def _thin(p, t, a):
    e = np.stack([np.linalg.norm(p[t[:, k]] - p[t[:, k - 1]], axis=1) for k in range(3)]).max(0)
    return a / np.maximum(e * e, 1e-15)


def _reduce(p, n, u, passes, TOL=TOL, TURN=TURN, FACET=FACET):
    key = np.concatenate([np.round(p * 2e5), np.round(n * 200), np.round(u * 4e4)], 1).astype(np.int64)
    _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
    P, Q, U = p[first], n[first], u[first]
    t = inv.ravel().reshape(-1, 3)
    t = t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])]
    N = len(P)
    # Two vertices in one place are a crease or a border of the colour: both stay.
    _, spot, times = np.unique(np.round(P * 2e5).astype(np.int64), axis=0, return_inverse=True, return_counts=True)
    fixed = times[spot.ravel()] > 1
    for _ in range(passes):
        a, b = t[:, [0, 1, 2]].ravel(), t[:, [1, 2, 0]].ravel()
        lo, hi = np.minimum(a, b), np.maximum(a, b)
        edge, uses = np.unique(lo * N + hi, return_counts=True)
        lock = fixed.copy()
        rim = edge[uses != 2]
        lock[rim // N] = lock[rim % N] = True
        fn, fa = _face(P, t)
        # Candidates: pull v onto w, for both directions of every inner edge.
        e = edge[uses == 2]
        v, w = np.concatenate([e // N, e % N]), np.concatenate([e % N, e // N])
        ok = ~lock[v] & (np.einsum('ij,ij->i', Q[v], Q[w]) > TURN) & (np.abs(U[v] - U[w]).max(1) < 2e-3)
        v, w = v[ok], w[ok]
        if not len(v):
            break
        # The faces round every vertex, as rows of (vertex, face).
        corner = t.ravel()
        order = np.argsort(corner, kind="stable")
        start = np.searchsorted(corner[order], np.arange(N + 1))
        deg = start[v + 1] - start[v]
        row = np.repeat(np.arange(len(v)), deg)
        at = np.arange(deg.sum()) - np.repeat(np.cumsum(deg) - deg, deg) + np.repeat(start[v], deg)
        f = order[at] // 3
        tri = t[f]
        off = np.abs(np.einsum('ij,ij->i', P[w[row]] - P[v[row]], fn[f]))
        stays = (tri != w[row][:, None]).all(1)
        new = np.where(tri == v[row][:, None], w[row][:, None], tri)
        nn, na = _face(P, new)
        # ... and the old corner must lie on the new faces as well, or a ridge would be cut off from the side.
        back = np.abs(np.einsum('ij,ij->i', P[v[row]] - P[w[row]], nn))
        bad = (off > TOL) | (stays & ((np.einsum('ij,ij->i', nn, fn[f]) < FACET) | (back > 2 * TOL)
                                      | (_thin(P, new, na) < np.minimum(SHARP, .8 * _thin(P, tri, fa[f])))))
        cost = np.zeros(len(v))
        np.maximum.at(cost, row, off)
        good = np.bincount(row, bad, len(v)) == 0
        # Two faces share the edge; more common neighbours than two would fold the surface onto itself.
        good &= np.bincount(row, ~stays, len(v)) == 2
        cost += np.linalg.norm(P[v] - P[w], axis=1) * 1e-4
        if good.any():
            r = np.where(good)[0]
            r = r[_link(t, N, order, start, v[r], w[r])]
        if not good.any() or not len(r):
            break
        # The cheapest pull per neighbourhood: a face may lose one corner at a time.
        rank = np.empty(len(r))
        rank[np.lexsort((w[r], v[r], cost[r]))] = np.arange(len(r))
        best = np.full(len(t), np.inf)
        full = np.full(len(v), np.inf)
        full[r] = rank
        np.minimum.at(best, f, full[row])
        wins = np.ones(len(v), bool)
        np.logical_and.at(wins, row, best[f] == full[row])
        win = np.where(wins & np.isfinite(full))[0]
        to = np.arange(N)
        to[v[win]] = w[win]
        # (a target that is itself pulled away this time waits for the next)
        wait = to[to[v[win]]] != to[v[win]]
        to[v[win][wait]] = v[win][wait]
        t = to[t]
        t = t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])]
    k = t.ravel()
    return P[k], Q[k], U[k]


def _link(t, N, order, start, v, w):
    """True where v and w have exactly two neighbours in common."""
    a, b = t[:, [0, 1, 2]].ravel(), t[:, [1, 2, 0]].ravel()
    near = np.unique(np.concatenate([a * N + b, b * N + a]))
    s = np.searchsorted(near, np.arange(N) * N)
    s = np.append(s, len(near))
    deg = s[v + 1] - s[v]
    row = np.repeat(np.arange(len(v)), deg)
    x = near[np.arange(deg.sum()) - np.repeat(np.cumsum(deg) - deg, deg) + np.repeat(s[v], deg)] % N
    q = w[row] * N + x
    i = np.minimum(np.searchsorted(near, q), len(near) - 1)
    return np.bincount(row, near[i] == q, len(v)) == 2
