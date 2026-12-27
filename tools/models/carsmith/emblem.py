"""The place on the roof for a gang's emblem.

The game hangs a small icon over the car of a gang (Car::AttachGangIcon). The model carries a patch for it that lies on
the finished roof, bent as the metal is, in the material `car_emblem`; the renderer draws it only on a car that wears an
icon and lays that icon into it (CarEmblemTexture in port/3D/models3d_draw.cpp): whole, centred, in its own proportions.
Its uv is the sprites' own: u to the right, v = 0 at the tail end. The patch rides the body: it leans, dents and swings
through the light with the roof. `add` finds the place and drapes a first sheet over it, `trace` cuts the patch that is
kept out of the roof's own finished triangles: with a mesh of its own it folded elsewhere than a dented roof, and the
metal came through.

A style's `emblem` = (row, row, half width in columns) names the place where the free part of the roof does not do.
"""
import numpy as np

from core import unit

MAT = "car_emblem"
LIFT = .0026             # over the markings (decals.LIFT)
N = 12


def place(car):
    """(z0, z1, half width) of the free roof, or None."""
    st = car.st
    if st.get("wreck"):
        return None
    if st.get("emblem"):
        a, b, half = st["emblem"]
        return st["z"](a), st["z"](b), half * st["cx"]
    z0, z1 = st["zh"] + st["bow"] * .5 + .010, st["zr"] - .008
    for k in st["extras"]:
        if k == "taxi":
            z0 = st["zh"] + (st["zr"] - st["zh"]) * .16 + .030
        elif k == "lightbar":
            z0 = st["zh"] * .55 + st["zr"] * .45 + .030
        elif k == "medic":
            z0 = st["zh"] + .075
        elif k == "dish":
            z1 = car.hull.ztl - .30 - .095
        elif k == "airhorns":
            z0 = st["zh"] + .110
    zs = np.linspace(z0, z1, 9)
    half = float(np.min(car.hull.R(zs))) * .97
    if st["gull"]:       # the leaves take the roof beside the hinge along
        half = min(half, st["gull"]["x"] - .004)
    if z1 - z0 > 3.2 * half:       # a long roof: in its middle
        mid = (z0 + z1) / 2
        z0, z1 = mid - 1.6 * half, mid + 1.6 * half
    return (z0, z1, half) if z1 - z0 > .05 and half > .03 else None


def _drop(tri, nrm, x, z):
    """The highest surface over (x, z)."""
    a, b, c = tri[:, 0], tri[:, 1], tri[:, 2]
    d = (b[:, 2] - c[:, 2]) * (a[:, 0] - c[:, 0]) + (c[:, 0] - b[:, 0]) * (a[:, 2] - c[:, 2])
    ok = np.abs(d) > 1e-12
    d = np.where(ok, d, 1)
    u = ((b[:, 2] - c[:, 2]) * (x - c[:, 0]) + (c[:, 0] - b[:, 0]) * (z - c[:, 2])) / d
    v = ((c[:, 2] - a[:, 2]) * (x - c[:, 0]) + (a[:, 0] - c[:, 0]) * (z - c[:, 2])) / d
    w = 1 - u - v
    ok &= (u >= -1e-4) & (v >= -1e-4) & (w >= -1e-4)
    if not ok.any():
        return None
    y = np.where(ok, u * a[:, 1] + v * b[:, 1] + w * c[:, 1], -9)
    k = int(np.argmax(y))
    return y[k], unit(nrm[k, 0] * u[k] + nrm[k, 1] * v[k] + nrm[k, 2] * w[k])


def _drape(P, Q, z0, z1, half):
    g, q, miss = np.zeros((N + 1, N + 1, 3)), np.zeros((N + 1, N + 1, 3)), np.zeros((N + 1, N + 1), bool)
    for i, z in enumerate(np.linspace(z0, z1, N + 1)):
        for j, x in enumerate(np.linspace(-half, half, N + 1)):
            hit = _drop(P, Q, x, z)
            miss[i, j] = hit is None or hit[1][1] < .45
            if hit is not None:
                g[i, j], q[i, j] = (x, hit[0], z), hit[1]
    # Where the metal bends too sharply between two points, or carries a pressed rib, it would come through: raise both.
    zs, xs = np.linspace(z0, z1, N + 1), np.linspace(-half, half, N + 1)
    up = np.zeros((N + 1, N + 1))
    for i in range(N):
        for j in range(N + 1):
            for t in (.25, .5, .75):
                hit = _drop(P, Q, xs[j], zs[i] + (zs[i + 1] - zs[i]) * t)
                d = 0 if hit is None else hit[0] - g[i, j, 1] * (1 - t) - g[i + 1, j, 1] * t - .3 * LIFT
                up[i:i + 2, j] = np.maximum(up[i:i + 2, j], d)
    miss |= up > .008
    g[..., 1] += up
    return g, q, miss


def add(car):
    """After footprint.fit: on the roof as it came out."""
    at = place(car)
    if at is None:
        return
    z0, z1, half = at
    P, Q = [], []
    top = float(car.hull.C(np.linspace(z0, z1, 9)).max()) + .012       # a load that overhangs the cab is not its roof
    for name, chunks in car.m.parts.items():
        if name in ("car_paint", "car_canvas", "car_glass") or name.startswith(("car_paint_door", "car_glass_door")):
            for p, n, _ in chunks:
                t = p.reshape(-1, 3, 3)
                on = (t[..., 2].max(1) > z0) & (t[..., 2].min(1) < z1) & (np.abs(t[..., 0]).min(1) < half + .02) & (t[..., 1].max(1) < top)
                P.append(t[on]); Q.append(n.reshape(-1, 3, 3)[on])
    P, Q = np.concatenate(P), np.concatenate(Q)
    for _ in range(20):         # drawn in from the side where it would hang over the edge of the roof
        g, q, miss = _drape(P, Q, z0, z1, half)
        if not miss.any():
            break
        ends = miss[0].mean(), miss[-1].mean(), miss[:, 0].mean()
        k = int(np.argmax(ends))
        step = (z1 - z0) * .06
        z0, z1, half = z0 + step * (k == 0), z1 - step * (k == 1), half * (.93 if k == 2 else 1)
    if miss.any() or z1 - z0 < .05 or half < .03:
        return              # (the food vans: the load reaches over the cab) - the game's own card, as before
    g = g + q * LIFT
    uv = np.stack(np.meshgrid(np.linspace(1, 0, N + 1), np.linspace(0, 1, N + 1), indexing="ij")[::-1], -1)
    car.m.grid(MAT, g, q, uv)


def _clip(poly, axis, at, sign):
    """The part of a convex polygon (rows x, y, z, normal) with sign * (value - at) >= 0."""
    d = sign * (poly[:, axis] - at)
    out = []
    for k in range(len(poly)):
        a, b, da, db = poly[k], poly[(k + 1) % len(poly)], d[k], d[(k + 1) % len(poly)]
        if da >= 0:
            out.append(a)
        if (da > 0 > db) or (da < 0 < db):
            out.append(a + (b - a) * (da / (da - db)))
    return np.array(out)


def lift_off(mesh):
    """Takes the draped sheet out of the mesh, so that it is neither thinned nor refined."""
    return mesh.parts.pop(MAT, None)


def trace(mesh, sheet):
    """The patch as a copy of the roof's triangles inside the sheet's outline, a hair above them. After damage.refine."""
    if not sheet:
        return
    S, SN = np.concatenate([c[0] for c in sheet]).reshape(-1, 3, 3), np.concatenate([c[1] for c in sheet]).reshape(-1, 3, 3)
    lo, hi = S.min((0, 1)), S.max((0, 1))
    T = []
    for name, chunks in mesh.parts.items():
        if name in ("car_paint", "car_canvas", "car_glass") or name.startswith(("car_paint_door", "car_glass_door")):
            for p, n, _ in chunks:
                t = np.concatenate([p, n], 1).reshape(-1, 3, 6)
                on = (t[:, :, 0].max(1) > lo[0]) & (t[:, :, 0].min(1) < hi[0]) & (t[:, :, 2].max(1) > lo[2]) & (t[:, :, 2].min(1) < hi[2])
                T.append(t[on & (t[:, :, 4].mean(1) > .3)])
    T = np.concatenate(T)
    P, Q = T[:, :, :3], T[:, :, 3:]
    for k, t in enumerate(T):
        poly = t
        for axis, at, sign in ((0, lo[0], 1), (0, hi[0], -1), (2, lo[2], 1), (2, hi[2], -1)):
            if len(poly) > 2:
                poly = _clip(poly, axis, at, sign)
        if len(poly) < 3:
            continue
        mid = poly.mean(0)
        ref = _drop(S, SN, mid[0], mid[2])
        if ref is None or abs(ref[0] - mid[1]) > .012:       # the floor under it, a load over it
            continue
        over = [_drop(P, Q, *(q[[0, 2]] * .98 + mid[[0, 2]] * .02))[0] - (q[1] * .98 + mid[1] * .02) for q in (*poly, mid)]
        if min(over) > 1e-4:        # all of it under a marking or a rib
            continue
        n = unit(poly[:, 3:])
        uv = np.stack([(poly[:, 0] - lo[0]) / (hi[0] - lo[0]), (hi[2] - poly[:, 2]) / (hi[2] - lo[2])], 1)
        mesh.poly(MAT, poly[:, :3] + n * LIFT, n, uv)
