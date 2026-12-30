#!/usr/bin/env python3
"""Build the car models from the measured specs, in plain Python (numpy) - no Blender.

    python3 tools/models/carsmith/build.py                    # every car carsmith draws -> build/carsmith
    python3 tools/models/carsmith/build.py --only 1,51,70     # a few
    python3 tools/models/carsmith/build.py --install          # write into assets/models/cars (what the game loads)
"""
import argparse
import json
import os
import sys
import time
from concurrent.futures import ProcessPoolExecutor

os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, HERE)
import numpy as np  # noqa: E402  (after the thread limit)

COLOURS = [("emblem", (.85, .75, .20)), ("lamp_rear", (.80, .10, .10)), ("roofsign", (1.0, .88, .42)), ("beacon_red", (.92, .06, .05)), ("beacon_blue", (.08, .28, .95)),
           ("beacon_amber", (1.0, .48, .04)), ("lamp", (1.0, .94, .68)), ("glass", (.10, .13, .18)), ("chrome", (.78, .80, .84)),
           ("canvas", (.215, .250, .180)), ("trim", (.10, .10, .11)), ("tyre", (.07, .07, .08)), ("bumper", (.17, .17, .18)), ("rim", (.72, .72, .76)), ("paint", (.72, .72, .72))]
ORDER = ["car_paint", "car_glass", "car_trim", "car_chrome", "car_lamp", "car_lamp_rear", "car_tyre", "car_rim", "car_bumper"]


def colour(name):
    return next((c for k, c in COLOURS if k in name), (.7, .7, .7))


def build(number, out, specs, bits=0):
    import drawn
    import vehicles
    start = time.time()
    spec = drawn.measures(json.load(open(os.path.join(specs, "car_spec_%03d.json" % number))), specs)
    mesh = vehicles.make(spec)
    if mesh is None:
        return number, None
    drawn.apply(mesh, spec)             # from the table's box to the picture as drawn
    import belly
    import trucks
    boxes = number in trucks.WHOLE or number in trucks.ROWS
    wreck = spec["name"].startswith("Wreck")
    # What stands outside the picture's outline, onto it: rail stock, trailers, the tank and wrecks (bent already)
    # are cut to its steps; sheet metal - a car, a truck - is squeezed to the smooth line they stand for (cut, it
    # creased behind the arches, at the corners and along the sills).
    belly.trim(mesh, spec) if number in trucks.WHOLE or wreck else belly.ease(mesh, spec)
    # The floor the picture draws where the model is open; out to the outline for what is built of boxes and frames
    # (rail stock, trailers, the tank, trucks), whose outline is brackets, buffers and steps, and for a wreck, whose
    # panels were bent in from it after the fit: what lies there is its burnt floor.
    belly.fill(mesh, spec, edge=boxes or wreck, least=3 if number in trucks.ROWS and not wreck else 1)
    if "eye" in mesh.anchors:
        # The first-person view's eye, settled on the finished cabin: at the windscreen's height, clear of the roof.
        import cabincheck
        names = np.array([name for name, chunks in mesh.parts.items() for c in chunks for _ in range(len(c[0]) // 3)])
        tris = np.concatenate([np.asarray(c[0], float).reshape(-1, 3, 3) for chunks in mesh.parts.values() for c in chunks])
        mesh.anchors["eye"] = cabincheck.settle_eye(mesh.anchors["eye"][0], tris, names)[None]
    if number == 54:
        import turret
        turret.furnish(mesh)
    import lacquer
    colours = lacquer.swatches(number)
    for name, chunks in mesh.parts.items():
        if name.startswith("car_paint"):        # paint without a colour of its own wears the body's
            for i, (p, n, u) in enumerate(chunks):
                chunks[i] = (p, n, np.where(u < -.5, [.5 / len(colours), .5], u))
    mesh.extras.setdefault("car_paint", {})["lacquer"] = colours
    if spec["name"].startswith("Wreck"):        # burnt out: no varnish, and rust in patches
        for name in mesh.parts:
            if name.startswith("car_paint"):
                mesh.extras.setdefault(name, {})["burnt"] = 1
    path = os.path.join(out, "car_%03d.glb" % number)
    import damage
    lo, hi = mesh.bounds()
    size = [2 * max(hi[0], -lo[0]), 2 * max(hi[2], -lo[2])]
    import emblem
    import slim
    sheet = emblem.lift_off(mesh)
    slim.slim(mesh)
    damage.refine(mesh, number, size)
    emblem.trace(mesh, sheet)

    def hit(name, joints, weights, p):
        q, tone, d = damage.crush(joints, weights, p, hi[1], bits)
        return (p, tone * 0 + 1, d * 0) if "car_tyre" in name or "car_rim" in name else (q, tone, d)
    verts = mesh.write(path, colour, ORDER, lambda p: damage.attributes(number, p, size), hit if bits else None)
    return number, dict(name=spec["name"], tris=mesh.count(), verts=verts, size=[round(float(x), 3) for x in hi - lo], seconds=time.time() - start)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--only", default="")
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "carsmith"))
    ap.add_argument("--specs", default=os.path.join(ROOT, "tools", "specs", "cars"), help="folder of the car_spec_NNN.json")
    ap.add_argument("--install", action="store_true", help="write into assets/models/cars")
    ap.add_argument("--damaged", type=lambda s: int(s, 0), default=0, help="previews with these damage bits done (0x1F = all); not for the game")
    ap.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) // 2))
    ap.add_argument("--quiet", action="store_true", help="the summary only")
    a = ap.parse_args()
    if a.damaged and a.install:
        ap.error("--damaged is for previews")
    import vehicles
    out = os.path.join(ROOT, "assets", "models", "cars") if a.install else a.out
    os.makedirs(out, exist_ok=True)
    ids = [int(x) for x in a.only.split(",") if x.strip()] if a.only else vehicles.known()
    total, failed = 0, 0
    with ProcessPoolExecutor(a.jobs) as pool:
        jobs = [(i, pool.submit(build, i, out, a.specs, a.damaged)) for i in ids]
        for i, job in jobs:
            try:
                n, r = job.result()
            except Exception as e:
                failed += 1
                import traceback
                traceback.print_exc()
                print("car %3d FAILED: %r" % (i, e))
                continue
            if r is None:
                print("car %3d is not drawn by carsmith" % n)
                continue
            total += r["tris"]
            a.quiet or print("car %3d %-20s %6d tris %6d verts  %s  %.1f s" % (n, r["name"], r["tris"], r["verts"], r["size"], r["seconds"]))
    print("%d cars, %d triangles, %d failed -> %s" % (len(ids), total, failed, out))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
