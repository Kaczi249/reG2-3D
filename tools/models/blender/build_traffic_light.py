# Builds the traffic light models the 3D view stands in for the game's two signal objects:
#
#   blender -b --factory-startup --python-exit-code 1 --python tools/blender/build_traffic_light.py [-- out_dir]
#
#   obj_170.glb   traffic_light_hull_170      the signal housing with its three unlit lenses
#   obj_255.glb   traffic_light_lighting_255  the one lit lens; the game swaps its sprite between red/green/amber
#                                             (sprite index offsets 0/1/2, Source/TrafficLights.cpp)
#
# The game's two sprites (code_obj1 548 = 22 x 20 px, 549..551 = 18 x 4 px, at 64 px per cell) are drawn at the
# object's position elevated two cells: TrafficLight::Init puts both objects at zpos + 2 with the head's base there.
# The signal hangs from the overhead gantry, so the hull model is the housing alone — the old model also carried a
# post reaching two cells down to the street, and that pole stood in the middle of the road under every gantry
# signal (turn 247). The housing's origin is the sprite's base (glTF y = 0) and the head rises 0.31 cells above it.
# In the glTF space every model in the addons is authored in: x is lateral, y is up and z is depth, the front (the
# side the approaching traffic looks at) on -z. The shader turns that into level (x, -z, y) and the game's rotation
# turns the front toward the road: -z -> west at 270, east at 90, north at 180 and south at 0.
#
# The lighting object sits 6/64 = 0.09375 cells in front of the hull (kFpThreeThirtySeconds toward the road). A
# single lens disc modelled at its origin therefore lands on the housing's lens row; the hook (frame3d.cpp
# PlaceTrafficLamp) shifts it sideways to the red, amber or green lens the sprite's offset names.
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

# Sprite-measured proportions (pixels / 64): the housing is 22 x 20 px = 0.34375 x 0.3125 cells; the lens row sits
# at the bottom of the housing, three lenses across the 18-px lighting strip (centres at 6 px pitch = 0.09375).
# The lenses are drawn larger than the sprite's 4-px bars (radius 0.042 instead of 0.030, tura 247): at the head's
# distance two cells up the 0.03-cell discs read as bare dots, and the lit lamp (obj_255) is a 48-mm glow in front
# of the bezel instead of a speck.
HEAD_W = 0.34375
HEAD_H = 0.3125
LENS_Y = 0.0625
LENS_PITCH = 0.09375
LENS_R = 0.042
# The recessed dark band the lenses sit in and the visor above it: the band has to hold the larger discs.
BAND_LO = 0.012
BAND_HI = 0.112

# Lens slots in the model's own x: red on the driver's left, amber in the middle, green on the right.
LENS_X = {"red": -LENS_PITCH, "amber": 0.0, "green": LENS_PITCH}

BASE_COLOUR = {
    "traffic_body": (0.122, 0.235, 0.278),        # the sprite's dark teal casing
    "traffic_panel": (0.160, 0.282, 0.333),       # the lighter inset panel on the casing
    "traffic_dark": (0.055, 0.100, 0.115),        # the lens recess and vent shadows
    "traffic_steel": (0.235, 0.270, 0.275),       # the post, bracket and base
    "traffic_steel_dark": (0.120, 0.140, 0.145),
    "traffic_lens_red": (0.230, 0.060, 0.060),
    "traffic_lens_amber": (0.250, 0.140, 0.045),
    "traffic_lens_green": (0.060, 0.200, 0.060),
    "traffic_lamp": (0.900, 0.900, 0.900),        # tinted at draw time from the active sprite
}
ROUGHNESS = {"traffic_steel": 0.42, "traffic_steel_dark": 0.55, "traffic_lens_red": 0.18, "traffic_lens_amber": 0.18,
             "traffic_lens_green": 0.18, "traffic_lamp": 0.16}
METALLIC = {"traffic_steel": 0.55, "traffic_steel_dark": 0.45, "traffic_lens_red": 0.1, "traffic_lens_amber": 0.1,
            "traffic_lens_green": 0.1, "traffic_lamp": 0.0}


def to_blender(p):
    # Authoring space is glTF's own (x lateral, y up, z depth); Blender is Z-up and the exporter turns it back.
    return Vector((p[0], -p[2], p[1]))


def add_box(bm, x0, x1, y0, y1, z0, z1, material):
    """An axis-aligned box with outward-facing quads."""
    corners = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
               (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    v = [bm.verts.new(to_blender(c)) for c in corners]
    faces = [
        (v[1], v[2], v[6], v[5]),  # +x
        (v[0], v[4], v[7], v[3]),        # -x
        (v[3], v[7], v[6], v[2]),        # +y
        (v[0], v[1], v[5], v[4]),        # -y
        (v[4], v[5], v[6], v[7]),        # +z
        (v[0], v[3], v[2], v[1]),        # -z
    ]
    for idx in faces:
        f = bm.faces.new(idx)
        f.material_index = material
        f.smooth = False


def add_disc(bm, cx, cy, z_front, z_back, radius, material, segments=8, cap_back=True):
    """A lens along z facing -z: front cap at z_front (the smaller z), back cap at z_back when `cap_back` is set
    (the back of a lens is buried in the housing, so its cap is hidden geometry)."""
    front = []
    back = []
    for i in range(segments):
        a = 2.0 * math.pi * i / segments
        x = cx + radius * math.cos(a)
        y = cy + radius * math.sin(a)
        front.append(bm.verts.new(to_blender((x, y, z_front))))
        back.append(bm.verts.new(to_blender((x, y, z_back))))
    # Rings run counter-clockwise seen from +z. The front cap therefore reverses to face -z, the back cap keeps
    # the order; the side quads wind tangent x +z = outward.
    f = bm.faces.new(list(reversed(front)))
    f.material_index = material
    f.smooth = False
    if cap_back:
        f = bm.faces.new(back)
        f.material_index = material
        f.smooth = False
    for i in range(segments):
        j = (i + 1) % segments
        f = bm.faces.new((front[i], front[j], back[j], back[i]))
        f.material_index = material
        f.smooth = True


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


def finish(me, names, name, out_glb):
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


# ---- obj_170: the hull (post + bracket + housing with the three unlit lenses) ------------------------------------
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.system = 'METRIC'
names = ["traffic_body", "traffic_panel", "traffic_dark", "traffic_steel_dark",
         "traffic_lens_red", "traffic_lens_amber", "traffic_lens_green"]
make_materials(names)
BODY, PANEL, DARK, STEEL_DARK, LENS_RED, LENS_AMBER, LENS_GREEN = range(7)

bm = bmesh.new()
# Cabinet: the 0.34 x 0.31 head, 0.14 deep, standing on the lens band.
add_box(bm, -HEAD_W / 2, HEAD_W / 2, BAND_HI, HEAD_H - 0.012, -0.070, 0.070, BODY)
# Top cap, slightly proud and rounded off with a second, narrower step.
add_box(bm, -HEAD_W / 2 - 0.006, HEAD_W / 2 + 0.006, HEAD_H - 0.014, HEAD_H, -0.078, 0.078, BODY)
add_box(bm, -HEAD_W / 2 + 0.028, HEAD_W / 2 - 0.028, HEAD_H, HEAD_H + 0.008, -0.058, 0.058, PANEL)
# Lighter inset panel on the casing's face (the blue-grey rectangle of the sprite).
add_box(bm, -0.090, 0.090, BAND_HI + 0.028, 0.280, -0.076, -0.066, PANEL)
# Visor/hood over the lens row, projecting toward the road.
add_box(bm, -HEAD_W / 2, HEAD_W / 2, BAND_HI, BAND_HI + 0.018, -0.105, -0.070, BODY)
# Lens band: recessed dark panel behind the lenses.
add_box(bm, -HEAD_W / 2, HEAD_W / 2, BAND_LO, BAND_HI, -0.080, 0.070, DARK)
# Bottom lip.
add_box(bm, -HEAD_W / 2 - 0.005, HEAD_W / 2 + 0.005, 0.0, BAND_LO, -0.086, 0.076, BODY)
# Back mounting plate, hung on the gantry beam.
add_box(bm, -0.070, 0.070, 0.105, 0.265, 0.070, 0.090, STEEL_DARK)
# Three unlit lenses, a touch proud of the dark band.
for name, x in (("red", LENS_X["red"]), ("amber", LENS_X["amber"]), ("green", LENS_X["green"])):
    add_disc(bm, x, LENS_Y, -0.088, -0.070, LENS_R,
             {"red": LENS_RED, "amber": LENS_AMBER, "green": LENS_GREEN}[name], segments=10, cap_back=False)

me = bpy.data.meshes.new("TrafficLightHull")
bm.to_mesh(me)
bm.free()
finish(me, names, "TrafficLightHull", os.path.join(out_dir, "obj_170.glb"))

# ---- obj_255: the lit lens ---------------------------------------------------------------------------------------
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.system = 'METRIC'
make_materials(["traffic_lamp"])
bm = bmesh.new()
# The lit disc sits in front of the housing's lens and is a little larger than it (1.02 R against the bezel's 1.0),
# with a wider rim behind it, so the lamp reads as a lit signal from across the street instead of a point.
# The lit disc's back cap lay coplanar with the rim disc's front cap at z -0.002: both backs are left out (hidden
# in the housing) and the 16-segment discs are 10-sided.
add_disc(bm, 0.0, LENS_Y, -0.016, -0.002, LENS_R * 0.86, 0, segments=10, cap_back=False)
add_disc(bm, 0.0, LENS_Y, -0.002, 0.004, LENS_R * 1.02, 0, segments=10, cap_back=False)
me = bpy.data.meshes.new("TrafficLightLamp")
bm.to_mesh(me)
bm.free()
finish(me, ["traffic_lamp"], "TrafficLightLamp", os.path.join(out_dir, "obj_255.glb"))
