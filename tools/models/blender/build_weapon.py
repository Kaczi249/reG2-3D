# Builds the weapon models the 3D view puts in the hands of armed pedestrians (NPCs and the player) and the
# player's own weapon:
#
#   blender -b --factory-startup --python-exit-code 1 --python tools/blender/build_weapon.py [-- out_dir]
#
#   wpn_0.glb   pistol          one-handed gun (pistol, silenced smg, dual pistol, shocker)
#   wpn_1.glb   smg             two-handed gun (smg, shotgun, rocket launcher, flamethrower, baton)
#   wpn_2.glb   molotov         a bottle (thrown weapon class)
#   wpn_3.glb   grenade         a hand grenade (thrown weapon class)
#
# Every weapon is authored directly in the pedestrian rig's rest-pose coordinates (the same frame the GLB of
# tools/blender/build_ped.py uses: x lateral with the ped's left on +x, y up, the front on -z). The right hand bone
# `Hand.R` rests at (-0.062, 0.1799, 0) and its mesh runs down from the wrist to about y = 0.15, so the grip sits in
# that fist and the barrel points down along the hanging arm (-y): the renderer draws the weapon with the hand bone's
# own skinning matrix (`uAttachMatrix`), so when the arm comes up to the aim the barrel swings forward with it —
# at the aim pose the ped faces -z, which is exactly where the barrel points once the arm is raised.
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
out_dir = args[0] if args else os.path.join(
    os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "assets", "models", "weapons")
os.makedirs(out_dir, exist_ok=True)

# The right fist in the ped rest pose (Hand.R is at x -0.062, y 0.1799).
HX = -0.062
HY = 0.164
HZ = 0.0

BASE_COLOUR = {
    "wpn_metal": (0.145, 0.150, 0.160),      # gunmetal
    "wpn_dark": (0.035, 0.036, 0.040),       # bores, sights, grips
    "wpn_grip": (0.070, 0.062, 0.055),       # dark checkered grip
    "wpn_wood": (0.230, 0.150, 0.075),       # smg stock
    "wpn_bottle": (0.120, 0.230, 0.110),     # green glass
    "wpn_rag": (0.720, 0.700, 0.620),        # the burning rag
    "wpn_grenade": (0.105, 0.130, 0.085),    # olive drab
}
ROUGHNESS = {"wpn_metal": 0.38, "wpn_dark": 0.55, "wpn_grip": 0.75, "wpn_wood": 0.65, "wpn_bottle": 0.18,
             "wpn_rag": 0.90, "wpn_grenade": 0.60}
METALLIC = {"wpn_metal": 0.65, "wpn_dark": 0.30, "wpn_bottle": 0.05, "wpn_grenade": 0.15}


def to_blender(p):
    """glTF/ped-rest space (x lateral, y up, z depth) -> Blender (Z up, -Y forward)."""
    return Vector((p[0], -p[2], p[1]))


def add_box(bm, x0, x1, y0, y1, z0, z1, material, smooth=False):
    corners = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
               (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    v = [bm.verts.new(to_blender(c)) for c in corners]
    quads = [
        (v[1], v[2], v[6], v[5]),  # +x
        (v[0], v[4], v[7], v[3]),  # -x
        (v[3], v[7], v[6], v[2]),  # +y
        (v[0], v[1], v[5], v[4]),  # -y
        (v[4], v[5], v[6], v[7]),  # +z
        (v[0], v[3], v[2], v[1]),  # -z
    ]
    for idx in quads:
        f = bm.faces.new(idx)
        f.material_index = material
        f.smooth = smooth


def add_tube(bm, rings, material, sides=10, z_centre=0.0):
    """A closed tube along y through (y, radius) rings, circular in the x/z plane."""
    loops = []
    for y, r in rings:
        loop = []
        for i in range(sides):
            a = 2.0 * math.pi * i / sides
            loop.append(bm.verts.new(to_blender((HX + r * math.cos(a), y, z_centre + r * math.sin(a)))))
        loops.append(loop)
    for k in range(len(loops) - 1):
        a, b = loops[k], loops[k + 1]
        for i in range(sides):
            j = (i + 1) % sides
            f = bm.faces.new((a[i], b[i], b[j], a[j]))
            f.material_index = material
            f.smooth = True
    # End caps.
    for loop, reverse in ((loops[0], False), (loops[-1], True)):
        f = bm.faces.new(list(reversed(loop)) if reverse else loop)
        f.material_index = material
        f.smooth = False


def make_materials(names):
    for name in names:
        mat = bpy.data.materials.new(name)
        mat.use_nodes = True
        bsdf = mat.node_tree.nodes.get("Principled BSDF")
        if bsdf:
            r, g, b = BASE_COLOUR[name]
            bsdf.inputs["Base Color"].default_value = (r, g, b, 1.0)
            bsdf.inputs["Metallic"].default_value = METALLIC.get(name, 0.0)
            bsdf.inputs["Roughness"].default_value = ROUGHNESS.get(name, 0.5)
        mat.diffuse_color = BASE_COLOUR[name] + (1.0,)


def finish(bm, names, name, out_glb):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for n in names:
        me.materials.append(bpy.data.materials[n])
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.export_scene.gltf(filepath=out_glb, export_format='GLB', use_selection=True,
                              export_yup=True, export_apply=True, export_animations=False)
    mins = [min(v.co[i] for v in me.vertices) for i in range(3)]
    maxs = [max(v.co[i] for v in me.vertices) for i in range(3)]
    print("@@JSON@@" + json.dumps({
        "file": out_glb, "tris": sum(len(p.vertices) - 2 for p in me.polygons), "faces": len(me.polygons),
        "materials": [m.name for m in me.materials],
        "dims_blender": [round(maxs[i] - mins[i], 3) for i in range(3)],
        "min_blender": [round(x, 3) for x in mins], "max_blender": [round(x, 3) for x in maxs]}))


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = 'METRIC'


# ---- wpn_0: pistol ------------------------------------------------------------------------------------------------
reset()
names = ["wpn_metal", "wpn_dark", "wpn_grip"]
make_materials(names)
METAL, DARK, GRIP = range(3)
bm = bmesh.new()
# The grip, inside the fist: a slab the fingers close around.
add_box(bm, HX - 0.008, HX + 0.008, HY - 0.017, HY + 0.020, HZ - 0.010, HZ + 0.010, GRIP)
# The slide/barrel: from just above the fist down past it, the barrel axis along the arm (-y). It sits a touch
# forward (-z) of the grip so the slide's top reads when the arm comes up to the aim.
add_box(bm, HX - 0.0065, HX + 0.0065, HY - 0.088, HY + 0.006, HZ - 0.014, HZ + 0.006, METAL)
# Muzzle block and the dark bore.
add_box(bm, HX - 0.0045, HX + 0.0045, HY - 0.096, HY - 0.086, HZ - 0.011, HZ + 0.003, DARK)
# Trigger guard on the back (+z) side of the frame: a thin loop standing off the grip.
add_box(bm, HX - 0.003, HX + 0.003, HY - 0.030, HY - 0.004, HZ + 0.006, HZ + 0.024, METAL)
add_box(bm, HX - 0.003, HX + 0.003, HY - 0.034, HY - 0.028, HZ + 0.006, HZ + 0.026, DARK)
# Hammer and rear sight at the top end (toward the wrist).
add_box(bm, HX - 0.003, HX + 0.003, HY + 0.006, HY + 0.020, HZ - 0.016, HZ - 0.010, DARK)
add_box(bm, HX - 0.002, HX + 0.002, HY - 0.082, HY - 0.078, HZ - 0.017, HZ - 0.013, DARK)
finish(bm, names, "WeaponPistol", os.path.join(out_dir, "wpn_0.glb"))

# ---- wpn_1: smg (submachine gun / long two-handed gun) -----------------------------------------------------------
reset()
names = ["wpn_metal", "wpn_dark", "wpn_grip", "wpn_wood"]
make_materials(names)
METAL, DARK, GRIP, WOOD = range(4)
bm = bmesh.new()
# The receiver along the arm: from above the fist down to the barrel.
add_box(bm, HX - 0.0075, HX + 0.0075, HY - 0.060, HY + 0.040, HZ - 0.016, HZ + 0.012, METAL)
# Grip in the fist.
add_box(bm, HX - 0.008, HX + 0.008, HY - 0.020, HY + 0.022, HZ - 0.009, HZ + 0.012, GRIP)
# Magazine: sticking out the side that points down when aiming (+z at rest).
add_box(bm, HX - 0.0055, HX + 0.0055, HY - 0.050, HY - 0.004, HZ + 0.008, HZ + 0.044, METAL)
add_box(bm, HX - 0.0045, HX + 0.0045, HY - 0.054, HY - 0.050, HZ + 0.008, HZ + 0.046, DARK)
# Barrel and shroud below the receiver.
add_box(bm, HX - 0.0045, HX + 0.0045, HY - 0.140, HY - 0.060, HZ - 0.011, HZ + 0.005, METAL)
add_box(bm, HX - 0.0060, HX + 0.0060, HY - 0.085, HY - 0.078, HZ - 0.013, HZ + 0.007, DARK)
# Muzzle and front sight.
add_box(bm, HX - 0.0035, HX + 0.0035, HY - 0.148, HY - 0.140, HZ - 0.010, HZ + 0.004, DARK)
add_box(bm, HX - 0.002, HX + 0.002, HY - 0.138, HY - 0.128, HZ - 0.015, HZ - 0.011, DARK)
# Stock toward the shoulder (+y at rest; back when aiming).
add_box(bm, HX - 0.0045, HX + 0.0045, HY + 0.040, HY + 0.060, HZ - 0.009, HZ + 0.007, METAL)
add_box(bm, HX - 0.0060, HX + 0.0060, HY + 0.060, HY + 0.105, HZ - 0.007, HZ + 0.009, WOOD)
add_box(bm, HX - 0.0065, HX + 0.0065, HY + 0.105, HY + 0.113, HZ - 0.008, HZ + 0.010, DARK)
finish(bm, names, "WeaponSmg", os.path.join(out_dir, "wpn_1.glb"))

# ---- wpn_2: molotov bottle ----------------------------------------------------------------------------------------
reset()
names = ["wpn_bottle", "wpn_rag", "wpn_dark"]
make_materials(names)
GLASS, RAG, DARK = range(3)
bm = bmesh.new()
# Bottle body in the fist, neck up toward the wrist (+y at rest), the rag out of the mouth.
add_tube(bm, [(HY - 0.048, 0.006), (HY - 0.044, 0.012), (HY + 0.012, 0.012), (HY + 0.024, 0.007),
              (HY + 0.040, 0.0045), (HY + 0.052, 0.0045)], GLASS, sides=10)
add_tube(bm, [(HY + 0.052, 0.0040), (HY + 0.058, 0.0050), (HY + 0.070, 0.0040), (HY + 0.082, 0.0015)], RAG,
         sides=8)
add_box(bm, HX - 0.009, HX + 0.009, HY - 0.030, HY - 0.012, HZ - 0.012, HZ + 0.012, DARK)
finish(bm, names, "WeaponMolotov", os.path.join(out_dir, "wpn_2.glb"))

# ---- wpn_3: hand grenade ------------------------------------------------------------------------------------------
reset()
names = ["wpn_grenade", "wpn_metal", "wpn_dark"]
make_materials(names)
BODY, METAL, DARK = range(3)
bm = bmesh.new()
# An egg-shaped body around the fist, cap and lever (the pin spoon) on top.
add_tube(bm, [(HY - 0.038, 0.008), (HY - 0.030, 0.015), (HY - 0.016, 0.018), (HY + 0.000, 0.016),
              (HY + 0.010, 0.010), (HY + 0.014, 0.006)], BODY, sides=10)
add_box(bm, HX - 0.006, HX + 0.006, HY + 0.014, HY + 0.024, HZ - 0.006, HZ + 0.006, METAL)
add_box(bm, HX - 0.0025, HX + 0.0025, HY + 0.020, HY + 0.030, HZ + 0.007, HZ + 0.011, DARK)
finish(bm, names, "WeaponGrenade", os.path.join(out_dir, "wpn_3.glb"))
