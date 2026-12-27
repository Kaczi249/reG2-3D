"""Rebuilds every 3D model with Blender from the specs the measuring tools write.

    python3 tools/models/build_models.py --atlases "$GTA2_DIR/addons/atlases" --cars tools/specs/cars/cars.json

What it runs, in order:

  1. `tools/models/peds.py --dump-spec tools/specs/peds/ped_spec.json` — the rig's rest pose and the three builds;
  2. `tools/cars/cars.py --dump-spec tools/specs/cars` — one `car_spec_NNN.json` per car from the sprite measurements;
  3. `tools/models/carsmith/build.py` — the cars, without Blender; `tools/models/blender/build_ped.py`, `build_tree.py` — the rest, into
     `assets/models/{cars,peds,vegetation}`, and the hand-authored street props of `assets/models/objects`
     (`build_phone.py`, `build_traffic_light.py`, `build_crane_mast.py`, `build_props.py` — no spec, the art is in
     the script). `make`-less parallelism: Blender runs several builds at once;
  4. `tools/models/propsmith/build.py` — last, over them: every weapon, pickup, street prop and tree the game really
     uses. The Blender scripts of step 3 only still matter for the unused ones (bushes, tree_1, tree_2, ...).

The asset folder is the only place models are edited; a build copies what changed into `<runtime>/assets` next to the binary and the game
data folder's `addons` (`reg2_assets` target in port/cmake3d.cmake).
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import argparse
import concurrent.futures
import glob
import os
import json
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))  # tools/models
ROOT = os.path.dirname(os.path.dirname(HERE))  # the reG2-3D folder
BLENDER = os.path.join(HERE, "blender")
CARS = os.path.join(HERE, "..", "cars")


# Blender exits 0 after a Python traceback unless it is told otherwise (--python-exit-code), and a builder that
# dies half way leaves the previous .glb in place: the run looks green and the model is the old one.

def run(cmd, **kwargs):
    result = subprocess.run(cmd, capture_output=True, text=True, **kwargs)
    if result.returncode != 0:
        sys.stderr.write(result.stdout)
        sys.stderr.write(result.stderr)
        raise SystemExit("failed: %s" % " ".join(cmd))
    return result.stdout


def triangle_count(path):
    """Triangles in a .glb without loading it into Blender: the index accessors of its primitives."""
    with open(path, "rb") as handle:
        data = handle.read()
    if data[:4] != b"glTF":
        raise SystemExit("not a glb: %s" % path)
    offset, gltf = 12, None
    while offset + 8 <= len(data):
        length, kind = struct.unpack("<II", data[offset:offset + 8])
        if kind == 0x4E4F534A:
            gltf = json.loads(data[offset + 8:offset + 8 + length])
            break
        offset += 8 + length
    if gltf is None:
        raise SystemExit("no json chunk in %s" % path)
    total = 0
    for mesh in gltf.get("meshes", []):
        for primitive in mesh.get("primitives", []):
            if "indices" in primitive:
                total += int(gltf["accessors"][primitive["indices"]]["count"]) // 3
            elif "POSITION" in primitive.get("attributes", {}):
                total += int(gltf["accessors"][primitive["attributes"]["POSITION"]]["count"]) // 3
    return total


def audit(out):
    """Triangle totals per model family, printed after a build so a regression is visible in the build log."""
    groups = {}
    for root, _dirs, files in os.walk(out):
        for name in files:
            if not name.endswith(".glb"):
                continue
            path = os.path.join(root, name)
            count = triangle_count(path)
            if name.startswith("car_"):
                group = "cars"
            elif name.startswith("ped_"):
                group = "peds"
            elif name.startswith(("tree_", "bush_")):
                group = "vegetation"
            else:
                group = "objects"
            groups.setdefault(group, []).append((count, name))
    total = 0
    for group in sorted(groups):
        rows = groups[group]
        counts = [count for count, _name in rows]
        total += sum(counts)
        worst = max(rows)
        print("audit %-10s %3d models, %6d tris, min %4d, avg %6.1f, max %4d (%s)" % (
            group, len(rows), sum(counts), min(counts), sum(counts) / len(counts), worst[0], worst[1]))
    print("audit total %d triangles in %d models" % (total, sum(len(v) for v in groups.values())))


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--atlases", required=True, help="addons/atlases with car_body.json and its pages")
    parser.add_argument("--cars", default=os.path.join(ROOT, "tools", "specs", "cars", "cars.json"),
                        help="the JSON REG2_3D_CARDBG wrote (default: tools/specs/cars/cars.json)")
    parser.add_argument("--out", default=os.path.join(ROOT, "assets", "models"),
                        help="models root to write into (cars/, peds/, vegetation/ under it)")
    parser.add_argument("--specs", default=os.path.join(ROOT, "tools", "specs"), help="where the specs are written")
    parser.add_argument("--blender", default="blender", help="Blender executable")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 4, help="Blender processes to run at once")
    parser.add_argument("--only", default="", help="comma separated cars / peds / trees / bushes subset")
    args = parser.parse_args()

    car_specs = os.path.join(args.specs, "cars")
    ped_specs = os.path.join(args.specs, "peds")
    models_cars = os.path.join(args.out, "cars")
    models_peds = os.path.join(args.out, "peds")
    models_veg = os.path.join(args.out, "vegetation")
    models_objects = os.path.join(args.out, "objects")
    for folder in (args.out, car_specs, ped_specs, models_cars, models_peds, models_veg, models_objects):
        os.makedirs(folder, exist_ok=True)
    ped_spec = os.path.join(ped_specs, "ped_spec.json")

    run([sys.executable, os.path.join(HERE, "peds.py"), "--dump-spec", ped_spec])
    run([sys.executable, os.path.join(CARS, "cars.py"), "--atlases", args.atlases, "--cars", args.cars,
         "--dump-spec", car_specs])

    jobs = []
    # The three builds are numbered 0, 1, 2 in ped_spec.json; the output file names carry the ped's ordinal.
    for build_index, number in ((0, "000"), (1, "158"), (2, "316")):
        jobs.append([args.blender, "-b", "--factory-startup", "--python-exit-code", "1", "--python", os.path.join(BLENDER, "build_ped.py"),
                     "--", ped_spec, os.path.join(models_peds, "ped_%s.glb" % number), str(build_index)])
    for name in ("tree_0", "tree_1", "tree_2", "bush_0", "bush_1"):
        jobs.append([args.blender, "-b", "--factory-startup", "--python-exit-code", "1", "--python", os.path.join(BLENDER, "build_tree.py"),
                     "--", name, os.path.join(models_veg, name + ".glb")])
    # The authored street props: no spec, each script carries its own measurements. One takes the output file, the
    # rest the models folder they write their object numbers into.
    jobs.append([args.blender, "-b", "--factory-startup", "--python-exit-code", "1", "--python",
                 os.path.join(BLENDER, "build_phone.py"), "--", os.path.join(models_objects, "obj_0.glb")])
    for script in ("build_traffic_light.py", "build_crane_mast.py", "build_props.py"):
        jobs.append([args.blender, "-b", "--factory-startup", "--python-exit-code", "1", "--python",
                     os.path.join(BLENDER, script), "--", models_objects])

    wanted = {v.strip() for v in args.only.split(",") if v.strip()}
    ids = sorted(int(os.path.basename(f)[9:-5]) for f in glob.glob(os.path.join(car_specs, "car_spec_*.json")))
    ids = [i for i in ids if not wanted or any(w in "car_%03d.glb" % i or w == "cars" for w in wanted)]
    if ids:
        print(run([sys.executable, os.path.join(HERE, "carsmith", "build.py"), "--specs", car_specs, "--out",
                   models_cars, "--jobs", str(args.jobs), "--only", ",".join(map(str, ids))]).splitlines()[-1])
    if wanted:
        jobs = [job for job in jobs if any(w in os.path.basename(arg) for arg in job for w in wanted)]

    print("%d Blender builds, %d at once" % (len(jobs), args.jobs))
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        futures = {pool.submit(run, job): job for job in jobs}
        done = 0
        for future in concurrent.futures.as_completed(futures):
            future.result()
            done += 1
            if done % 10 == 0 or done == len(jobs):
                print("  %d/%d" % (done, len(jobs)))
    props = [w[:-4] if w.endswith(".glb") else w for w in sorted(wanted)]
    props = [w for w in props if w.startswith(("obj", "wpn", "tree"))]
    if props or not wanted:
        print(run([sys.executable, os.path.join(HERE, "propsmith", "build.py"), "--out", args.out, "--quiet",
                   "--only", ",".join(props)]).splitlines()[-1])
    audit(args.out)
    print("models in %s" % args.out)


if __name__ == "__main__":
    main()
