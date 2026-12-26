# Builds a car straight into the OPEN Blender scene from its spec, with the same generator build_car.py uses.
#
#   in a running Blender (Text editor / run_python):  exec(open(".../build_car_inscene.py").read())
#     with sys.argv = ["blender", "--", "<car_spec.json>", "<collection>"]
#   or headless (a separate process, a throwaway scene):
#     blender -b --factory-startup --python tools/models/blender/build_car_inscene.py -- <car_spec.json> [collection]
#
# Why: build_car.py runs top to bottom at import and exports a GLB; this wrapper calls it with a temporary
# GLB path, moves the built "Car" object into the collection, names it after the spec and deletes the
# temporary file. No GLB is imported, so the mesh in the scene is the generator's own mesh (materials,
# sharp edges and all). A second run of the same car replaces its previous object.
import json
import os
import sys
import tempfile
import time

import bpy

def _builder():
    """build_car.py next to this file, or from REG2_BUILD_CAR / the working directory when exec'd as text."""
    here = globals().get("__file__")
    candidates = []
    if here:
        candidates.append(os.path.join(os.path.dirname(os.path.abspath(here)), "build_car.py"))
    if os.environ.get("REG2_BUILD_CAR"):
        candidates.append(os.environ["REG2_BUILD_CAR"])
    candidates.append(os.path.join(os.getcwd(), "tools", "models", "blender", "build_car.py"))
    for path in candidates:
        if path and os.path.isfile(path):
            return path
    raise SystemExit("can't find build_car.py: exec this file with __file__ set, or set REG2_BUILD_CAR")


def _skip_export(**kwargs):
    """Stand-in for the glTF export: build_car.py only checks that a file was written."""
    path = kwargs.get("filepath")
    if path:
        with open(path, "wb") as handle:
            handle.write(b"glTF")
    return {"FINISHED"}


def build(spec_path, collection="Cars"):
    builder = _builder()
    with open(spec_path, "r", encoding="utf-8") as handle:
        spec = json.load(handle)
    number = spec.get("car")
    label = "car_%03d %s" % (int(number), spec.get("name", "")) if isinstance(number, int) else spec.get("name", "Car")
    scene = bpy.context.scene
    for ob in [o for o in bpy.data.objects if o.get("reg2_car") == number and number is not None]:
        mesh = ob.data
        bpy.data.objects.remove(ob, do_unlink=True)
        if mesh is not None and mesh.users == 0:
            bpy.data.meshes.remove(mesh)
    before_objects = set(bpy.data.objects)
    before_materials = set(bpy.data.materials)
    out = os.path.join(tempfile.gettempdir(), "reg2_inscene_%d.glb" % os.getpid())
    saved_argv = sys.argv
    started = time.monotonic()
    try:
        sys.argv = ["blender", "--", spec_path, out]
        text = open(builder, "r", encoding="utf-8").read()
        # build_car.py starts by wiping the session and ends by exporting: in the open scene neither happens -
        # keep the file, and the export is stubbed to a marker file so the generator's own export check passes
        text = text.replace("bpy.ops.wm.read_factory_settings(use_empty=True)", "pass  # in-scene build keeps the open scene")
        text = text.replace("bpy.ops.object.select_all(action='SELECT')", "pass  # export skipped in-scene")
        text = text.replace("bpy.ops.export_scene.gltf(", "_skip_export(")
        source = compile(text, builder, "exec")
        headless = bpy.app.background
        exec(source, {"__name__": "__build_car_inscene__", "__file__": builder, "_skip_export": _skip_export})
    finally:
        sys.argv = saved_argv
        if os.path.exists(out):
            os.remove(out)
    new = [ob for ob in bpy.data.objects if ob not in before_objects]
    if len(new) != 1:
        raise SystemExit("build_car.py built %d objects, expected 1" % len(new))
    car = new[0]
    car.name = label
    if car.data is not None:
        car.data.name = label
    car["reg2_car"] = number if number is not None else -1
    car["reg2_spec"] = spec_path
    target = bpy.data.collections.get(collection)
    if target is None:
        target = bpy.data.collections.new(collection)
        scene.collection.children.link(target)
    for other in list(car.users_collection):
        other.objects.unlink(car)
    target.objects.link(car)
    # materials: build_car.py makes a fresh set every run; point the mesh back at the set already in the file
    # and drop the copies, so every in-scene car shares one palette
    seen = set()
    for slot in car.material_slots:
        mat = slot.material
        if mat is None or mat in seen or mat in before_materials:
            continue
        seen.add(mat)
        base = mat.name.split(".")[0]
        original = bpy.data.materials.get(base)
        if original is not None and original is not mat:
            slot.material = original
            if mat.users == 0:
                bpy.data.materials.remove(mat)
    for mat in [m for m in bpy.data.materials if m not in before_materials and m.users == 0]:
        bpy.data.materials.remove(mat)
    bpy.context.view_layer.update()
    triangles = sum(len(p.vertices) - 2 for p in car.data.polygons) if car.type == "MESH" else 0
    dims = tuple(round(v, 3) for v in car.dimensions)
    print("in-scene build: %s -> collection %r, %d tris, dims %s, %.2f s%s" % (
        car.name, target.name, triangles, dims, time.monotonic() - started, "" if headless else " (open session)"))
    return car


def _main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if not args:
        raise SystemExit("usage: build_car_inscene.py -- <car_spec.json> [collection]")
    build(args[0], args[1] if len(args) > 1 else "Cars")


if __name__ == "__main__":
    _main()
