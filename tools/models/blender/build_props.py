# Builds the prop models the 3D view stands in for the game's sprite-only objects (the car crusher and the road
# barrier), which until now were flat top-down cards (turn 268):
#
#   blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_props.py [-- out_dir]
#
#   obj_142.glb   crusher_piston_142       the press ram, one of four around the crusher's centre (1.00 x 0.875
#                                          cells of sprite art, see the definitions dump: 1.00 x 0.88 x 0.25)
#   obj_150.glb   crusher_piston_base_150  the housing behind each ram (0.66 x 0.72 cells)
#   obj_21.glb    roadblock_21             the red-and-white barrier on its two legs (0.50 x 0.28 cells)
#   obj_2.glb     bollard_2                the low concrete wall block at the foot of the stairs (0.56 x 0.19 cells)
#
# The sprite of each object was read from the game's own atlas dump (`REG2_3D_DUMPATLAS` -> tools/atlas): the crusher
# ram is a dark teal machine with two pinkish guide rails either side of the ram and a yellow hazard chevron on its
# outer face; the base is an arched housing with a warning panel; the barrier is a striped bar on two white legs.
#
# Space, as every authored model in the addons: x lateral, y up, z depth, front on -z. The game turns the front
# toward the ram's own rotation: the crusher creates its four rams at 0/270/180/90 about the centre, so each ram's
# -z is the face that presses in (Crusher::InitCrusher, Source/Crushers.cpp), and the hazard chevron sits on the
# +z face the street sees.
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
OUT = args[0] if args else os.path.join(ROOT, "assets", "models", "objects")

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'

MATERIALS = ["prop_steel_dark", "prop_steel", "prop_rail", "prop_hazard", "prop_red", "prop_white", "prop_grey",
             "prop_concrete", "prop_concrete_light", "prop_concrete_dark"]
DARK, STEEL, RAIL, HAZARD, RED, WHITE, GREY, CONCRETE, CONCRETE_LIGHT, CONCRETE_DARK = range(len(MATERIALS))
BASE_COLOUR = {
    "prop_steel_dark": (0.085, 0.160, 0.145),   # the crusher's painted teal-green machine body
    "prop_steel": (0.330, 0.380, 0.385),
    "prop_rail": (0.470, 0.330, 0.310),         # the worn pinkish guide rails of the ram
    "prop_hazard": (0.820, 0.620, 0.140),
    "prop_red": (0.700, 0.115, 0.095),
    "prop_white": (0.860, 0.860, 0.820),
    "prop_grey": (0.520, 0.530, 0.530),
    "prop_concrete": (0.180, 0.165, 0.155),          # the bollard's grey face (sprite 21: 117,109,102 -> linear)
    "prop_concrete_light": (0.330, 0.345, 0.275),    # its sunlit top (sprite row 0-1: 154,157,142)
    "prop_concrete_dark": (0.042, 0.032, 0.038),     # the shadow-cast base course (sprite row 9-11: 58,50,57)
}
ROUGHNESS = {"prop_steel": 0.38, "prop_rail": 0.42, "prop_hazard": 0.55, "prop_white": 0.55,
             "prop_concrete": 0.85, "prop_concrete_light": 0.85, "prop_concrete_dark": 0.85}
for name in MATERIALS:
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = BASE_COLOUR[name] + (1.0,)
        bsdf.inputs["Metallic"].default_value = 0.45 if name in ("prop_steel", "prop_rail") else 0.0
        bsdf.inputs["Roughness"].default_value = ROUGHNESS.get(name, 0.5)
    mat.diffuse_color = BASE_COLOUR[name] + (1.0,)

bm = bmesh.new()


def to_blender(p):
    # glTF space (x lateral, y up, z depth) into Blender's Z-up; the exporter turns it back (export_yup).
    return Vector((p[0], -p[2], p[1]))


def add_box(x0, x1, y0, y1, z0, z1, material):
    """An axis-aligned box with outward-facing faces."""
    if x0 > x1:
        x0, x1 = x1, x0
    if y0 > y1:
        y0, y1 = y1, y0
    if z0 > z1:
        z0, z1 = z1, z0
    corners = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
               (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    v = [bm.verts.new(to_blender(c)) for c in corners]
    faces = [
        (v[1], v[2], v[6], v[5]),  # +x
        (v[0], v[4], v[7], v[3]),  # -x
        (v[3], v[7], v[6], v[2]),  # +y
        (v[0], v[1], v[5], v[4]),  # -y
        (v[4], v[5], v[6], v[7]),  # +z
        (v[0], v[3], v[2], v[1]),  # -z
    ]
    for idx in faces:
        f = bm.faces.new(idx)
        f.material_index = material
        f.smooth = False


def add_slanted_leg(x0, x1, y_bot, y_top, z_bot0, z_bot1, z_top0, z_top1, material):
    """A slanted A-frame leg: the base on the ground at z_bot0..z_bot1, the top under the beam at z_top0..z_top1."""
    corners = [
        (x0, y_bot, z_bot0), (x1, y_bot, z_bot0), (x1, y_top, z_top0), (x0, y_top, z_top0),
        (x0, y_bot, z_bot1), (x1, y_bot, z_bot1), (x1, y_top, z_top1), (x0, y_top, z_top1),
    ]
    v = [bm.verts.new(to_blender(c)) for c in corners]
    for idx in ((1, 2, 6, 5), (0, 4, 7, 3), (3, 7, 6, 2), (0, 1, 5, 4), (4, 5, 6, 7), (0, 3, 2, 1)):
        f = bm.faces.new([v[i] for i in idx])
        f.material_index = material
        f.smooth = False


def export(name, path):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    # Only the materials this model actually uses: the four props share the palette but Bollard and RoadBlock use
    # three each, and appending all ten gave every file seven empty material slots.
    used = sorted({p.material_index for p in me.polygons})
    remap = {old: new for new, old in enumerate(used)}
    bm_used = [MATERIALS[i] for i in used]
    for poly in me.polygons:
        poly.material_index = remap[poly.material_index]
    for mat_name in bm_used:
        me.materials.append(bpy.data.materials[mat_name])
    ob = bpy.data.objects.new(name, me)
    scene.collection.objects.link(ob)
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    bpy.ops.export_scene.gltf(filepath=path, export_format='GLB', use_selection=True,
                              export_yup=True, export_apply=True, export_animations=False)
    mins = [min(v.co[i] for v in me.vertices) for i in range(3)]
    maxs = [max(v.co[i] for v in me.vertices) for i in range(3)]
    print("@@JSON@@" + json.dumps({"file": path, "faces": len(me.polygons),
                                  "dims": [round(maxs[i] - mins[i], 3) for i in range(3)]}))


# ---- obj_142: the crusher ram (1.00 x 0.875 footprint, 0.55 tall) -------------------------------------------
# The sprite's plan is the machine seen from above: two guide rails down the flanks, the ram between them and the
# wide plinth at the outer end. The plinth takes the full footprint; the ram face is the -z end (it presses into
# the crusher's centre) and the hazard chevron sits on +z, where the street sees it.
add_box(-0.500, 0.500, 0.000, 0.090, -0.437, 0.437, DARK)          # plinth
add_box(-0.400, -0.230, 0.090, 0.500, -0.437, 0.120, RAIL)         # guide rail, left
add_box(0.230, 0.400, 0.090, 0.500, -0.437, 0.120, RAIL)           # guide rail, right
add_box(-0.230, 0.230, 0.090, 0.230, -0.437, -0.300, STEEL)        # ram face plate (presses in, -z)
add_box(-0.230, 0.230, 0.230, 0.470, -0.430, -0.330, STEEL)        # ram body above it
add_box(-0.230, 0.230, 0.090, 0.400, -0.330, 0.330, DARK)          # the ram's carriage
add_box(-0.100, 0.100, 0.170, 0.330, 0.330, 0.420, STEEL)          # piston rod out of the back
add_box(-0.330, 0.330, 0.090, 0.420, 0.120, 0.437, DARK)           # rear housing
add_box(-0.330, 0.330, 0.420, 0.470, 0.120, 0.360, DARK)           # rear housing lip
# The sill sat on the rails' and plinth's own planes (x +-0.400, y 0.090, z +-0.437) and z-fought them; it is
# inset 4 mm on every side and still reads as the dark step under the ram.
add_box(-0.396, 0.396, 0.092, 0.148, -0.433, 0.433, DARK)          # sill along the flanks
for sx in (-0.36, -0.24, 0.24, 0.36):                              # bolt heads on the rails
    for sz in (-0.36, -0.14):
        add_box(sx - 0.022, sx + 0.022, 0.500, 0.512, sz - 0.022, sz + 0.022, STEEL)
# Hazard chevron on the outer face (+z): a yellow wedge over the plinth's back step, as the sprite paints it.
add_box(-0.180, 0.180, 0.090, 0.230, 0.437, 0.470, HAZARD)
add_box(-0.110, 0.110, 0.230, 0.280, 0.437, 0.460, HAZARD)
add_box(-0.045, 0.045, 0.280, 0.310, 0.437, 0.452, HAZARD)
export("CrusherRam", os.path.join(OUT, "obj_142.glb"))

# ---- obj_150: the piston base / housing behind each ram (0.66 x 0.72 footprint, 0.42 tall) -------------------
bm = bmesh.new()
add_box(-0.330, 0.330, 0.000, 0.240, -0.360, 0.360, DARK)          # the block
add_box(-0.280, 0.280, 0.240, 0.330, -0.330, 0.330, DARK)          # shoulders (the sprite's rounded top)
add_box(-0.200, 0.200, 0.330, 0.390, -0.280, 0.280, DARK)
add_box(-0.110, 0.110, 0.390, 0.420, -0.200, 0.200, DARK)
add_box(-0.130, 0.130, 0.030, 0.300, -0.380, -0.345, STEEL)        # the arch recess panel on -z
add_box(-0.075, 0.075, 0.060, 0.270, -0.395, -0.375, GREY)         # its inner plate
for i in range(3):                                                  # the warning bars the sprite paints yellow
    y = 0.100 + i * 0.052
    add_box(-0.052, 0.052, y, y + 0.030, -0.410, -0.395, HAZARD)
for sx in (-0.250, 0.250):                                          # legs at the back
    add_box(sx - 0.050, sx + 0.050, 0.000, 0.300, 0.300, 0.395, GREY)
export("CrusherBase", os.path.join(OUT, "obj_150.glb"))

# ---- obj_21: the road barrier (0.50 x 0.28 footprint, 0.32 tall) ---------------------------------------------
bm = bmesh.new()
SEG = 0.50 / 5.0
for i in range(5):                                                  # the striped bar: red, white, red, white, red
    x0 = -0.250 + i * SEG
    add_box(x0, x0 + SEG, 0.190, 0.300, -0.028, 0.028, RED if i % 2 == 0 else WHITE)
add_box(-0.230, 0.230, 0.095, 0.140, -0.020, 0.020, WHITE)          # the thinner lower rail
for sx in (-0.190, 0.190):                                          # the legs: a slanted A-frame either end
    # Two upright posts 27 mm clear of the beam on each side left the striped bar floating in the air; each leg
    # now leans in from the foot and meets the beam at z +-0.032.
    add_slanted_leg(sx - 0.022, sx + 0.022, 0.000, 0.315, -0.110, -0.070, -0.032, -0.002, WHITE)
    add_slanted_leg(sx - 0.022, sx + 0.022, 0.000, 0.315, 0.070, 0.110, 0.002, 0.032, WHITE)
    add_box(sx - 0.030, sx + 0.030, 0.000, 0.035, -0.130, 0.130, GREY)  # the foot binding both legs at the ground
export("RoadBlock", os.path.join(OUT, "obj_21.glb"))

# ---- obj_2: the low concrete wall block at the foot of the stairs (0.5625 x 0.1875 footprint, 0.30 tall) -------
# The sprite is 36 x 12 pixels: a light top course across the full width (rows 0-1), the grey face below it (rows
# 3-8) and a dark base course in its own shadow (rows 9-11). That is a wall block seen from above and in front: a
# long, low concrete barrier a pedestrian is stopped by, not a bollard post.
bm = bmesh.new()
HALF_W = 0.5625 * 0.5
HALF_D = 0.1875 * 0.5
add_box(-HALF_W, HALF_W, 0.000, 0.055, -HALF_D, HALF_D, CONCRETE_DARK)       # the base course
add_box(-HALF_W, HALF_W, 0.055, 0.245, -HALF_D + 0.006, HALF_D - 0.006, CONCRETE)  # the face
add_box(-HALF_W + 0.004, HALF_W - 0.004, 0.245, 0.278, -HALF_D + 0.010, HALF_D - 0.010, CONCRETE_LIGHT)
add_box(-HALF_W + 0.020, HALF_W - 0.020, 0.278, 0.300, -HALF_D + 0.026, HALF_D - 0.026, CONCRETE_LIGHT)
for sx in (-HALF_W + 0.030, HALF_W - 0.030):                                 # the two end posts the sprite draws proud
    add_box(sx - 0.028, sx + 0.028, 0.300, 0.315, -HALF_D + 0.040, HALF_D - 0.040, CONCRETE_LIGHT)
export("Bollard", os.path.join(OUT, "obj_2.glb"))
