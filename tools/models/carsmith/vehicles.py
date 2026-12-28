"""Which builder makes which car."""
import numpy as np

import interior
import styles
import trucks
from car import Car


def known():
    return sorted(set(styles.CARS) | set(trucks.ROWS) | set(trucks.WHOLE) | {84})


GROW, FOOT, TALLEST = 1.15, .20, .95    # FOOT: axles, wheels and coupling height stay; TALLEST: a block of the map is 1


def taller(mesh):
    """Vans, trucks and rail stock: everything above the wheels grows, so that they keep their lead over the cars."""
    top = mesh.bounds()[1][1]
    k = min(GROW, (TALLEST - FOOT) / (top - FOOT))
    wheel = interior.wheel_of(mesh)
    for key, p in mesh.anchors.items():
        mesh.anchors[key] = np.where(p[:, 1:2] > FOOT, p + [[0, 1, 0]] * (p[:, 1:2] - FOOT) * (k - 1), p)
    for v in mesh.parts.values():
        for i, (p, n, u) in enumerate(v):
            q, m = p.copy(), n.copy()
            up = p[:, 1] > FOOT
            q[up, 1] = FOOT + (p[up, 1] - FOOT) * k
            m[up, 1] /= k
            v[i] = q, m / np.maximum(np.linalg.norm(m, axis=1, keepdims=True), 1e-9), u
    interior.round_wheel(mesh, wheel)
    return mesh


def make(spec):
    n = spec["car"]
    if n == 26:          # the small dummy: the same sprite, drawn at two thirds
        import json, os
        here = os.path.dirname(os.path.abspath(__file__))
        big = json.load(open(os.path.join(here, "..", "..", "..", "tools", "specs", "cars", "car_spec_023.json")))
        k = spec["size_px"][1] / float(big["size_px"][1])
        mesh = make(big)
        wheel = interior.wheel_of(mesh)
        mesh.map_points(lambda p: p * k)
        w = spec["size_px"][0] / 128.0
        g = w / max(abs(mesh.bounds()[0][0]), mesh.bounds()[1][0])
        mesh.map_points(lambda p: p * [g, 1, 1])
        interior.round_wheel(mesh, wheel, k)
        return mesh
    if n in trucks.WHOLE:
        return taller(trucks.WHOLE[n](spec))
    st = styles.resolve(spec)
    if st is None:
        return None
    mesh = (trucks.Truck if n in trucks.ROWS else Car)(spec, st).build()
    return taller(mesh) if st["family"] == "van" else mesh
