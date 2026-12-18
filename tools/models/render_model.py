#!/usr/bin/env python3
"""Render a model file (GLB) to a PNG without a window, straight through Blender.

The in-game view answers "how does it read on the street"; it does not answer "is the roof curved, is the door a seam,
is the window a separate panel" — the lighting, the camera's own lens and the sprite projection all sit between the
mesh and the eye. This tool opens the file itself, frames it from a few angles and writes the pictures, so a change to
a builder (tools/models/blender/build_car.py) can be judged on the mesh instead of on a screenshot of the game.

    python3 tools/models/render_model.py assets/models/cars/car_062.glb --out /tmp/car62 --views 4

Writes <out>_0.png (three-quarter front), _1.png (side), _2.png (three-quarter rear), _3.png (top) and prints a one
line report of the bounds and the triangle count of every mesh. Needs Blender 4+ in PATH (`blender -b --python ...`).
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import argparse
import json
import os
import struct
import subprocess
import sys

BLENDER = os.environ.get("BLENDER", "blender")

SCRIPT = r'''
import bpy, sys, math, json
from mathutils import Vector

argv = sys.argv[sys.argv.index("--") + 1:]
glb, out, size, samples = argv[0], argv[1], int(argv[2]), int(argv[3])
views = int(argv[4]) if len(argv) > 4 else 4

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=glb)
# Blender's glTF importer gives every armature bone an icosphere as its custom shape: it is a scene object a metre
# wide and would both show up in the render and blow the bounds up past the model (a 0.42 m pedestrian framed as a
# two-metre one). Only the meshes the file actually carries count.
shapes = set()
for o in bpy.context.scene.objects:
    if o.type == "ARMATURE":
        for b in o.pose.bones:
            if b.custom_shape:
                shapes.add(b.custom_shape.name)
meshes = [o for o in bpy.context.scene.objects if o.type == "MESH" and o.name not in shapes]
mn = Vector((1e9, 1e9, 1e9))
mx = Vector((-1e9, -1e9, -1e9))
tris = 0
names = []
for o in meshes:
    for c in o.bound_box:
        p = o.matrix_world @ Vector(c)
        for i in range(3):
            mn[i] = min(mn[i], p[i]); mx[i] = max(mx[i], p[i])
    o.data.calc_loop_triangles()
    tris += len(o.data.loop_triangles)
    names.append(o.name)
centre = (mn + mx) * 0.5
extent = max((mx - mn).x, (mx - mn).y, (mx - mn).z)
print("MODELREPORT " + json.dumps({"min": list(mn), "max": list(mx), "tris": tris, "meshes": names}))

scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = samples
scene.cycles.use_denoising = True
scene.render.resolution_x = size
scene.render.resolution_y = int(size * 0.75)
scene.render.film_transparent = False
world = bpy.data.worlds.new("w")
scene.world = world
world.use_nodes = True
world.node_tree.nodes["Background"].inputs[0].default_value = (0.42, 0.48, 0.58, 1.0)
world.node_tree.nodes["Background"].inputs[1].default_value = 1.0

sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
scene.collection.objects.link(sun)
sun.data.energy = 4.0
sun.data.angle = 0.15
sun.rotation_euler = (math.radians(52), 0.0, math.radians(35))

cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
scene.collection.objects.link(cam)
scene.camera = cam
cam.data.lens = 60

dist = extent * 2.1 + 0.15
angles = [(math.radians(35), math.radians(22)), (math.radians(90), math.radians(6)),
          (math.radians(215), math.radians(22)), (math.radians(90), math.radians(82))]
namesv = ["front34", "side", "rear34", "top"]
count = min(views, len(angles))
for i in range(count):
    yaw, pitch = angles[i]
    offset = Vector((math.cos(yaw) * math.cos(pitch), math.sin(yaw) * math.cos(pitch), math.sin(pitch))) * dist
    cam.location = centre + offset
    direction = centre - cam.location
    cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    scene.render.filepath = "%s_%d.png" % (out, i)
    bpy.ops.render.render(write_still=True)
    print("VIEW %d %s %s" % (i, namesv[i], scene.render.filepath))
'''


def main():
    parser = argparse.ArgumentParser(description="Render a GLB model to PNG files with Blender.")
    parser.add_argument("glb")
    parser.add_argument("--out", default=None, help="output prefix (default /tmp/modelview/<name>)")
    parser.add_argument("--size", type=int, default=640)
    parser.add_argument("--samples", type=int, default=24)
    parser.add_argument("--views", type=int, default=4)
    args = parser.parse_args()
    out = args.out or os.path.join("/tmp/modelview", os.path.splitext(os.path.basename(args.glb))[0])
    os.makedirs(os.path.dirname(out) or ".", exist_ok=True)
    script = "/tmp/render_model_blender.py"
    with open(script, "w", encoding="utf-8") as handle:
        handle.write(SCRIPT)
    result = subprocess.run([BLENDER, "-b", "--factory-startup", "--python", script, "--", args.glb, out,
                             str(args.size), str(args.samples), str(args.views)],
                            capture_output=True, text=True)
    tail = result.stdout.splitlines()[-6:] + result.stderr.splitlines()[-4:]
    for line in result.stdout.splitlines():
        if line.startswith("MODELREPORT") or line.startswith("VIEW "):
            print(line)
    if result.returncode != 0:
        print("\n".join(tail), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
