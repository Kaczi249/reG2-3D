# Builds the dock crane the 3D view stands in for the game's crane objects (Source/Cranes.cpp: InitCrane).
#
#   blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_crane.py [-- out_dir]
#
#   obj_137.glb   crane_base_137          the tower: lattice legs, frames and bracing, ground to the jib plane
#   obj_135.glb   crane_rotor_135         the turntable, machinery deck, operator cab and the A-frame with the stays
#   obj_252.glb   crane_arm_252           jib segment 0 (straight truss, grey pipe along the middle)
#   obj_260.glb   object 260              jib segment 1 (elbow pipe)
#   obj_261.glb   object 261              jib segment 2 (pipe with a riser)
#   obj_262.glb   object 262              jib segment 3 (plain X-braced truss)
#   obj_134.glb   crane_cables_134        the hoist ropes along the top of the jib
#   obj_140.glb   crane_counterweight_140 the counterweight block behind the tower
#   obj_263.glb   object 263              the trolley that rides the jib and carries the hook
#   obj_136.glb   crane_hook_136          the hook block
#   obj_299.glb   (port only)             one cell of hoist rope, stretched by the port for the hook's own depth
#
# The game draws the whole crane from above: the tower, the jib laid out in one-cell segments from the tower centre
# along the crane angle (Crane::UpdateCraneSprites puts segment k at radius k + 0.5 cells, the trolley at the hook
# radius and the counterweight half a cell behind the tower) and the hook at the hook radius. A sprite drawn from
# above cannot be stood up as a billboard — the jib became a row of floating lattice panels — so the parts are
# modelled here and the 3D view draws them at the jib's own height and turns them with the game's crane angle.
#
# Authoring space is the addons' own (x lateral, y up, z depth, the part's outward direction along the jib on -z,
# the same convention build_traffic_light.py documents): the shader turns it to level axes and the game's rotation
# carries the part's outward axis to the crane angle, so a segment at radius r sits r cells out along the jib.
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
out_dir = args[0] if args else os.path.join(
    os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "assets", "models", "objects")
os.makedirs(out_dir, exist_ok=True)

# The jib plane's height above the crane's own ground, in cells. The port draws the rotating parts this far above
# the objects' own z (see kCraneJibHeight in frame3d.cpp) — the tower is modelled to exactly this height, so the two
# have to agree.
JIB_HEIGHT = 5.0
TOWER_HALF = 0.34      # half the tower's section: the legs stand on the corners of a 0.68-cell square
JIB_HALF_W = 0.26      # the jib truss's half width (the sprite's 38 px = 0.59 cells)
JIB_TOP = 0.18
JIB_BOT = -0.14
JIB_TIP = 4.5          # the arm's reach: four one-cell segments and the last half cell to the tip

# Colours read from the crane's own sprites (code_obj1 259..268), lifted to street lighting: the sprite palette is
# drawn for the top-down view and is much darker than the same paint under the 3D sun.
BASE_COLOUR = {
    "crane_yellow": (0.72, 0.50, 0.07),        # the jib and tower steel
    "crane_yellow_dark": (0.50, 0.34, 0.05),   # bracing and shadowed plates
    "crane_plate": (0.66, 0.47, 0.09),         # the diamond plate on the counterweight
    "crane_steel": (0.44, 0.45, 0.42),         # the grey pipes along the jib, the hook
    "crane_steel_dark": (0.22, 0.23, 0.22),
    "crane_dark": (0.10, 0.11, 0.11),          # the deck, the wheels, the joint shadows
    "crane_cable": (0.07, 0.07, 0.07),         # hoist ropes and stays
    "crane_concrete": (0.40, 0.40, 0.38),      # the counterweight block
    "crane_glass": (0.10, 0.15, 0.17),         # the cab's windows
    "crane_base": (0.13, 0.18, 0.17),          # the dark base casting of the tower (sprite 268)
}
ROUGHNESS = {"crane_steel": 0.45, "crane_steel_dark": 0.5, "crane_glass": 0.15, "crane_cable": 0.6}
METALLIC = {"crane_steel": 0.5, "crane_steel_dark": 0.4, "crane_yellow": 0.25, "crane_yellow_dark": 0.2,
            "crane_plate": 0.3}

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


BASE_NAMES = ["crane_yellow", "crane_yellow_dark", "crane_plate", "crane_steel", "crane_steel_dark", "crane_dark",
              "crane_cable", "crane_concrete", "crane_glass", "crane_base"]


# ---- obj_137: the tower, from the ground to the jib plane --------------------------------------------------------
M = reset(BASE_NAMES)
YELLOW, YELLOW_D, PLATE, STEEL, STEEL_D, DARK, CABLE, CONCRETE, GLASS, BASE = (
    M["crane_yellow"], M["crane_yellow_dark"], M["crane_plate"], M["crane_steel"], M["crane_steel_dark"],
    M["crane_dark"], M["crane_cable"], M["crane_concrete"], M["crane_glass"], M["crane_base"])
bm = bmesh.new()
# Footing: the dark casting the sprite draws under the legs, with a pad under each leg.
add_box(bm, -0.46, 0.46, 0.0, 0.12, -0.46, 0.46, BASE)
for sx in (-1.0, 1.0):
    for sz in (-1.0, 1.0):
        add_box(bm, sx * TOWER_HALF - 0.07, sx * TOWER_HALF + 0.07, 0.12, 0.16,
                sz * TOWER_HALF - 0.07, sz * TOWER_HALF + 0.07, DARK)
        add_tube(bm, (sx * TOWER_HALF, 0.14, sz * TOWER_HALF), (sx * TOWER_HALF, JIB_HEIGHT - 0.10, sz * TOWER_HALF),
                 0.048, YELLOW, sides=8)
# Frames up the tower, and the cross bracing in every bay.
bays = [0.14, 1.05, 1.95, 2.85, 3.75, 4.55, JIB_HEIGHT - 0.10]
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
add_box(bm, -0.42, 0.42, JIB_HEIGHT - 0.10, JIB_HEIGHT - 0.03, -0.42, 0.42, DARK)
finish(bm, "CraneTower", "CraneTower", os.path.join(out_dir, "obj_137.glb"))


# ---- obj_135: the turntable, the cab and the A-frame with the stays -----------------------------------------------
M = reset(BASE_NAMES)
YELLOW, YELLOW_D, PLATE, STEEL, STEEL_D, DARK, CABLE, CONCRETE, GLASS, BASE = (
    M["crane_yellow"], M["crane_yellow_dark"], M["crane_plate"], M["crane_steel"], M["crane_steel_dark"],
    M["crane_dark"], M["crane_cable"], M["crane_concrete"], M["crane_glass"], M["crane_base"])
bm = bmesh.new()
# Turntable ring: it turns on the tower's platform.
add_drum(bm, 0.0, 0.0, 0.40, -0.14, 0.02, STEEL_D, sides=14)
# Machinery deck under the jib root, and the machinery house behind it.
add_box(bm, -0.30, 0.30, 0.02, 0.12, -0.34, 0.34, YELLOW)
add_box(bm, -0.26, 0.26, 0.02, 0.36, 0.10, 0.50, YELLOW)
add_box(bm, -0.28, 0.28, 0.36, 0.40, 0.08, 0.52, YELLOW_D)
add_box(bm, -0.20, 0.20, 0.08, 0.30, 0.50, 0.54, DARK)
# Operator cab on the right of the jib root: the window faces the load.
add_box(bm, 0.18, 0.44, -0.22, 0.14, -0.16, 0.26, YELLOW)
add_box(bm, 0.20, 0.42, -0.06, 0.13, -0.20, -0.15, GLASS)
add_box(bm, 0.43, 0.46, -0.08, 0.13, -0.14, 0.24, GLASS)
add_box(bm, 0.16, 0.46, 0.14, 0.18, -0.18, 0.28, YELLOW_D)
# The A-frame (cathead): two legs to the apex above the tower and the stays from there out along the jib and back to
# the counterweight. The stays belong to the rotating half, so they turn with it.
APEX = (0.0, 1.78, 0.08)
for s in (-1.0, 1.0):
    add_tube(bm, (s * 0.11, 0.12, 0.10), APEX, 0.036, YELLOW, sides=6)
    add_tube(bm, (s * 0.11, 0.12, -0.06), APEX, 0.030, YELLOW_D, sides=6)
add_tube(bm, (-0.12, 1.02, 0.09), (0.12, 1.02, 0.09), 0.024, YELLOW_D)
for reach in (1.6, 3.0, JIB_TIP - 0.15):
    for s in (-1.0, 1.0):
        add_tube(bm, APEX, (s * JIB_HALF_W, JIB_TOP + 0.03, -reach), 0.013, CABLE, sides=5)
add_tube(bm, APEX, (0.0, JIB_TOP + 0.06, 0.44), 0.013, CABLE, sides=5)
finish(bm, "CraneRotor", "CraneRotor", os.path.join(out_dir, "obj_135.glb"))


# ---- the jib segments -------------------------------------------------------------------------------------------
def jib_segment(variant):
    """One one-cell jib segment: four chords, end posts and the zig-zag bracing, plus the pipe the sprite draws.
    The four segments differ only in that pipe — a straight run on the first, an elbow on the second, a riser on the
    third and none on the fourth — which is what the crane's four arm sprites show."""
    M = reset(BASE_NAMES)
    YELLOW, YELLOW_D, PLATE, STEEL, STEEL_D, DARK, CABLE, CONCRETE, GLASS, BASE = (
        M["crane_yellow"], M["crane_yellow_dark"], M["crane_plate"], M["crane_steel"], M["crane_steel_dark"],
        M["crane_dark"], M["crane_cable"], M["crane_concrete"], M["crane_glass"], M["crane_base"])
    bm = bmesh.new()
    for sx in (-1.0, 1.0):
        for y in (JIB_TOP, JIB_BOT):
            add_tube(bm, (sx * JIB_HALF_W, y, -0.5), (sx * JIB_HALF_W, y, 0.5), 0.032, YELLOW, sides=6)
    for z in (-0.5, 0.5):
        for sx in (-1.0, 1.0):
            add_tube(bm, (sx * JIB_HALF_W, JIB_BOT, z), (sx * JIB_HALF_W, JIB_TOP, z), 0.026, YELLOW, sides=6)
    # Side bracing: a zig-zag in each flank, and a cross in the bottom plane so the truss reads from below too.
    for sx in (-1.0, 1.0):
        add_tube(bm, (sx * JIB_HALF_W, JIB_BOT, -0.5), (sx * JIB_HALF_W, JIB_TOP, 0.0), 0.020, YELLOW_D, sides=5)
        add_tube(bm, (sx * JIB_HALF_W, JIB_TOP, 0.0), (sx * JIB_HALF_W, JIB_BOT, 0.5), 0.020, YELLOW_D, sides=5)
    add_tube(bm, (-JIB_HALF_W, JIB_BOT, -0.5), (JIB_HALF_W, JIB_BOT, 0.0), 0.018, YELLOW_D, sides=5)
    add_tube(bm, (JIB_HALF_W, JIB_BOT, 0.0), (-JIB_HALF_W, JIB_BOT, 0.5), 0.018, YELLOW_D, sides=5)
    if variant == 0:
        add_tube(bm, (0.0, -0.02, -0.5), (0.0, -0.02, 0.5), 0.058, STEEL, sides=8)
        add_tube(bm, (0.0, -0.02, -0.05), (0.0, -0.02, 0.05), 0.072, YELLOW_D, sides=8)
    elif variant == 1:
        add_tube(bm, (0.0, -0.02, -0.5), (0.0, -0.02, 0.14), 0.058, STEEL, sides=8)
        add_tube(bm, (0.0, -0.02, 0.14), (0.0, 0.16, 0.14), 0.058, STEEL, sides=8)
        add_tube(bm, (0.0, 0.02, 0.14), (0.0, 0.02, 0.14), 0.001, DARK, sides=4)
        add_box(bm, -0.06, 0.06, -0.10, 0.06, 0.08, 0.20, YELLOW_D)
    elif variant == 2:
        add_tube(bm, (0.0, 0.02, -0.5), (0.0, 0.02, 0.5), 0.052, STEEL, sides=8)
        add_tube(bm, (0.0, JIB_BOT, 0.24), (0.0, JIB_TOP, 0.24), 0.046, STEEL_D, sides=8)
        add_box(bm, -0.09, 0.09, JIB_TOP, JIB_TOP + 0.035, 0.14, 0.34, YELLOW_D)
    else:
        add_tube(bm, (0.0, JIB_BOT, -0.5), (0.0, JIB_TOP, 0.0), 0.024, YELLOW_D, sides=5)
        add_tube(bm, (0.0, JIB_TOP, 0.0), (0.0, JIB_BOT, 0.5), 0.024, YELLOW_D, sides=5)
    return bm


for index, name in ((0, "obj_252.glb"), (1, "obj_260.glb"), (2, "obj_261.glb"), (3, "obj_262.glb")):
    segment = jib_segment(index)
    finish(segment, "CraneJib%d" % index, "CraneJib%d" % index, os.path.join(out_dir, name))


# ---- obj_134: the hoist ropes along the jib ----------------------------------------------------------------------
M = reset(BASE_NAMES)
CABLE, DARK, STEEL_D = M["crane_cable"], M["crane_dark"], M["crane_steel_dark"]
bm = bmesh.new()
for x in (-0.13, -0.045, 0.045, 0.13):
    add_tube(bm, (x, JIB_TOP + 0.10, -0.5), (x, JIB_TOP + 0.10, 0.5), 0.011, CABLE, sides=5)
for z in (-0.46, 0.46):
    add_box(bm, -0.19, 0.19, JIB_TOP + 0.02, JIB_TOP + 0.14, z - 0.03, z + 0.03, STEEL_D)
finish(bm, "CraneCables", "CraneCables", os.path.join(out_dir, "obj_134.glb"))


# ---- obj_140: the counterweight ----------------------------------------------------------------------------------
M = reset(BASE_NAMES)
YELLOW, YELLOW_D, PLATE, STEEL, CONCRETE, DARK = (
    M["crane_yellow"], M["crane_yellow_dark"], M["crane_plate"], M["crane_steel"], M["crane_concrete"],
    M["crane_dark"])
bm = bmesh.new()
add_box(bm, -0.27, 0.27, -0.56, -0.06, -0.44, 0.44, CONCRETE)
add_box(bm, -0.29, 0.29, -0.06, 0.02, -0.46, 0.46, PLATE)
for sx in (-1.0, 1.0):
    add_box(bm, sx * 0.27, sx * 0.30, -0.10, 0.20, -0.46, 0.46, YELLOW)
add_box(bm, -0.30, 0.30, 0.16, 0.20, -0.46, 0.46, YELLOW_D)
for sz in (-1.0, 1.0):
    add_tube(bm, (-0.27, 0.18, sz * 0.40), (0.27, 0.18, sz * 0.40), 0.030, DARK, sides=6)
finish(bm, "CraneCounterweight", "CraneCounterweight", os.path.join(out_dir, "obj_140.glb"))


# ---- obj_263: the trolley ----------------------------------------------------------------------------------------
M = reset(BASE_NAMES)
YELLOW, YELLOW_D, STEEL, STEEL_D, DARK = (
    M["crane_yellow"], M["crane_yellow_dark"], M["crane_steel"], M["crane_steel_dark"], M["crane_dark"])
bm = bmesh.new()
add_box(bm, -0.22, 0.22, JIB_TOP + 0.04, JIB_TOP + 0.22, -0.24, 0.24, YELLOW)
for sz in (-1.0, 1.0):
    for sx in (-1.0, 1.0):
        add_drum(bm, sx * 0.20, sz * 0.16, 0.075, JIB_TOP + 0.14, JIB_TOP + 0.19, DARK, sides=10)
add_box(bm, -0.24, 0.24, JIB_TOP + 0.02, JIB_TOP + 0.06, -0.26, 0.26, YELLOW_D)
# The pulley the hook rope runs over, hung under the frame.
add_tube(bm, (-0.10, JIB_TOP - 0.06, 0.0), (0.10, JIB_TOP - 0.06, 0.0), 0.095, STEEL, sides=10)
add_tube(bm, (-0.14, JIB_TOP - 0.06, 0.0), (-0.09, JIB_TOP - 0.06, 0.0), 0.05, STEEL_D, sides=8)
add_tube(bm, (0.09, JIB_TOP - 0.06, 0.0), (0.14, JIB_TOP - 0.06, 0.0), 0.05, STEEL_D, sides=8)
finish(bm, "CraneTrolley", "CraneTrolley", os.path.join(out_dir, "obj_263.glb"))


# ---- obj_136: the hook block -------------------------------------------------------------------------------------
M = reset(BASE_NAMES)
YELLOW, YELLOW_D, STEEL, DARK = M["crane_yellow"], M["crane_yellow_dark"], M["crane_steel"], M["crane_dark"]
bm = bmesh.new()
# Origin at the point the rope leaves the trolley: the block hangs below it.
add_box(bm, -0.055, 0.055, -0.10, 0.0, -0.045, 0.045, DARK)
add_box(bm, -0.095, 0.095, -0.32, -0.10, -0.075, 0.075, YELLOW)
add_box(bm, -0.10, 0.10, -0.24, -0.18, -0.08, 0.08, YELLOW_D)
add_tube(bm, (0.0, -0.32, 0.0), (0.0, -0.44, 0.0), 0.036, STEEL, sides=8)
add_tube(bm, (0.0, -0.44, 0.0), (0.0, -0.55, 0.05), 0.036, STEEL, sides=8)
add_tube(bm, (0.0, -0.55, 0.05), (0.0, -0.56, -0.06), 0.032, STEEL, sides=8)
add_tube(bm, (0.0, -0.56, -0.06), (0.0, -0.46, -0.07), 0.028, STEEL, sides=8)
finish(bm, "CraneHook", "CraneHook", os.path.join(out_dir, "obj_136.glb"))


# ---- obj_299: one cell of hoist rope, stretched to the hook's depth by the port ----------------------------------
M = reset(BASE_NAMES)
bm = bmesh.new()
add_tube(bm, (0.0, 0.0, 0.0), (0.0, 1.0, 0.0), 0.020, M["crane_cable"], sides=6)
finish(bm, "CraneRope", "CraneRope", os.path.join(out_dir, "obj_299.glb"))
