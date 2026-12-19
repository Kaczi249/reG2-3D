# Builds the mast that holds the dock crane's raised arm (Source/Cranes.cpp: crane_base_137).
#
#   blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_crane_mast.py [-- out_dir]
#
#   obj_137.glb   crane_base_137   the tower: lattice legs, frames, bracing, footing and the platform the turntable
#                                  sits on, one cell tall (the quay up to the jib plane the arm is drawn at)
#
# The rest of the crane is the game's own sprite art, laid flat at the crane's own height by AddCraneArt (frame3d.cpp):
# the model here is only the post the raised arm stands on, so it matches the art's own proportions from the sprites
# (code_obj1 259..268) and is one map block high — it was a full five-cell tower before, which the user called too
# tall, and the game itself draws none of the crane's height in the top-down view.
#
# Authoring space is the addons' own (x lateral, y up, z depth), three cells to a side of the tower's centre.
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
out_dir = args[0] if args else os.path.join(
    os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))), "assets", "models", "objects")
os.makedirs(out_dir, exist_ok=True)

# One map block: the tower runs from the quay (0) to the plane the arm is drawn at (kCraneArmLift in frame3d.cpp).
MAST_HEIGHT = 1.0
TOWER_HALF = 0.34      # half the tower's section: the legs stand on the corners of a 0.68-cell square

BASE_COLOUR = {
    "crane_yellow": (0.72, 0.50, 0.07),        # the tower steel
    "crane_yellow_dark": (0.50, 0.34, 0.05),   # bracing and shadowed plates
    "crane_steel_dark": (0.22, 0.23, 0.22),
    "crane_dark": (0.10, 0.11, 0.11),          # the platform and the pads
    "crane_base": (0.13, 0.18, 0.17),          # the dark base casting of the tower (sprite 268)
}
ROUGHNESS = {"crane_steel_dark": 0.5}
METALLIC = {"crane_yellow": 0.25, "crane_yellow_dark": 0.2}

MATERIAL_NAMES = list(BASE_COLOUR.keys())

def to_blender(p):
    # Authoring space is glTF's own (x lateral, y up, z depth); Blender is Z-up and the exporter turns it back.
    return Vector((p[0], -p[2], p[1]))


def add_box(bm, x0, x1, y0, y1, z0, z1, material):
    corners = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
               (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    v = [bm.verts.new(to_blender(c)) for c in corners]
    faces = [(v[1], v[2], v[6], v[5]), (v[0], v[4], v[7], v[3]), (v[3], v[7], v[6], v[2]),
             (v[0], v[1], v[5], v[4]), (v[4], v[5], v[6], v[7]), (v[0], v[3], v[2], v[1])]
    for idx in faces:
        f = bm.faces.new(idx)
        f.material_index = material
        f.smooth = False


def add_tube(bm, p0, p1, radius, material, sides=6):
    """A closed cylinder between two authoring-space points."""
    a = to_blender(p0)
    b = to_blender(p1)
    axis = b - a
    length = axis.length
    if length < 1e-6:
        return
    axis.normalize()
    # Any two vectors across the axis: the ring is the same either way, so the free choice costs nothing.
    helper = Vector((0.0, 0.0, 1.0)) if abs(axis.z) < 0.9 else Vector((1.0, 0.0, 0.0))
    u = axis.cross(helper).normalized()
    v = axis.cross(u).normalized()
    ring_a = []
    ring_b = []
    for i in range(sides):
        ang = 2.0 * math.pi * i / sides
        off = u * math.cos(ang) + v * math.sin(ang)
        ring_a.append(bm.verts.new(a + off * radius))
        ring_b.append(bm.verts.new(b + off * radius))
    f = bm.faces.new(list(reversed(ring_a)))
    f.material_index = material
    f.smooth = False
    f = bm.faces.new(ring_b)
    f.material_index = material
    f.smooth = False
    for i in range(sides):
        j = (i + 1) % sides
        f = bm.faces.new((ring_a[i], ring_a[j], ring_b[j], ring_b[i]))
        f.material_index = material
        f.smooth = True


def add_drum(bm, cx, cz, radius, y0, y1, material, sides=12):
    """A vertical cylinder (a turntable, a wheel hub) as a ring of quads with both caps."""
    bottom = []
    top = []
    for i in range(sides):
        ang = 2.0 * math.pi * i / sides
        x = cx + radius * math.cos(ang)
        z = cz + radius * math.sin(ang)
        bottom.append(bm.verts.new(to_blender((x, y0, z))))
        top.append(bm.verts.new(to_blender((x, y1, z))))
    f = bm.faces.new(list(reversed(bottom)))
    f.material_index = material
    f.smooth = False
    f = bm.faces.new(top)
    f.material_index = material
    f.smooth = False
    for i in range(sides):
        j = (i + 1) % sides
        f = bm.faces.new((bottom[i], bottom[j], top[j], top[i]))
        f.material_index = material
        f.smooth = True


def make_materials():
    for name in MATERIAL_NAMES:
        mat = bpy.data.materials.new(name)
        mat.use_nodes = True
        bsdf = mat.node_tree.nodes.get("Principled BSDF")
        if bsdf:
            r, g, b = BASE_COLOUR[name]
            bsdf.inputs["Base Color"].default_value = (r, g, b, 1.0)
            bsdf.inputs["Metallic"].default_value = METALLIC.get(name, 0.0)
            bsdf.inputs["Roughness"].default_value = ROUGHNESS.get(name, 0.55)
        mat.diffuse_color = BASE_COLOUR[name] + (1.0,)


def reset(materials):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = 'METRIC'
    make_materials()
    return {name: materials.index(name) for name in MATERIAL_NAMES}


def finish(bm, me_name, out_name, out_glb):
    me = bpy.data.meshes.new(me_name)
    bm.to_mesh(me)
    bm.free()
    for name in MATERIAL_NAMES:
        me.materials.append(bpy.data.materials[name])
    ob = bpy.data.objects.new(me_name, me)
    bpy.context.scene.collection.objects.link(ob)
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.export_scene.gltf(filepath=out_glb, export_format='GLB', use_selection=True,
                              export_yup=True, export_apply=True, export_animations=False)
    mins = [min(v.co[i] for v in me.vertices) for i in range(3)]
    maxs = [max(v.co[i] for v in me.vertices) for i in range(3)]
    print("@@JSON@@" + json.dumps({
        "file": out_glb, "tris": sum(len(p.vertices) - 2 for p in me.polygons), "faces": len(me.polygons),
        "dims_blender": [round(maxs[i] - mins[i], 3) for i in range(3)],
        "min_blender": [round(x, 3) for x in mins], "max_blender": [round(x, 3) for x in maxs]}))




BASE_NAMES = ["crane_yellow", "crane_yellow_dark", "crane_steel_dark", "crane_dark", "crane_base"]


# ---- obj_137: the mast, from the quay to the jib plane -----------------------------------------------------------
M = reset(BASE_NAMES)
YELLOW, YELLOW_D, STEEL_D, DARK, BASE = (M["crane_yellow"], M["crane_yellow_dark"], M["crane_steel_dark"],
                                         M["crane_dark"], M["crane_base"])
bm = bmesh.new()
# Footing: the dark casting the sprite draws under the legs, with a pad under each leg.
add_box(bm, -0.46, 0.46, 0.0, 0.12, -0.46, 0.46, BASE)
for sx in (-1.0, 1.0):
    for sz in (-1.0, 1.0):
        add_box(bm, sx * TOWER_HALF - 0.07, sx * TOWER_HALF + 0.07, 0.12, 0.16,
                sz * TOWER_HALF - 0.07, sz * TOWER_HALF + 0.07, DARK)
        add_tube(bm, (sx * TOWER_HALF, 0.14, sz * TOWER_HALF), (sx * TOWER_HALF, MAST_HEIGHT - 0.10, sz * TOWER_HALF),
                 0.048, YELLOW, sides=8)
# One frame half way up and the platform the turntable sits on: two bays of bracing in the one cell of height.
bays = [0.14, 0.52, MAST_HEIGHT - 0.10]
for y in bays:
    for s in (-1.0, 1.0):
        add_tube(bm, (-TOWER_HALF, y, s * TOWER_HALF), (TOWER_HALF, y, s * TOWER_HALF), 0.032, YELLOW_D)
        add_tube(bm, (s * TOWER_HALF, y, -TOWER_HALF), (s * TOWER_HALF, y, TOWER_HALF), 0.032, YELLOW_D)
for i in range(len(bays) - 1):
    y0, y1 = bays[i], bays[i + 1]
    for s in (-1.0, 1.0):
        add_tube(bm, (-TOWER_HALF, y0, s * TOWER_HALF), (TOWER_HALF, y1, s * TOWER_HALF), 0.022, YELLOW_D)
        add_tube(bm, (TOWER_HALF, y0, s * TOWER_HALF), (-TOWER_HALF, y1, s * TOWER_HALF), 0.022, YELLOW_D)
        add_tube(bm, (s * TOWER_HALF, y0, -TOWER_HALF), (s * TOWER_HALF, y1, TOWER_HALF), 0.022, YELLOW_D)
        add_tube(bm, (s * TOWER_HALF, y0, TOWER_HALF), (s * TOWER_HALF, y1, -TOWER_HALF), 0.022, YELLOW_D)
# The platform the turntable sits on.
add_box(bm, -0.42, 0.42, MAST_HEIGHT - 0.10, MAST_HEIGHT - 0.03, -0.42, 0.42, DARK)
finish(bm, "CraneMast", "CraneMast", os.path.join(out_dir, "obj_137.glb"))
