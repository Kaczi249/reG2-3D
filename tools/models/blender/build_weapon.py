# Builds the weapon models the 3D view puts in the hands of armed pedestrians (NPCs and the player):
#
#   blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_weapon.py [-- out_dir]
#
#   wpn_<n>.glb   the hand weapon of game `weapon_type` n (Source/enums.hpp):
#     0 pistol           1 smg (compact machine pistol)   2 rocket launcher   3 shocker
#     4 molotov          5 grenade                        6 shotgun           7 electro baton
#     8 flamethrower     9 silenced smg                  10 dual pistol
#
# Every weapon is authored in the pedestrian rig's rest-pose coordinates (the same frame the GLB of
# tools/blender/build_ped.py uses: x lateral with the ped's left on +x, y up, the front on -z) and the shapes follow
# the game's own weapon icons — the HUD art at user_085..user_095 of the sprite atlas: the SMG's magazine stands in
# front of the trigger guard, the shotgun has a pump fore-end and a wooden stock, the rocket launcher is a tube with
# a scope on top, the flamethrower carries its tanks on the receiver, the shocker has a live coil, the silenced SMG
# a long can, the baton is a short rod.
#
# The right hand bone `Hand.R` rests at (-0.062, 0.1799, 0) and the fist the ped rig builds hangs from y = 0.150 to
# 0.180, so the grip sits in that fist and the barrel points down along the hanging arm (-y): the renderer draws the
# weapon with the hand bone's own skinning matrix (`uAttachMatrix`), so when the arm comes up to the aim the barrel
# swings forward with it — at the aim pose the ped faces -z, which is exactly where the barrel points once the arm is
# raised. The gun's own top (its sights) is -z, so it comes up facing the sky, and its magazine or pump (+z) ends
# up underneath.
#
# The two-handed weapons (`wpn_1`, `wpn_2`, `wpn_6`, `wpn_8`, `wpn_9`, `wpn_10`) all carry the part the left hand
# holds — magazine, pump, fore grip — at the same place, SUPPORT below, because the renderer holds every one of them
# with the same solved pair of arm poses (models3d_draw.cpp kTwoHandCarry / kTwoHandAim).
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
out_dir = args[0] if args else os.path.join(
    os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))), "assets", "models",
    "weapons")
os.makedirs(out_dir, exist_ok=True)

# The right fist in the ped rest pose (Hand.R is at x -0.062, y 0.1799): the grip of every weapon is centred here.
HX = -0.062
HY = 0.164
HZ = 0.0
# The bore rides on top of the hand rather than through it: the slide, the receiver and the barrel are above -z.
BZ = HZ - 0.0060
# Where the left hand holds a two-handed weapon, in the same rest frame: 5.8 cm down the barrel from the fist and a
# little under the bore. models3d_draw.cpp solves the left arm to put the palm here and tools/models/pedpose.py
# checks that it does.
SUPPORT = (HX + 0.0060, HY - 0.0580, HZ + 0.0080)

BASE_COLOUR = {
    "wpn_metal": (0.185, 0.192, 0.206),      # bright steel: barrels, bolts, levers
    "wpn_blued": (0.062, 0.066, 0.078),      # blued steel: slides, receivers
    "wpn_dark": (0.026, 0.027, 0.030),       # black polymer, sights, bores
    "wpn_grip": (0.055, 0.048, 0.040),       # the dark checkered grip
    "wpn_wood": (0.255, 0.155, 0.070),       # wooden stock and pump handle
    "wpn_brass": (0.520, 0.400, 0.140),      # shell cases, caps, ferrules
    "wpn_bottle": (0.100, 0.215, 0.098),     # green glass
    "wpn_rag": (0.700, 0.680, 0.600),        # the rag in the bottle's neck
    "wpn_flame": (0.960, 0.540, 0.110),      # the lit rag / the pilot flame
    "wpn_coil": (0.620, 0.740, 0.960),       # the shocker's live coil
    "wpn_grenade": (0.100, 0.120, 0.076),    # olive drab
    "wpn_tank": (0.140, 0.165, 0.120),       # the flamethrower's fuel tanks and the launcher tube
    "wpn_hose": (0.042, 0.042, 0.045),       # rubber hose
}
ROUGHNESS = {"wpn_metal": 0.36, "wpn_blued": 0.30, "wpn_dark": 0.55, "wpn_grip": 0.78, "wpn_wood": 0.62,
             "wpn_brass": 0.30, "wpn_bottle": 0.14, "wpn_rag": 0.90, "wpn_flame": 0.85, "wpn_coil": 0.25,
             "wpn_grenade": 0.62, "wpn_tank": 0.50, "wpn_hose": 0.85}
METALLIC = {"wpn_metal": 0.70, "wpn_blued": 0.72, "wpn_dark": 0.25, "wpn_grip": 0.0, "wpn_wood": 0.0,
            "wpn_brass": 0.85, "wpn_bottle": 0.05, "wpn_rag": 0.0, "wpn_flame": 0.0, "wpn_coil": 0.55,
            "wpn_grenade": 0.12, "wpn_tank": 0.35, "wpn_hose": 0.0}


def to_blender(p):
    """glTF/ped-rest space (x lateral, y up, z depth) -> Blender (Z up, -Y forward)."""
    return Vector((p[0], -p[2], p[1]))


def add_face(verts, material, outward, smooth=False):
    """One face, wound so its normal points along `outward` (game axes)."""
    f = bm.faces.new(verts)
    f.material_index = material
    f.smooth = smooth
    f.normal_update()
    if f.normal.dot(to_blender(outward)) < 0.0:
        f.normal_flip()
    return f


def slab(x0, x1, y0, y1, z0, z1, material, chamfer=0.0, smooth=False):
    """An axis-aligned block. `chamfer` cuts every edge to a flat bevel, which is what makes a square gun part catch
    the light along its edge instead of ending in a hard step."""
    cx, cy, cz = (x0 + x1) * 0.5, (y0 + y1) * 0.5, (z0 + z1) * 0.5
    hx, hy, hz = (x1 - x0) * 0.5, (y1 - y0) * 0.5, (z1 - z0) * 0.5
    r = min(chamfer, hx * 0.6, hy * 0.6, hz * 0.6)
    if r <= 1e-5:
        corners = [(cx - hx, cy - hy, cz - hz), (cx + hx, cy - hy, cz - hz), (cx + hx, cy + hy, cz - hz),
                   (cx - hx, cy + hy, cz - hz), (cx - hx, cy - hy, cz + hz), (cx + hx, cy - hy, cz + hz),
                   (cx + hx, cy + hy, cz + hz), (cx - hx, cy + hy, cz + hz)]
        v = [bm.verts.new(to_blender(c)) for c in corners]
        quads = ((1, 2, 6, 5, (1, 0, 0)), (0, 4, 7, 3, (-1, 0, 0)), (3, 7, 6, 2, (0, 1, 0)),
                 (0, 1, 5, 4, (0, -1, 0)), (4, 5, 6, 7, (0, 0, 1)), (0, 3, 2, 1, (0, 0, -1)))
        for a, b, c, d, outward in quads:
            add_face([v[a], v[b], v[c], v[d]], material, Vector(outward), smooth)
        return
    # 24 vertices: each corner splits into one vertex on each of its three faces, with a chamfer face between them.
    vs = {}
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            for sz in (-1.0, 1.0):
                px = bm.verts.new(to_blender((cx + sx * hx, cy + sy * (hy - r), cz + sz * (hz - r))))
                py = bm.verts.new(to_blender((cx + sx * (hx - r), cy + sy * hy, cz + sz * (hz - r))))
                pz = bm.verts.new(to_blender((cx + sx * (hx - r), cy + sy * (hy - r), cz + sz * hz)))
                vs[(sx, sy, sz)] = (px, py, pz)
    for sx in (-1.0, 1.0):
        add_face([vs[(sx, sy, sz)][0] for sy, sz in ((-1, -1), (1, -1), (1, 1), (-1, 1))], material,
                 Vector((sx, 0.0, 0.0)), smooth)
    for sy in (-1.0, 1.0):
        add_face([vs[(sx, sy, sz)][1] for sx, sz in ((-1, -1), (1, -1), (1, 1), (-1, 1))], material,
                 Vector((0.0, sy, 0.0)), smooth)
    for sz in (-1.0, 1.0):
        add_face([vs[(sx, sy, sz)][2] for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))], material,
                 Vector((0.0, 0.0, sz)), smooth)
    for sy in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            add_face([vs[(-1, sy, sz)][0], vs[(1, sy, sz)][0], vs[(1, sy, sz)][1], vs[(-1, sy, sz)][1]], material,
                     Vector((0.0, sy, sz)), smooth)
    for sx in (-1.0, 1.0):
        for sz in (-1.0, 1.0):
            add_face([vs[(sx, -1, sz)][1], vs[(sx, 1, sz)][1], vs[(sx, 1, sz)][2], vs[(sx, -1, sz)][2]], material,
                     Vector((sx, 0.0, sz)), smooth)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            add_face([vs[(sx, sy, -1)][0], vs[(sx, sy, 1)][0], vs[(sx, sy, 1)][2], vs[(sx, sy, -1)][2]], material,
                     Vector((sx, sy, 0.0)), smooth)
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            for sz in (-1.0, 1.0):
                px, py, pz = vs[(sx, sy, sz)]
                add_face([px, py, pz], material, Vector((sx, sy, sz)), smooth)


def tube(stations, material, sides=12, cap=(True, True), smooth=True):
    """A tube along the barrel's own axis (-y). A station is (y, rx, rz) — an ellipse across x and z — or
    (y, rx, rz, cx, cz) to offset that ring's centre (a stock that drops at the butt, a tube hung under the bore)."""
    loops = []
    centres = []
    for station in stations:
        y, rx, rz = station[0], station[1], station[2]
        cx = station[3] if len(station) > 3 else HX
        cz = station[4] if len(station) > 4 else HZ
        centres.append(Vector((cx, y, cz)))
        loop = []
        for i in range(sides):
            a = 2.0 * math.pi * i / sides
            loop.append(bm.verts.new(to_blender((cx + rx * math.cos(a), y, cz + rz * math.sin(a)))))
        loops.append(loop)
    for k in range(len(loops) - 1):
        a, b = loops[k], loops[k + 1]
        mid = (centres[k] + centres[k + 1]) * 0.5
        for i in range(sides):
            j = (i + 1) % sides
            pts = [a[i], a[j], b[j], b[i]]
            fc = (a[i].co + a[j].co + b[i].co + b[j].co) * 0.25
            add_face(pts, material, Vector((fc.x - to_blender(mid).x, fc.y - to_blender(mid).y,
                                            fc.z - to_blender(mid).z)), smooth)
    if cap[0]:
        add_face(list(loops[0]), material, Vector((0.0, 1.0, 0.0)), False)
    if cap[1]:
        add_face(list(loops[-1]), material, Vector((0.0, -1.0, 0.0)), False)


def wedge(y0, y1, r0, r1, material, smooth=False):
    """A tapered block between two rectangular sections, r = (x0, x1, z0, z1) — a magazine that leans forward, a
    stock comb, a pump that swells."""
    a = [bm.verts.new(to_blender((r0[0], y0, r0[2]))), bm.verts.new(to_blender((r0[1], y0, r0[2]))),
         bm.verts.new(to_blender((r0[1], y0, r0[3]))), bm.verts.new(to_blender((r0[0], y0, r0[3])))]
    b = [bm.verts.new(to_blender((r1[0], y1, r1[2]))), bm.verts.new(to_blender((r1[1], y1, r1[2]))),
         bm.verts.new(to_blender((r1[1], y1, r1[3]))), bm.verts.new(to_blender((r1[0], y1, r1[3])))]
    add_face(a, material, Vector((0.0, -1.0, 0.0)), smooth)
    add_face(b, material, Vector((0.0, 1.0, 0.0)), smooth)
    add_face([a[0], a[1], b[1], b[0]], material, Vector((0.0, 0.0, -1.0)), smooth)
    add_face([a[2], a[3], b[3], b[2]], material, Vector((0.0, 0.0, 1.0)), smooth)
    add_face([a[0], a[3], b[3], b[0]], material, Vector((-1.0, 0.0, 0.0)), smooth)
    add_face([a[1], a[2], b[2], b[1]], material, Vector((1.0, 0.0, 0.0)), smooth)


def hand_grip(material, half_x=0.0039, half_z=0.0058, y0=None, y1=None, chamfer=0.0009):
    """The grip inside the fist: the hand model is a mitten from y = HY-0.014 to HY+0.016, so this is the bar the
    fingers close around — a slab the hand hides, with only its ends showing out of the top and bottom."""
    y0 = HY - 0.0130 if y0 is None else y0
    y1 = HY + 0.0160 if y1 is None else y1
    slab(HX - half_x, HX + half_x, y0, y1, HZ - half_z, HZ + half_z, material, chamfer)


def mag_base(material, y0, y1, half_x=0.0041, half_z=0.0062, chamfer=0.0006):
    slab(HX - half_x, HX + half_x, y0, y1, HZ - half_z, HZ + half_z, material, chamfer)


def trigger_guard(material, y_front, y_back, z_top, z_bottom, half_x=0.0025, thick=0.0020):
    """The trigger guard: a strap in front of the trigger at `y_front` and the bow under it running back to the
    grip at `y_back`, from the frame's underside `z_top` down to `z_bottom`."""
    slab(HX - half_x, HX + half_x, y_front, y_front + thick, z_top, z_bottom, material, 0.0004)
    slab(HX - half_x, HX + half_x, y_front, y_back, z_bottom - thick, z_bottom, material, 0.0004)


def trigger(material, y, z_top, length=0.0060, half_x=0.0014):
    slab(HX - half_x, HX + half_x, y - 0.0017, y + 0.0017, z_top, z_top + length, material, 0.0004)


def sights(material, y_rear, y_front, z_top, rear_half=0.0040, mid=0.0018):
    """A front post and a rear notch on the slide's own top (`z_top`, the -z side)."""
    slab(HX - rear_half, HX - mid, y_rear, y_rear + 0.0040, z_top - 0.0022, z_top, material, 0.0004)
    slab(HX + mid, HX + rear_half, y_rear, y_rear + 0.0040, z_top - 0.0022, z_top, material, 0.0004)
    slab(HX - 0.0011, HX + 0.0011, y_front, y_front + 0.0030, z_top - 0.0020, z_top, material, 0.0004)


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


def start(names):
    """A fresh mesh with its material slots: returns the name -> slot index map."""
    global bm
    reset()
    make_materials(names)
    bm = bmesh.new()
    return {n: i for i, n in enumerate(names)}


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = 'METRIC'


# ---- wpn_0: pistol (icon 85: a compact automatic) ----------------------------------------------------------------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"])
BLUED, METAL, DARK, GRIP = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"]
hand_grip(GRIP)
mag_base(DARK, HY - 0.0158, HY - 0.0128)
slab(HX - 0.0043, HX + 0.0043, HY - 0.0200, HY + 0.0100, -0.0092, -0.0012, BLUED, 0.0007)  # frame
slab(HX - 0.0041, HX + 0.0041, HY - 0.0340, HY + 0.0120, -0.0202, -0.0088, BLUED, 0.0010)  # slide
tube([(HY - 0.0338, 0.0021, 0.0021, HX, -0.0145), (HY - 0.0392, 0.0021, 0.0021, HX, -0.0145)], METAL, sides=10)
tube([(HY - 0.0393, 0.0013, 0.0013, HX, -0.0145), (HY - 0.0391, 0.0013, 0.0013, HX, -0.0145)], DARK, sides=8)
trigger_guard(BLUED, HY - 0.0198, HY - 0.0060, -0.0012, 0.0092)
trigger(METAL, HY - 0.0130, -0.0012, 0.0062)
slab(HX - 0.0038, HX - 0.0018, HY + 0.0050, HY + 0.0092, -0.0224, -0.0202, DARK, 0.0004)  # rear notch
slab(HX + 0.0018, HX + 0.0038, HY + 0.0050, HY + 0.0092, -0.0224, -0.0202, DARK, 0.0004)
slab(HX - 0.0011, HX + 0.0011, HY - 0.0312, HY - 0.0282, -0.0222, -0.0202, DARK, 0.0004)  # front post
slab(HX - 0.0014, HX + 0.0014, HY + 0.0120, HY + 0.0180, -0.0170, -0.0110, BLUED, 0.0005)  # hammer
slab(HX + 0.0004, HX + 0.0036, HY - 0.0250, HY - 0.0170, -0.0205, -0.0198, DARK, 0.0003)  # ejection port
for k in range(4):
    slab(HX - 0.0042, HX + 0.0042, HY + 0.0006 + k * 0.0026, HY + 0.0016 + k * 0.0026, -0.0205, -0.0198,
         DARK, 0.0003)
slab(HX + 0.0040, HX + 0.0052, HY - 0.0130, HY - 0.0040, -0.0080, -0.0046, METAL, 0.0005)  # slide stop
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponPistol", os.path.join(out_dir, "wpn_0.glb"))

# ---- wpn_1: smg (icon 86: a compact machine pistol, magazine forward of the trigger guard, wire stock) ------------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"])
BLUED, METAL, DARK, GRIP = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"]
hand_grip(GRIP)
slab(HX - 0.0050, HX + 0.0050, HY - 0.0700, HY + 0.0180, -0.0180, -0.0060, BLUED, 0.0010)  # receiver
slab(HX - 0.0036, HX + 0.0036, HY - 0.0660, HY + 0.0150, -0.0200, -0.0175, DARK, 0.0005)  # top rib
tube([(HY - 0.0700, 0.0024, 0.0024, HX, -0.0120), (HY - 0.0770, 0.0024, 0.0024, HX, -0.0120)], METAL, sides=10)
tube([(HY - 0.0770, 0.0032, 0.0032, HX, -0.0120), (HY - 0.0820, 0.0032, 0.0032, HX, -0.0120)], METAL, sides=12)
tube([(HY - 0.0822, 0.0015, 0.0015, HX, -0.0120), (HY - 0.0819, 0.0015, 0.0015, HX, -0.0120)], DARK, sides=8)
# the magazine at the support point, hanging under the receiver in front of the trigger guard
slab(HX - 0.0036, HX + 0.0036, HY - 0.0640, HY - 0.0520, -0.0060, 0.0500, BLUED, 0.0006)
slab(HX - 0.0040, HX + 0.0040, HY - 0.0650, HY - 0.0510, 0.0500, 0.0532, DARK, 0.0005)
trigger_guard(BLUED, HY - 0.0200, HY - 0.0060, -0.0060, 0.0090)
trigger(METAL, HY - 0.0132, -0.0060, 0.0065)
slab(HX - 0.0046, HX - 0.0034, HY + 0.0180, HY + 0.0400, -0.0180, -0.0164, METAL, 0.0003)  # wire stock
slab(HX + 0.0034, HX + 0.0046, HY + 0.0180, HY + 0.0400, -0.0180, -0.0164, METAL, 0.0003)
slab(HX - 0.0050, HX + 0.0050, HY + 0.0400, HY + 0.0430, -0.0196, -0.0140, DARK, 0.0005)
slab(HX - 0.0016, HX + 0.0016, HY - 0.0040, HY + 0.0040, -0.0245, -0.0200, METAL, 0.0006)  # cocking knob
slab(HX - 0.0011, HX + 0.0011, HY - 0.0760, HY - 0.0730, -0.0238, -0.0200, DARK, 0.0004)  # front post
slab(HX - 0.0034, HX - 0.0016, HY + 0.0060, HY + 0.0100, -0.0230, -0.0200, DARK, 0.0004)  # rear notch
slab(HX + 0.0016, HX + 0.0034, HY + 0.0060, HY + 0.0100, -0.0230, -0.0200, DARK, 0.0004)
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponSmg", os.path.join(out_dir, "wpn_1.glb"))

# ---- wpn_2: rocket launcher (icon 87: a tube with a scope, a rear grip in the fist and a fore grip) --------------
M = start(["wpn_tank", "wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip", "wpn_grenade"])
TANK, BLUED, METAL, DARK, GRIP, WARHEAD = (M["wpn_tank"], M["wpn_blued"], M["wpn_metal"], M["wpn_dark"],
                                           M["wpn_grip"], M["wpn_grenade"])
TUBE_Z = -0.0185
tube([(HY + 0.0900, 0.0092, 0.0092, HX, TUBE_Z), (HY - 0.1250, 0.0092, 0.0092, HX, TUBE_Z)], TANK, sides=14)
for y in (HY + 0.0400, HY - 0.0400, HY - 0.1000):  # bands round the tube
    tube([(y + 0.0030, 0.0098, 0.0098, HX, TUBE_Z), (y - 0.0030, 0.0098, 0.0098, HX, TUBE_Z)], BLUED, sides=14,
         cap=(False, False))
tube([(HY - 0.1250, 0.0092, 0.0092, HX, TUBE_Z), (HY - 0.1290, 0.0108, 0.0108, HX, TUBE_Z),
      (HY - 0.1400, 0.0112, 0.0112, HX, TUBE_Z)], BLUED, sides=14, cap=(False, True))
tube([(HY - 0.1400, 0.0074, 0.0074, HX, TUBE_Z), (HY - 0.1540, 0.0036, 0.0036, HX, TUBE_Z),
      (HY - 0.1600, 0.0008, 0.0008, HX, TUBE_Z)], WARHEAD, sides=12, cap=(False, True))
tube([(HY + 0.0700, 0.0092, 0.0092, HX, TUBE_Z), (HY + 0.0760, 0.0110, 0.0110, HX, TUBE_Z),
      (HY + 0.0900, 0.0110, 0.0110, HX, TUBE_Z)], BLUED, sides=14, cap=(False, True))
tube([(HY + 0.0902, 0.0080, 0.0080, HX, TUBE_Z), (HY + 0.0898, 0.0080, 0.0080, HX, TUBE_Z)], DARK, sides=12)
# the scope on the tube's top
tube([(HY + 0.0060, 0.0034, 0.0034, HX, TUBE_Z - 0.0140), (HY - 0.0360, 0.0034, 0.0034, HX, TUBE_Z - 0.0140)],
     DARK, sides=10)
tube([(HY - 0.0360, 0.0040, 0.0040, HX, TUBE_Z - 0.0140), (HY - 0.0410, 0.0040, 0.0040, HX, TUBE_Z - 0.0140)],
     METAL, sides=10, cap=(False, True))
tube([(HY + 0.0120, 0.0040, 0.0040, HX, TUBE_Z - 0.0140), (HY + 0.0060, 0.0040, 0.0040, HX, TUBE_Z - 0.0140)],
     METAL, sides=10)
for y in (HY + 0.0020, HY - 0.0300):  # scope mounts
    slab(HX - 0.0022, HX + 0.0022, y - 0.0030, y + 0.0030, TUBE_Z - 0.0160, TUBE_Z - 0.0060, DARK, 0.0005)
hand_grip(GRIP)
mag_base(DARK, HY - 0.0165, HY - 0.0135)
# the fore grip, at the support point
slab(HX - 0.0034, HX + 0.0034, HY - 0.0620, HY - 0.0540, -0.0090, 0.0140, GRIP, 0.0008)
slab(HX - 0.0038, HX + 0.0038, HY - 0.0630, HY - 0.0530, 0.0130, 0.0160, DARK, 0.0005)
trigger_guard(BLUED, HY - 0.0198, HY - 0.0060, -0.0088, 0.0100, half_x=0.0025)
trigger(METAL, HY - 0.0130, -0.0088, 0.0060)
finish(bm, ["wpn_tank", "wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip", "wpn_grenade"], "WeaponRocket",
       os.path.join(out_dir, "wpn_2.glb"))

# ---- wpn_3: shocker (icon 88: a short gun with a live coil and a bulbous emitter) --------------------------------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip", "wpn_coil"])
BLUED, METAL, DARK, GRIP, COIL = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"], M["wpn_coil"]
hand_grip(GRIP)
slab(HX - 0.0046, HX + 0.0046, HY - 0.0300, HY + 0.0150, -0.0195, -0.0060, BLUED, 0.0009)  # body
COIL_Z = -0.0125
tube([(HY - 0.0300, 0.0030, 0.0034, HX, COIL_Z), (HY - 0.0560, 0.0030, 0.0034, HX, COIL_Z)], BLUED, sides=10)
for k in range(4):  # the coil: four live rings round the core
    y = HY - 0.0322 - k * 0.0062
    tube([(y, 0.0038, 0.0044, HX, COIL_Z), (y - 0.0016, 0.0054, 0.0060, HX, COIL_Z),
          (y - 0.0032, 0.0038, 0.0044, HX, COIL_Z)], COIL, sides=12, cap=(False, False))
tube([(HY - 0.0560, 0.0036, 0.0040, HX, COIL_Z), (HY - 0.0620, 0.0060, 0.0066, HX, COIL_Z),
      (HY - 0.0680, 0.0062, 0.0068, HX, COIL_Z), (HY - 0.0730, 0.0044, 0.0048, HX, COIL_Z),
      (HY - 0.0760, 0.0016, 0.0018, HX, COIL_Z)], METAL, sides=12)
tube([(HY - 0.0758, 0.0014, 0.0016, HX, COIL_Z), (HY - 0.0772, 0.0014, 0.0016, HX, COIL_Z)], COIL, sides=8)
trigger_guard(BLUED, HY - 0.0198, HY - 0.0060, -0.0060, 0.0090)
trigger(METAL, HY - 0.0130, -0.0060, 0.0062)
slab(HX - 0.0012, HX + 0.0012, HY - 0.0290, HY - 0.0260, -0.0218, -0.0195, DARK, 0.0004)
slab(HX - 0.0036, HX - 0.0016, HY + 0.0060, HY + 0.0100, -0.0218, -0.0195, DARK, 0.0004)
slab(HX + 0.0016, HX + 0.0036, HY + 0.0060, HY + 0.0100, -0.0218, -0.0195, DARK, 0.0004)
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip", "wpn_coil"], "WeaponShocker",
       os.path.join(out_dir, "wpn_3.glb"))

# ---- wpn_4: molotov bottle (icon 89: the green bottle, its rag and the flame) -------------------------------------
M = start(["wpn_bottle", "wpn_rag", "wpn_dark", "wpn_brass", "wpn_flame"])
GLASS, RAG, DARK, BRASS, FLAME = M["wpn_bottle"], M["wpn_rag"], M["wpn_dark"], M["wpn_brass"], M["wpn_flame"]
tube([(HY - 0.0250, 0.0038, 0.0038), (HY - 0.0222, 0.0086, 0.0086), (HY - 0.0180, 0.0100, 0.0100),
      (HY + 0.0020, 0.0100, 0.0100), (HY + 0.0120, 0.0088, 0.0088), (HY + 0.0180, 0.0052, 0.0052),
      (HY + 0.0230, 0.0038, 0.0038), (HY + 0.0380, 0.0038, 0.0038), (HY + 0.0400, 0.0048, 0.0048),
      (HY + 0.0422, 0.0036, 0.0036)], GLASS, sides=12)
tube([(HY - 0.0080, 0.0103, 0.0103), (HY + 0.0040, 0.0103, 0.0103)], DARK, sides=12, cap=(False, False))
tube([(HY + 0.0422, 0.0034, 0.0034), (HY + 0.0460, 0.0044, 0.0044), (HY + 0.0520, 0.0030, 0.0030),
      (HY + 0.0580, 0.0036, 0.0036)], RAG, sides=10)
tube([(HY + 0.0580, 0.0028, 0.0028), (HY + 0.0630, 0.0020, 0.0020), (HY + 0.0680, 0.0006, 0.0006)], FLAME,
     sides=8, cap=(False, True))
finish(bm, ["wpn_bottle", "wpn_rag", "wpn_dark", "wpn_brass", "wpn_flame"], "WeaponMolotov",
       os.path.join(out_dir, "wpn_4.glb"))

# ---- wpn_5: grenade (icon 90: the fragmentation grenade, cap, lever and pin ring) ---------------------------------
M = start(["wpn_grenade", "wpn_metal", "wpn_dark"])
BODY, METAL, DARK = M["wpn_grenade"], M["wpn_metal"], M["wpn_dark"]
tube([(HY - 0.0110, 0.0022, 0.0022), (HY - 0.0080, 0.0056, 0.0060), (HY - 0.0020, 0.0076, 0.0078),
      (HY + 0.0040, 0.0076, 0.0078), (HY + 0.0090, 0.0056, 0.0060), (HY + 0.0112, 0.0030, 0.0034)], BODY, sides=12)
tube([(HY + 0.0008, 0.0080, 0.0082), (HY + 0.0026, 0.0080, 0.0082)], DARK, sides=12, cap=(False, False))
tube([(HY + 0.0112, 0.0028, 0.0032), (HY + 0.0148, 0.0026, 0.0030)], METAL, sides=10)
tube([(HY + 0.0148, 0.0014, 0.0016), (HY + 0.0170, 0.0012, 0.0014)], METAL, sides=8)
slab(HX - 0.0013, HX + 0.0013, HY + 0.0050, HY + 0.0158, -0.0096, -0.0082, METAL, 0.0004)  # the spoon
slab(HX - 0.0030, HX + 0.0030, HY + 0.0146, HY + 0.0170, -0.0066, -0.0034, METAL, 0.0004)
slab(HX - 0.0058, HX - 0.0046, HY + 0.0110, HY + 0.0166, -0.0034, 0.0034, METAL, 0.0003)  # the pin ring
slab(HX - 0.0058, HX - 0.0046, HY + 0.0110, HY + 0.0122, 0.0024, 0.0034, METAL, 0.0003)
slab(HX - 0.0058, HX - 0.0046, HY + 0.0154, HY + 0.0166, 0.0024, 0.0034, METAL, 0.0003)
slab(HX - 0.0058, HX - 0.0046, HY + 0.0110, HY + 0.0122, -0.0034, -0.0024, METAL, 0.0003)
slab(HX - 0.0058, HX - 0.0046, HY + 0.0154, HY + 0.0166, -0.0034, -0.0024, METAL, 0.0003)
finish(bm, ["wpn_grenade", "wpn_metal", "wpn_dark"], "WeaponGrenade", os.path.join(out_dir, "wpn_5.glb"))

# ---- wpn_6: shotgun (icon 91: barrel, magazine tube, pump fore-end and a wooden stock) ---------------------------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_wood", "wpn_brass"])
BLUED, METAL, DARK, WOOD, BRASS = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_wood"], M["wpn_brass"]
hand_grip(DARK)
slab(HX - 0.0048, HX + 0.0048, HY - 0.0150, HY + 0.0300, -0.0190, -0.0060, BLUED, 0.0010)  # receiver
tube([(HY - 0.0150, 0.0034, 0.0034, HX, -0.0125), (HY - 0.0890, 0.0034, 0.0034, HX, -0.0125)], BLUED, sides=12)
tube([(HY - 0.0892, 0.0022, 0.0022, HX, -0.0125), (HY - 0.0888, 0.0022, 0.0022, HX, -0.0125)], DARK, sides=10)
tube([(HY - 0.0150, 0.0030, 0.0030, HX, -0.0050), (HY - 0.0780, 0.0030, 0.0030, HX, -0.0050)], BLUED, sides=12)
tube([(HY - 0.0780, 0.0032, 0.0032, HX, -0.0050), (HY - 0.0812, 0.0030, 0.0030, HX, -0.0050)], BRASS, sides=12)
# the pump fore-end at the support point
tube([(HY - 0.0710, 0.0050, 0.0058, HX, -0.0030), (HY - 0.0680, 0.0062, 0.0074, HX, -0.0030),
      (HY - 0.0640, 0.0054, 0.0062, HX, -0.0030), (HY - 0.0570, 0.0054, 0.0062, HX, -0.0030),
      (HY - 0.0520, 0.0064, 0.0076, HX, -0.0030), (HY - 0.0470, 0.0054, 0.0062, HX, -0.0030),
      (HY - 0.0440, 0.0050, 0.0058, HX, -0.0030)], WOOD, sides=12)
# the stock, dropping at the butt
tube([(HY + 0.0290, 0.0046, 0.0070, HX, -0.0120), (HY + 0.0450, 0.0054, 0.0088, HX, -0.0080),
      (HY + 0.0700, 0.0058, 0.0104, HX, -0.0030), (HY + 0.0850, 0.0060, 0.0116, HX, -0.0005)], WOOD, sides=12)
slab(HX - 0.0062, HX + 0.0062, HY + 0.0850, HY + 0.0878, -0.0124, 0.0110, DARK, 0.0006)
trigger_guard(BLUED, HY - 0.0215, HY - 0.0080, -0.0060, 0.0090)
trigger(METAL, HY - 0.0155, -0.0060, 0.0062)
slab(HX - 0.0009, HX + 0.0009, HY - 0.0862, HY - 0.0836, -0.0172, -0.0156, BRASS, 0.0003)
slab(HX - 0.0022, HX + 0.0022, HY - 0.0060, HY + 0.0040, -0.0200, -0.0190, DARK, 0.0003)  # loading port
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_wood", "wpn_brass"], "WeaponShotgun",
       os.path.join(out_dir, "wpn_6.glb"))

# ---- wpn_7: electro baton (icon 92: a short rod, ribbed handle, live collar) -------------------------------------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_coil", "wpn_brass"])
BLUED, METAL, DARK, COIL, BRASS = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_coil"], M["wpn_brass"]
hand_grip(DARK)
tube([(HY + 0.0210, 0.0044, 0.0044), (HY - 0.0060, 0.0042, 0.0042)], DARK, sides=12)  # ribbed handle
tube([(HY + 0.0210, 0.0050, 0.0050), (HY + 0.0240, 0.0046, 0.0046), (HY + 0.0255, 0.0030, 0.0030)], BRASS,
     sides=12)
tube([(HY + 0.0060, 0.0048, 0.0048), (HY + 0.0044, 0.0048, 0.0048)], METAL, sides=12, cap=(False, False))
tube([(HY + 0.0044, 0.0032, 0.0032), (HY - 0.0700, 0.0030, 0.0030), (HY - 0.0850, 0.0028, 0.0028),
      (HY - 0.0890, 0.0020, 0.0020), (HY - 0.0905, 0.0008, 0.0008)], BLUED, sides=10)
for k in range(3):  # the live collar near the tip
    y = HY - 0.0560 - k * 0.0070
    tube([(y, 0.0030, 0.0030), (y - 0.0020, 0.0046, 0.0046), (y - 0.0040, 0.0030, 0.0030)], COIL, sides=12,
         cap=(False, False))
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_coil", "wpn_brass"], "WeaponBaton",
       os.path.join(out_dir, "wpn_7.glb"))

# ---- wpn_8: flamethrower (icon 93: fuel tanks on the receiver, nozzle and a pilot burner) ------------------------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_tank", "wpn_flame", "wpn_hose", "wpn_grip", "wpn_brass"])
BLUED, METAL, DARK, TANK, FLAME, HOSE, GRIP, BRASS = (M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_tank"],
                                                      M["wpn_flame"], M["wpn_hose"], M["wpn_grip"], M["wpn_brass"])
hand_grip(GRIP)
slab(HX - 0.0050, HX + 0.0050, HY - 0.0450, HY + 0.0250, -0.0190, -0.0055, BLUED, 0.0010)  # receiver
for sx in (-1.0, 1.0):  # the two fuel tanks along the top
    tube([(HY + 0.0180, 0.0038, 0.0038, HX + sx * 0.0054, -0.0270), (HY + 0.0140, 0.0052, 0.0052, HX + sx * 0.0054, -0.0270),
          (HY - 0.0310, 0.0052, 0.0052, HX + sx * 0.0054, -0.0270), (HY - 0.0350, 0.0038, 0.0038, HX + sx * 0.0054, -0.0270)],
         TANK, sides=12)
    tube([(HY + 0.0090, 0.0046, 0.0046, HX + sx * 0.0054, -0.0270), (HY + 0.0078, 0.0046, 0.0046, HX + sx * 0.0054, -0.0270)],
         BRASS, sides=12, cap=(False, False))
    tube([(HY - 0.0230, 0.0046, 0.0046, HX + sx * 0.0054, -0.0270), (HY - 0.0242, 0.0046, 0.0046, HX + sx * 0.0054, -0.0270)],
         BRASS, sides=12, cap=(False, False))
tube([(HY - 0.0450, 0.0038, 0.0038, HX, -0.0120), (HY - 0.0700, 0.0038, 0.0038, HX, -0.0120)], BLUED, sides=12)
tube([(HY - 0.0700, 0.0038, 0.0038, HX, -0.0120), (HY - 0.0760, 0.0052, 0.0052, HX, -0.0120),
      (HY - 0.0810, 0.0056, 0.0056, HX, -0.0120)], METAL, sides=12)
tube([(HY - 0.0812, 0.0040, 0.0040, HX, -0.0120), (HY - 0.0808, 0.0040, 0.0040, HX, -0.0120)], DARK, sides=10)
tube([(HY - 0.0480, 0.0018, 0.0018, HX, -0.0030), (HY - 0.0620, 0.0018, 0.0018, HX, -0.0030)], METAL, sides=8)
tube([(HY - 0.0620, 0.0026, 0.0026, HX, -0.0030), (HY - 0.0660, 0.0018, 0.0018, HX, -0.0030),
      (HY - 0.0690, 0.0004, 0.0004, HX, -0.0030)], FLAME, sides=8, cap=(False, True))
# the fore grip at the support point
slab(HX - 0.0032, HX + 0.0032, HY - 0.0620, HY - 0.0540, -0.0060, 0.0135, GRIP, 0.0008)
slab(HX - 0.0036, HX + 0.0036, HY - 0.0630, HY - 0.0530, 0.0125, 0.0155, DARK, 0.0005)
tube([(HY + 0.0180, 0.0030, 0.0030, HX + 0.0064, -0.0250), (HY + 0.0320, 0.0030, 0.0030, HX + 0.0086, -0.0180),
      (HY + 0.0410, 0.0030, 0.0030, HX + 0.0086, -0.0040), (HY + 0.0440, 0.0030, 0.0030, HX + 0.0074, 0.0080)], HOSE,
     sides=8)
trigger_guard(BLUED, HY - 0.0198, HY - 0.0060, -0.0055, 0.0092)
trigger(METAL, HY - 0.0130, -0.0055, 0.0062)
slab(HX - 0.0036, HX + 0.0036, HY - 0.0430, HY - 0.0300, -0.0210, -0.0190, DARK, 0.0004)  # sight rail
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_tank", "wpn_flame", "wpn_hose", "wpn_grip", "wpn_brass"],
       "WeaponFlamethrower", os.path.join(out_dir, "wpn_8.glb"))

# ---- wpn_9: silenced smg (icon 94: the smg with a long can on its muzzle) ----------------------------------------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"])
BLUED, METAL, DARK, GRIP = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"]
hand_grip(GRIP)
slab(HX - 0.0048, HX + 0.0048, HY - 0.0300, HY + 0.0250, -0.0190, -0.0060, BLUED, 0.0010)  # receiver
tube([(HY - 0.0280, 0.0056, 0.0056, HX, -0.0125), (HY - 0.0980, 0.0056, 0.0056, HX, -0.0125)], BLUED, sides=14)
tube([(HY - 0.0280, 0.0062, 0.0062, HX, -0.0125), (HY - 0.0310, 0.0062, 0.0062, HX, -0.0125)], METAL, sides=14,
     cap=(False, False))
tube([(HY - 0.0940, 0.0062, 0.0062, HX, -0.0125), (HY - 0.0970, 0.0062, 0.0062, HX, -0.0125)], METAL, sides=14,
     cap=(False, False))
tube([(HY - 0.0974, 0.0024, 0.0024, HX, -0.0125), (HY - 0.0970, 0.0024, 0.0024, HX, -0.0125)], DARK, sides=10)
# the magazine at the support point
slab(HX - 0.0036, HX + 0.0036, HY - 0.0640, HY - 0.0520, -0.0060, 0.0480, BLUED, 0.0006)
slab(HX - 0.0040, HX + 0.0040, HY - 0.0650, HY - 0.0510, 0.0480, 0.0512, DARK, 0.0005)
trigger_guard(BLUED, HY - 0.0200, HY - 0.0060, -0.0060, 0.0095)
trigger(METAL, HY - 0.0132, -0.0060, 0.0065)
tube([(HY + 0.0250, 0.0040, 0.0050, HX, -0.0125), (HY + 0.0550, 0.0048, 0.0072, HX, -0.0100),
      (HY + 0.0750, 0.0052, 0.0092, HX, -0.0080)], BLUED, sides=12)
slab(HX - 0.0056, HX + 0.0056, HY + 0.0750, HY + 0.0778, -0.0170, 0.0012, DARK, 0.0006)
slab(HX - 0.0016, HX + 0.0016, HY - 0.0100, HY - 0.0020, -0.0218, -0.0190, METAL, 0.0006)
slab(HX - 0.0011, HX + 0.0011, HY - 0.1000, HY - 0.0970, -0.0200, -0.0180, DARK, 0.0004)
slab(HX - 0.0034, HX - 0.0016, HY + 0.0100, HY + 0.0140, -0.0212, -0.0190, DARK, 0.0004)
slab(HX + 0.0016, HX + 0.0034, HY + 0.0100, HY + 0.0140, -0.0212, -0.0190, DARK, 0.0004)
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponSilencedSmg",
       os.path.join(out_dir, "wpn_9.glb"))

# ---- wpn_10: dual pistol (icon 95: the machine pistol with a magazine ahead of the trigger guard) ----------------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"])
BLUED, METAL, DARK, GRIP = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"]
hand_grip(GRIP)
slab(HX - 0.0043, HX + 0.0043, HY - 0.0300, HY + 0.0100, -0.0095, -0.0015, BLUED, 0.0007)  # frame
slab(HX - 0.0041, HX + 0.0041, HY - 0.0450, HY + 0.0120, -0.0202, -0.0090, BLUED, 0.0010)  # slide
slab(HX - 0.0038, HX + 0.0038, HY - 0.0520, HY - 0.0450, -0.0194, -0.0104, DARK, 0.0005)  # compensator
tube([(HY - 0.0518, 0.0019, 0.0019, HX, -0.0141), (HY - 0.0560, 0.0019, 0.0019, HX, -0.0141)], METAL, sides=10)
tube([(HY - 0.0562, 0.0012, 0.0012, HX, -0.0141), (HY - 0.0559, 0.0012, 0.0012, HX, -0.0141)], DARK, sides=8)
# the magazine at the support point
slab(HX - 0.0036, HX + 0.0036, HY - 0.0640, HY - 0.0520, -0.0060, 0.0440, BLUED, 0.0006)
slab(HX - 0.0040, HX + 0.0040, HY - 0.0650, HY - 0.0510, 0.0440, 0.0470, DARK, 0.0005)
trigger_guard(BLUED, HY - 0.0198, HY - 0.0060, -0.0015, 0.0092)
trigger(METAL, HY - 0.0130, -0.0015, 0.0062)
slab(HX - 0.0038, HX - 0.0018, HY + 0.0050, HY + 0.0092, -0.0224, -0.0202, DARK, 0.0004)
slab(HX + 0.0018, HX + 0.0038, HY + 0.0050, HY + 0.0092, -0.0224, -0.0202, DARK, 0.0004)
slab(HX - 0.0011, HX + 0.0011, HY - 0.0420, HY - 0.0390, -0.0222, -0.0202, DARK, 0.0004)
slab(HX - 0.0014, HX + 0.0014, HY + 0.0120, HY + 0.0180, -0.0170, -0.0110, BLUED, 0.0005)
slab(HX + 0.0004, HX + 0.0036, HY - 0.0330, HY - 0.0250, -0.0205, -0.0198, DARK, 0.0003)
slab(HX + 0.0040, HX + 0.0052, HY - 0.0130, HY - 0.0040, -0.0080, -0.0046, METAL, 0.0005)
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponDualPistol",
       os.path.join(out_dir, "wpn_10.glb"))
