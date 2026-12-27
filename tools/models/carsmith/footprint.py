"""The sprite is the collision box and the art of the top-down mode, so the model has to cover it exactly.

The last step of every build: stretch the car to the sprite's length, then pull the sides of the body shell onto the
sprite's outline, station by station. The shell was drawn from that outline already; what is left are arch lips,
bumpers and smoothing. A truck's load and the rail stock are flat boxes, which cannot be pulled without buckling: they
carry a skirt drawn along the outline instead (trucks.apron), and only the cab in front of `load_z` is pulled.
"""
import numpy as np

from core import smoothstep
from hull import gauss

N = 180


def envelope(mesh, zs, skip=("glass",), load=9.0):
    """The widest |x| the mesh reaches at each z. Mirrors and handles (chrome amidships) are not the body."""
    a, b = [], []
    zmax = max(abs(zs[0]), abs(zs[-1]))
    for k, v in mesh.parts.items():
        if any(s in k for s in skip) or ("turret" in k and "paint" not in k):
            continue
        for p, _, _ in v:
            t = p.reshape(-1, 3, 3)
            if "chrome" in k:       # (behind a truck's cab at z = load there are no mirrors, only fittings)
                t = t[(np.abs(t[:, :, 2]).min(1) > zmax - .10) | (t[:, :, 2].min(1) > load)]
            for i in range(3):
                a.append(t[:, i]); b.append(t[:, (i + 1) % 3])
    a, b = np.concatenate(a), np.concatenate(b)
    lo, hi = np.minimum(a[:, 2], b[:, 2]), np.maximum(a[:, 2], b[:, 2])
    out = np.zeros(len(zs))
    for i, z in enumerate(zs):
        m = (lo <= z) & (hi >= z)
        if m.any():
            p, q = a[m], b[m]
            d = q[:, 2] - p[:, 2]
            t = np.where(np.abs(d) > 1e-9, (z - p[:, 2]) / np.where(np.abs(d) > 1e-9, d, 1), 0)
            out[i] = np.abs(p[:, 0] + (q[:, 0] - p[:, 0]) * np.clip(t, 0, 1)).max()
    return out


def fit(car):
    m, o = car.m, car.o
    hx, hz = o.W / 2, o.L / 2
    lo, hi = m.bounds()
    # Length: what the nose lacks is made up over the first and last fifth, so doors and axles stay where they are.
    # (a hair too long, then cut flush: the bumper's face lies on the sprite's edge instead of touching it in a point)
    # (without a bumper it is the grille that comes first, and cut flush its bars would lie in its ground)
    over = .005 if car.st.get("bumper", True) else .0003
    a, b, span = -hz - over - lo[2], hz + over - hi[2], o.L * .16

    def stretch(p):
        p = p.copy()
        z = p[:, 2]
        p[:, 2] = z + a * np.clip((lo[2] + span - z) / span, 0, 1) + b * np.clip((z - hi[2] + span) / span, 0, 1)
        return p
    m.map_points(stretch)
    m.map_points(lambda p: np.clip(p, [-9, -9, -hz], [9, 9, hz]))
    for name, k in m.shy:       # bumper guards: a hair behind the bar's face, or the two would lie in each other
        if k >= len(m.parts.get(name, ())):     # (a burnt-out car has traded its chrome for soot)
            continue
        p, n, u = m.parts[name][k]
        m.parts[name][k] = (np.clip(p, [-9, -9, -hz + .0008], [9, 9, hz - .0008]), n, u)
    belt = (lambda z: np.minimum(car.hull.B(z), car.hull.belt)) if hasattr(car, "hull") else (lambda z: 9.0)
    zs = np.linspace(-hz + .002, hz - .002, N)
    want = o.width(zs)
    for _ in range(3):
        have = envelope(m, zs, load=getattr(car, "load_z", 9.0))
        s = np.clip(np.where(have > .01, want / np.maximum(have, .01), 1), .70, 1.30)
        k = np.exp(-.5 * (np.arange(-8, 9) / 3.0) ** 2)
        s[zs > getattr(car, "load_z", 9.0) - .02] = 1.0
        edge = np.abs(zs) > hz - .024      # a bumper is one bar: its last centimetres move together
        for side in (zs < 0, zs > 0):
            q = np.where(edge & side)[0]
            s[q] = s[q[-1] + 1] if zs[q[0]] < 0 else s[q[0] - 1]
        s = np.convolve(np.pad(s, 8, mode="edge"), k / k.sum(), "valid")
        # The glass house takes only the broad drift of it: bent station by station its windows would ripple.
        load = getattr(car, "load_z", 9.0) - .02
        n = zs <= load
        broad = np.where(n, gauss(np.where(n, s, s[n][-1]), 16.0), 1.0) if n.any() else np.ones(len(zs))

        def pull(p):
            p = p.copy()
            e, f = np.interp(p[:, 2], zs, have), np.interp(p[:, 2], zs, s)
            t = np.clip((np.abs(p[:, 0]) / np.maximum(e, .01) - .40) / .45, 0, 1)
            up = smoothstep(-.055, -.005, p[:, 1] - belt(p[:, 2]))
            f = f + (np.interp(p[:, 2], zs, broad) - f) * up
            p[:, 0] = np.clip(p[:, 0] * (1 + (f - 1) * t * t * (3 - 2 * t)), -hx, hx)
            return p
        m.map_points(pull)
    # Exactly as wide as the sprite: the widest station touches the box.
    w = max(np.abs(q[0][:, 0]).max() for v in m.parts.values() for q in v if len(q[0]))
    if w < hx - 1e-5:
        g = hx / w
        m.map_points(lambda p: p * [g, 1, 1])
    m.map_points(lambda p: np.clip(p, [-hx, -9, -hz], [hx, 9, hz]))
