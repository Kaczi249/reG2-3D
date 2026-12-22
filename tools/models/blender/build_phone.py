# Builds the phone booth model the 3D view stands in for the game's phone objects (obj_0.glb).
#
#   blender -b --factory-startup --python tools/blender/build_phone.py -- <out.glb>
#
# The authoring space is the glTF one the exporter writes as it is: x is depth (front at -x, the back wall at +x),
# y is up and z is the width. The game's model shader turns glTF (x, y, z) into level (x, -z, y) and rotates by the
# sprite's own angle with (x*c + y*s, -x*s + y*c); the phone objects carry rotation 360 (90 degrees), which maps
# local -x onto level +y (south) — exactly where the game's top-down sprite draws the booth's open front (the
# dark opening at the bottom of the sprite, handset on the back wall at the top). Building the open front on -x
# therefore keeps the model turned the same way as the sprite at every angle the map gives a phone.
#
# Sizes are in cells, the unit every other model in addons/models is built in. The sprite canvas is 32 x 30 pixels
# (0.50 x 0.47 cells) but the opaque art inside it measures 25 x 29 pixels — 0.39 x 0.453 cells. The phone objects
# carry rotation 360 (90 degrees), so the sprite's 25-pixel side (opening to back wall) becomes the world depth and
# its 29-pixel side becomes the world width: the booth's footprint is 0.453 wide and 0.39 deep. It stands 0.446
# cells to the top of its back wall, about 1.25 of a pedestrian: a real phone booth's head above a man, not the
# 0.60-cell giant the old model was next to the NPCs.
# The boxes below are authored at the old size (0.48 wide, 0.455 deep, 0.62 tall) and scaled by
# (DEPTH_SCALE, HEIGHT_SCALE, WIDTH_SCALE) in add_box.
import json
import os
import sys

import bmesh
import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
out_glb = args[0] if args else os.path.join(
    os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))), "assets", "models", "objects", "obj_0.glb")

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'

MATERIALS = ["booth_frame", "booth_dark", "booth_steel", "booth_sign", "booth_handset",
             "booth_label", "booth_ink", "booth_steel_dark", "booth_key"]
FRAME, DARK, STEEL, SIGN, HANDSET, LABEL, INK, STEEL_DARK, KEY = range(9)
BASE_COLOUR = {
    "booth_frame": (0.10, 0.26, 0.48),   # the phone's gang colour, read from the sprite at draw time
    "booth_dark": (0.030, 0.036, 0.044),
    "booth_steel": (0.40, 0.42, 0.45),
    "booth_sign": (0.62, 0.57, 0.42),
    "booth_handset": (0.70, 0.19, 0.05),
    "booth_label": (0.55, 0.54, 0.48),
    "booth_ink": (0.045, 0.075, 0.15),
    "booth_steel_dark": (0.16, 0.18, 0.21),
    "booth_key": (0.50, 0.52, 0.50),
}
METALLIC = {"booth_frame": 0.25, "booth_steel": 0.65, "booth_steel_dark": 0.55, "booth_key": 0.15}
ROUGHNESS = {"booth_steel": 0.32, "booth_steel_dark": 0.38, "booth_key": 0.42, "booth_handset": 0.38,
             "booth_label": 0.7}
for name in MATERIALS:
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        r, g, b = BASE_COLOUR[name]
        bsdf.inputs["Base Color"].default_value = (r, g, b, 1.0)
        bsdf.inputs["Metallic"].default_value = METALLIC.get(name, 0.0)
        bsdf.inputs["Roughness"].default_value = ROUGHNESS.get(name, 0.45)
    mat.diffuse_color = BASE_COLOUR[name] + (1.0,)

bm = bmesh.new()

# The old authoring size (0.48 wide, 0.455 deep, 0.62 tall) brought to the sprite's opaque art footprint (as the
# rotations put it on the map: 0.453 wide, 0.39 deep) and to the pedestrian model's height (0.446).
DEPTH_SCALE = 0.8585
HEIGHT_SCALE = 0.72
WIDTH_SCALE = 0.9440


def to_blender(p):
    # Authoring space is glTF's own (x depth, y up, z width); Blender is Z-up and the exporter turns it back.
    return Vector((p[0], -p[2], p[1]))


def add_box(x0, x1, y0, y1, z0, z1, material):
    """An axis-aligned box with outward-facing quads (the space is right-handed, so the windings carry)."""
    x0, x1 = x0 * DEPTH_SCALE, x1 * DEPTH_SCALE
    y0, y1 = y0 * HEIGHT_SCALE, y1 * HEIGHT_SCALE
    z0, z1 = z0 * WIDTH_SCALE, z1 * WIDTH_SCALE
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


# ---- the shell: the blue open alcove from the top-down sprite, dressed with the hooded payphone's mouldings ----
# The top-down sprite is a U of blue frame with the phone and its handset visible inside, so the front and the
# interior stay open (no doors, no roof slab over the whole alcove). The hood is only a lip over the back wall:
# it gives the payphone the silhouette of the reference art while leaving the handset visible from above.

# Back wall: full width, 0.07 thick (the thick blue band in the sprite), one storey-and-a-bit tall.
add_box(0.155, 0.225, 0.000, 0.590, -0.235, 0.235, FRAME)
# Side walls: full depth, 0.045 thick (the blue side bars), a little lower than the back wall.
add_box(-0.225, 0.225, 0.000, 0.540, -0.235, -0.190, FRAME)
add_box(-0.225, 0.225, 0.000, 0.540, 0.190, 0.235, FRAME)
# Slim top caps on the side walls, with rounded shoulders where they meet the hood.
add_box(-0.225, 0.155, 0.540, 0.558, -0.235, -0.190, FRAME)
add_box(-0.225, 0.155, 0.540, 0.558, 0.190, 0.235, FRAME)
add_box(-0.030, 0.155, 0.558, 0.578, -0.235, -0.190, FRAME)
add_box(-0.030, 0.155, 0.558, 0.578, 0.190, 0.235, FRAME)
# Hood over the back wall: a stepped lip projecting forward above the handset, not a roof over the alcove.
add_box(0.075, 0.155, 0.585, 0.608, -0.220, 0.220, FRAME)
add_box(0.055, 0.080, 0.565, 0.590, -0.222, 0.222, FRAME)
add_box(0.150, 0.230, 0.590, 0.620, -0.240, 0.240, FRAME)
# Raised mouldings and bolts on the outside faces of the side panels.
for sz in (-1, 1):
    z0, z1 = (0.235, 0.238) if sz > 0 else (-0.238, -0.235)
    b0, b1 = (0.238, 0.240) if sz > 0 else (-0.240, -0.238)
    add_box(-0.175, 0.120, 0.040, 0.500, z0, z1, FRAME)
    for bx in (-0.150, 0.095):
        for by in (0.065, 0.475):
            add_box(bx - 0.008, bx + 0.008, by - 0.008, by + 0.008, b0, b1, STEEL_DARK)
# Two mounting brackets on the top, with their bolt heads.
for bz in (-0.165, 0.125):
    add_box(0.155, 0.212, 0.600, 0.620, bz, bz + 0.040, STEEL)
    add_box(0.150, 0.158, 0.605, 0.615, bz + 0.012, bz + 0.028, DARK)

# Sign strip on the hood's front lip (the cream band the sprite has across the top).
add_box(0.051, 0.060, 0.568, 0.587, -0.145, 0.145, SIGN)
add_box(0.048, 0.053, 0.576, 0.579, -0.125, 0.125, INK)

# Dark kick plate along the outside of the shell: the bottom of every wall is the dirtiest part of the booth, and a
# darker band there also keeps the pale pavement from being reflected up the panels.
add_box(0.225, 0.232, 0.000, 0.030, -0.238, 0.238, DARK)
for sz in (-1, 1):
    kz0, kz1 = (0.235, 0.242) if sz > 0 else (-0.242, -0.235)
    add_box(-0.225, 0.225, 0.000, 0.030, kz0, kz1, DARK)
# Panel seams across the side walls and the back: a shallow recessed groove reads as sheet metal bolted together.
for sz in (-1, 1):
    gz0, gz1 = (0.235, 0.2375) if sz > 0 else (-0.2375, -0.235)
    add_box(-0.220, 0.220, 0.258, 0.268, gz0, gz1, DARK)
    add_box(-0.220, 0.220, 0.500, 0.510, gz0, gz1, DARK)
add_box(0.225, 0.228, 0.258, 0.268, -0.235, 0.235, DARK)
add_box(0.225, 0.228, 0.500, 0.510, -0.235, 0.235, DARK)

# ---- the phone unit on the back wall, facing the open front (-x) ----------------------------------------------
# Dark mounting plate and chassis, brushed steel face, keypad pad with 12 raised light keys, coin mechanism,
# instruction plates with printed lines, corner screws, and a stainless coin-return box with a steel shelf.
add_box(0.148, 0.158, 0.220, 0.478, -0.128, 0.118, DARK)
add_box(0.088, 0.152, 0.238, 0.462, -0.118, 0.108, DARK)
# Dark bezel around the steel face.
add_box(0.078, 0.090, 0.252, 0.455, -0.112, 0.102, DARK)
# Steel face plate.
add_box(0.064, 0.080, 0.264, 0.444, -0.100, 0.090, STEEL)
# Corner screws on the face plate.
for sy in (0.270, 0.438):
    for sz in (-0.094, 0.084):
        add_box(0.059, 0.066, sy - 0.004, sy + 0.004, sz - 0.004, sz + 0.004, STEEL_DARK)

# Coin slot plate, top left of the face: a dark vertical slot in a brushed plate.
add_box(0.056, 0.066, 0.408, 0.438, -0.092, -0.036, STEEL_DARK)
add_box(0.051, 0.058, 0.416, 0.432, -0.069, -0.060, DARK)
add_box(0.052, 0.058, 0.420, 0.428, -0.086, -0.078, STEEL)
# Top-right instruction/brand plate with two printed ink lines.
add_box(0.056, 0.066, 0.412, 0.438, -0.028, 0.084, LABEL)
add_box(0.052, 0.058, 0.429, 0.433, -0.021, 0.075, INK)
add_box(0.052, 0.058, 0.419, 0.422, -0.021, 0.044, INK)
add_box(0.052, 0.058, 0.419, 0.422, 0.052, 0.075, INK)
# Left instruction plate above the keypad, four printed lines.
add_box(0.056, 0.066, 0.328, 0.398, -0.094, -0.008, LABEL)
for i in range(4):
    ly = 0.386 - i * 0.014
    add_box(0.052, 0.058, ly - 0.0025, ly + 0.0025, -0.087, -0.015 - (0.014 if i == 3 else 0.0), INK)
# Keypad: dark recessed pad with four rows of three raised keys.
add_box(0.058, 0.067, 0.318, 0.404, 0.002, 0.090, DARK)
for row in range(4):
    for col in range(3):
        kz = 0.011 + col * 0.027
        ky = 0.393 - row * 0.020
        add_box(0.050, 0.060, ky - 0.008, ky + 0.008, kz, kz + 0.018, KEY)
# Lower instruction plate across the face, two lines.
add_box(0.056, 0.066, 0.298, 0.318, -0.092, 0.082, LABEL)
add_box(0.052, 0.058, 0.311, 0.314, -0.084, 0.074, INK)
add_box(0.052, 0.058, 0.303, 0.306, -0.084, 0.010, INK)
# Coin return: stainless box lower left, dark scoop, with a small steel lip.
add_box(0.050, 0.088, 0.248, 0.296, -0.098, -0.020, STEEL)
add_box(0.045, 0.054, 0.255, 0.282, -0.089, -0.029, DARK)
add_box(0.046, 0.056, 0.282, 0.290, -0.092, -0.026, STEEL)
# Small stainless key panel lower right with a dark lock.
add_box(0.056, 0.066, 0.252, 0.292, 0.000, 0.088, STEEL_DARK)
add_box(0.051, 0.058, 0.268, 0.278, 0.038, 0.048, DARK)
add_box(0.051, 0.058, 0.260, 0.266, 0.040, 0.046, STEEL)

# The steel shelf under the phone, with its dark lip and two brackets.
add_box(0.060, 0.155, 0.225, 0.245, -0.135, 0.130, STEEL)
add_box(0.050, 0.062, 0.225, 0.245, -0.135, 0.130, DARK)
for sz in (-1, 1):
    zc = 0.105 * sz
    add_box(0.085, 0.150, 0.200, 0.226, zc - 0.014, zc + 0.014, STEEL_DARK)

# Handset: stepped orange bar with ear/mouth cups at both ends, dark cradle pegs and a coiled cord.
add_box(0.042, 0.092, 0.488, 0.522, -0.104, 0.104, HANDSET)
add_box(0.036, 0.048, 0.493, 0.517, -0.086, 0.086, HANDSET)
for sz in (-1, 1):
    z0, z1 = (0.104, 0.152) if sz > 0 else (-0.156, -0.108)
    add_box(0.034, 0.098, 0.466, 0.526, z0, z1, HANDSET)
    add_box(0.042, 0.090, 0.450, 0.474, z0 + 0.006, z1 - 0.006, HANDSET)
    add_box(0.050, 0.082, 0.444, 0.454, z0 + 0.014, z1 - 0.014, HANDSET)
    add_box(0.095, 0.150, 0.456, 0.478, 0.072 * sz - 0.010, 0.072 * sz + 0.010, DARK)
    add_box(0.095, 0.150, 0.502, 0.522, 0.076 * sz - 0.010, 0.076 * sz + 0.010, DARK)
# Coiled cord: short alternating links from the left cup down the wall, then a lead into the body.
for i in range(6):
    cy = 0.444 - i * 0.014
    cx = 0.108 if i % 2 == 0 else 0.122
    add_box(cx, cx + 0.014, cy - 0.010, cy + 0.002, -0.148, -0.124, DARK)
add_box(0.104, 0.152, 0.336, 0.354, -0.146, -0.114, DARK)
add_box(0.096, 0.152, 0.318, 0.342, -0.144, 0.000, DARK)

me = bpy.data.meshes.new("PhoneBooth")
bm.to_mesh(me)
bm.free()
for name in MATERIALS:
    me.materials.append(bpy.data.materials[name])
ob = bpy.data.objects.new("PhoneBooth", me)
scene.collection.objects.link(ob)

bpy.ops.object.select_all(action='SELECT')
bpy.ops.export_scene.gltf(filepath=out_glb, export_format='GLB', use_selection=True,
                          export_yup=True, export_apply=True, export_animations=False)

mins = [min(v.co[i] for v in me.vertices) for i in range(3)]
maxs = [max(v.co[i] for v in me.vertices) for i in range(3)]
print("@@JSON@@" + json.dumps({"file": out_glb, "tris": len(me.loop_triangles) or sum(len(p.vertices) - 2 for p in me.polygons),
                              "faces": len(me.polygons), "materials": [m.name for m in me.materials],
                              "dims_blender": [round(maxs[i] - mins[i], 3) for i in range(3)],
                              "min_blender": [round(x, 3) for x in mins],
                              "max_blender": [round(x, 3) for x in maxs]}))
