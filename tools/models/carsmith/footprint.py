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


BODY = ("car_paint", "car_bumper", "car_canvas")


def press(x, have, want, k=3.0):
    """|x| of points at a station whose body reaches `have` and may reach `want`: what stands outside is pressed in
    onto the outline, and the sheet metal within `k` times the excess of it gives way with it - its slope unbroken
    where the pressed band begins - while everything further in stays where it is. (One factor for the outer half of
    the station, as it was, dented the whole flank beside a fender that swept back past the picture's waist.) What
    stands on the body out there - a mirror, a handle - moves in with it."""
    exc = np.maximum(have - want, 0)
    b = np.maximum(k * exc, 1e-9)
    inner = want - b
    u = np.clip((x - inner) / (exc + b), 0, 1)
    y = inner + b * (1 - (1 - u) ** ((exc + b) / b)) + np.maximum(x - have, 0)
    return np.where((exc > 1e-6) & (x > inner), y, x)


def within(have, want, sigma):
    """Where the body is pressed to: by what it stands outside `want`, evened out along the car over `sigma`
    samples. Pressed in row by row a round nose was crumpled onto the steps of its picture's corner; the sheet metal
    is smooth first and on the pixel second."""
    return np.maximum(have - gauss(np.maximum(have - want, 0), sigma), np.minimum(have, want))      # (never further in than asked)


def finer(mesh, fn, tol=.0012, passes=5):
    """Before the points are moved by `fn`: a triangle the move would bend is split until its pieces follow it. The
    shell is fine enough; what lies under it is not - an arch's liner, a door's frame are a few long triangles, their
    corners stayed where the sheet metal between them was pressed in, and they showed through it as dark slivers.
    `tol`: how far the middle of an edge may be left behind (cells)."""
    whole = mesh.held()
    for name, chunks in mesh.parts.items():
        if "car_tyre" in name or "car_rim" in name or name.startswith(BODY):      # (a split in the shell is a crack)
            continue
        for ci, (p, n, u) in enumerate(chunks):
            if (name, ci) in whole:
                continue
            v = np.concatenate([np.asarray(p, float), np.asarray(n, float), np.asarray(u, float)], 1).reshape(-1, 3, 8)
            done = []
            for _ in range(passes):
                if not len(v):
                    break
                d = (fn(v[:, :, :3].reshape(-1, 3).copy()) - v[:, :, :3].reshape(-1, 3)).reshape(-1, 3, 3)
                mid = (v + v[:, [1, 2, 0]]) / 2                      # of the edges 0-1, 1-2, 2-0
                dm = (fn(mid[:, :, :3].reshape(-1, 3).copy()) - mid[:, :, :3].reshape(-1, 3)).reshape(-1, 3, 3)
                err = np.linalg.norm(dm - (d + d[:, [1, 2, 0]]) / 2, axis=2)
                bad = err.max(1) > tol
                done.append(v[~bad])
                if not bad.any():
                    v = v[:0]
                    break
                t, k = v[bad], err[bad].argmax(1)
                i = np.arange(len(t))
                a, b, c, m = t[i, k], t[i, (k + 1) % 3], t[i, (k + 2) % 3], mid[bad][i, k]
                v = np.concatenate([np.stack([a, m, c], 1), np.stack([m, b, c], 1)])
            o = np.concatenate(done + [v]).reshape(-1, 8)
            chunks[ci] = (o[:, :3], o[:, 3:6], o[:, 6:8])


def envelope(mesh, zs, skip=("glass",), load=9.0, only=None):
    """The widest |x| the mesh reaches at each z. Mirrors and handles (chrome amidships) are not the body. `only`:
    of the parts whose names begin so."""
    a, b = [], []
    zmax = max(abs(zs[0]), abs(zs[-1]))
    for k, v in mesh.parts.items():
        if any(s in k for s in skip) or ("turret" in k and "paint" not in k) or (only and not k.startswith(only)):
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
        s = np.clip(np.where(have > .01, want / np.maximum(have, .01), 1), 1.0, 1.30)     # (narrower: `press`, below)
        if hasattr(car, "hull") and car.st["body_rows"]:    # (the picture's width is its tyres', the body has its own)
            s = np.ones_like(s)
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
        m.press_points(pull)
    # What is wider than the picture is pressed in onto its outline.
    front = zs <= getattr(car, "load_z", 9.0) - .02
    for _ in range(2):
        have = envelope(m, zs, load=getattr(car, "load_z", 9.0), only=BODY)
        have = np.where(front, have, 0.0)
        to = within(have, want, 2.5 / 64 / (zs[1] - zs[0]))

        def squeeze(p):
            p = p.copy()
            p[:, 0] = np.sign(p[:, 0]) * press(np.abs(p[:, 0]), np.interp(p[:, 2], zs, have), np.interp(p[:, 2], zs, to))
            return p
        finer(m, squeeze)
        m.press_points(squeeze)
    # Exactly as wide as the sprite: the widest station touches the box.
    w = max(np.abs(q[0][:, 0]).max() for v in m.parts.values() for q in v if len(q[0]))
    if w < hx - 1e-5:
        g = hx / w
        m.map_points(lambda p: p * [g, 1, 1])
    m.map_points(lambda p: np.clip(p, [-hx, -9, -hz], [hx, 9, hz]))
