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
# tools/models/blender/build_ped.py uses: x lateral with the ped's left on +x, y up, the front on -z) and the shapes follow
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
#
# A weapon is seen at arm's length on a body of ~200 px: the silhouette is what has to read, and the triangle budget
# is spent on it. Turn 452: a chamfer is now an octagonal cross-section (the 4 long edges of a block, 28 tris) instead
# of a fully rounded box (56 tris with 8 sub-millimetre corner triangles), tiny parts (trigger, guard, grip, pins) are
# plain boxes, thin tubes are 8-sided, every tube says explicitly whether its ends are capped (a tube entering a body
# is not), the coils are one wavy tube instead of stacked rings, the pin ring is one oval, and the three duplicate
# SMG magazines are a shared helper. Each weapon stays under BUDGET tris (finish() checks).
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

# The triangle budget of one weapon model (the NPC stands 1-3 cells away, a weapon is 4-10 cm on screen).
BUDGET = 700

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


def plain_box(x0, x1, y0, y1, z0, z1, material, smooth=False):
    """A sharp box, 12 tris: the small parts that never read as anything but a box at arm's length."""
    corners = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
               (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    v = [bm.verts.new(to_blender(c)) for c in corners]
    quads = ((1, 2, 6, 5, (1, 0, 0)), (0, 4, 7, 3, (-1, 0, 0)), (3, 7, 6, 2, (0, 1, 0)),
             (0, 1, 5, 4, (0, -1, 0)), (4, 5, 6, 7, (0, 0, 1)), (0, 3, 2, 1, (0, 0, -1)))
    for a, b, c, d, outward in quads:
        add_face([v[a], v[b], v[c], v[d]], material, Vector(outward), smooth)


def slab(x0, x1, y0, y1, z0, z1, material, chamfer=0.0, smooth=False):
    """An axis-aligned block along the barrel (y). With `chamfer` its four long edges are cut and the cross-section is
    an octagon (28 tris, the bevel that catches the light along a slide or a receiver); without, a plain box (12).
    The old full chamfer rounded all twelve edges and spent 56 tris — 28 of them in sub-millimetre corner triangles
    nobody can see on a body 200 px tall."""
    cx, cy, cz = (x0 + x1) * 0.5, (y0 + y1) * 0.5, (z0 + z1) * 0.5
    hx, hy, hz = (x1 - x0) * 0.5, (y1 - y0) * 0.5, (z1 - z0) * 0.5
    r = min(chamfer, hx * 0.7, hz * 0.7)
    if r <= 1e-5:
        plain_box(x0, x1, y0, y1, z0, z1, material, smooth)
        return
    # Octagonal section in x/z, swept along y: 8 vertices at each end.
    def section(y):
        return [(cx + sx * hx, y, cz + sz * (hz - r)) for sx, sz in ((-1, -1), (1, -1))] + \
               [(cx + sx * (hx - r), y, cz + sz * hz) for sx, sz in ((1, -1), (1, 1))] + \
               [(cx + sx * hx, y, cz + sz * (hz - r)) for sx, sz in ((1, 1), (-1, 1))] + \
               [(cx + sx * (hx - r), y, cz + sz * hz) for sx, sz in ((-1, 1), (-1, -1))]
    a = [bm.verts.new(to_blender(p)) for p in section(y0)]
    b = [bm.verts.new(to_blender(p)) for p in section(y1)]
    # Outward direction of facet i of the octagon, corners (-1,-1) -> (1,-1) -> (1,1) -> (-1,1) counter-clockwise in
    # x/z: 0 flat -z, 1 chamfer (+x,-z), 2 flat +x, 3 chamfer (+x,+z), 4 flat +z, 5 chamfer (-x,+z), 6 flat -x, 7
    # chamfer (-x,-z).
    dirs = [(0, -1), (1, -1), (1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0), (-1, -1)]
    for i in range(8):
        j = (i + 1) % 8
        add_face([a[i], a[j], b[j], b[i]], material, Vector((dirs[i][0] + dirs[j][0], 0.0, dirs[i][1] + dirs[j][1])),
                 smooth)
    add_face(list(reversed(a)), material, Vector((0.0, -1.0, 0.0)), False)
    add_face(list(b), material, Vector((0.0, 1.0, 0.0)), False)


def tube(stations, material, sides=8, cap=(False, True), smooth=True):
    """A tube along the barrel's own axis (-y). A station is (y, rx, rz) — an ellipse across x and z — or
    (y, rx, rz, cx, cz) to offset that ring's centre (a stock that drops at the butt, a tube hung under the bore).
    `cap` defaults to (start open, end closed): a tube's rear end is almost always inside the body it leaves, and a
    cap buried in the receiver is a hidden face. `sides` 8 is enough for anything thinner than 6 mm."""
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
        for i in range(sides):
            j = (i + 1) % sides
            # The outward side of a ring facet is its radial direction at the middle angle of the facet — robust
            # for a displaced or swelling station, where a face-centre-minus-centre test is not.
            am = 2.0 * math.pi * (i + 0.5) / sides
            add_face([a[i], a[j], b[j], b[i]], material, Vector((math.cos(am), 0.0, math.sin(am))), smooth)
    # The caps face away from the tube's own length: the stations run rear-to-front (decreasing y) on every gun
    # except a bottle or a scope tube that was listed the other way round, and a forced -y cap on those faced into
    # the object (a dark backface on a double-sided material, a culled hole on a single-sided one).
    forward = Vector((0.0, 1.0 if stations[-1][0] < stations[0][0] else -1.0, 0.0))
    if cap[0]:
        add_face(list(reversed(loops[0])), material, forward, False)
    if cap[1]:
        add_face(list(loops[-1]), material, Vector((-forward.x, -forward.y, -forward.z)), False)


def coil(y0, y1, r_core, r_peak, material, bumps=3, sides=8, cx=HX, cz=HZ, rx_scale=1.0):
    """A live coil: one corrugated tube — the radius swells and falls `bumps` times between y0 and y1 — instead of
    three or four separate collars ('tyres' with a sharp step at each end). One tube, 8 sides, ~2·bumps·sides tris."""
    stations = []
    steps = bumps * 2
    for k in range(steps + 1):
        t = k / float(steps)
        y = y0 + (y1 - y0) * t
        r = r_core + (r_peak - r_core) * (0.5 - 0.5 * math.cos(2.0 * math.pi * bumps * t))
        stations.append((y, r, r, cx, cz))
    tube(stations, material, sides=sides, cap=(False, False))


def wedge(y0, y1, r0, r1, material, smooth=False):
    """A tapered block between two rectangular sections, r = (x0, x1, z0, z1) — a slide that narrows at the muzzle,
    a stock comb, a pump that swells."""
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


def wedge_z(z0, z1, r0, r1, material, smooth=False):
    """A tapered block between two rectangular sections at z0 and z1, r = (x0, x1, y0, y1) — a magazine hanging under
    the gun that leans forward towards its base plate."""
    a = [bm.verts.new(to_blender((r0[0], r0[2], z0))), bm.verts.new(to_blender((r0[1], r0[2], z0))),
         bm.verts.new(to_blender((r0[1], r0[3], z0))), bm.verts.new(to_blender((r0[0], r0[3], z0)))]
    b = [bm.verts.new(to_blender((r1[0], r1[2], z1))), bm.verts.new(to_blender((r1[1], r1[2], z1))),
         bm.verts.new(to_blender((r1[1], r1[3], z1))), bm.verts.new(to_blender((r1[0], r1[3], z1)))]
    add_face(a, material, Vector((0.0, 0.0, -1.0)), smooth)
    add_face(b, material, Vector((0.0, 0.0, 1.0)), smooth)
    add_face([a[0], a[1], b[1], b[0]], material, Vector((0.0, -1.0, 0.0)), smooth)
    add_face([a[2], a[3], b[3], b[2]], material, Vector((0.0, 1.0, 0.0)), smooth)
    add_face([a[0], a[3], b[3], b[0]], material, Vector((-1.0, 0.0, 0.0)), smooth)
    add_face([a[1], a[2], b[2], b[1]], material, Vector((1.0, 0.0, 0.0)), smooth)


def hand_grip(material, half_x=0.0039, half_z=0.0058, y0=None, y1=None, chamfer=0.0009):
    """The grip inside the fist: the hand model is a mitten from y = HY-0.014 to HY+0.016, so this is the bar the
    fingers close around — a box the hand hides, with only its ends showing out of the top and bottom (it is inside
    the hand: no chamfer is visible on it)."""
    y0 = HY - 0.0130 if y0 is None else y0
    y1 = HY + 0.0160 if y1 is None else y1
    slab(HX - half_x, HX + half_x, y0, y1, HZ - half_z, HZ + half_z, material, 0.0)


def trigger_guard(material, y_front, y_back, z_top, z_bottom, half_x=0.0025, thick=0.0020):
    """The trigger guard: a strap in front of the trigger at `y_front` and the bow under it running back to the
    grip at `y_back`, from the frame's underside `z_top` down to `z_bottom`. Two plain boxes."""
    plain_box(HX - half_x, HX + half_x, y_front, y_front + thick, z_top, z_bottom, material)
    plain_box(HX - half_x, HX + half_x, y_front, y_back, z_bottom - thick, z_bottom, material)


def trigger(material, y, z_top, length=0.0060, half_x=0.0014):
    plain_box(HX - half_x, HX + half_x, y - 0.0017, y + 0.0017, z_top, z_top + length, material)


def weapon_frame(guard_material, trigger_material, grip_material, z_top, z_bottom, y_guard, y_back, y_trigger,
                 half_x=0.0025, trigger_len=0.0060, grip_half_z=0.0058):
    """The grip in the fist, the trigger guard and the trigger: every gun has them in the same order at the same
    place, and the eight weapons that carry a cannon keep them identical through this one call."""
    hand_grip(grip_material, half_z=grip_half_z)
    trigger_guard(guard_material, y_guard, y_back, z_top, z_bottom, half_x=half_x)
    trigger(trigger_material, y_trigger, z_top, trigger_len)


def magazine_hanging(material, body_material, top_z, bottom_z, y0, y1, lean=0.0020, half_x=0.0036, base=0.0032,
                     base_chamfer=0.0005):
    """A box magazine under the gun at the support point: a tapered block leaning a little forward towards its base
    plate, which is a flat box on the end. `lean` is how far the base is pulled forward (-y)."""
    wedge_z(top_z, bottom_z - base, (HX - half_x, HX + half_x, y0, y1),
            (HX - half_x, HX + half_x, y0 - lean, y1 - lean), material)
    plain_box(HX - half_x - 0.0004, HX + half_x + 0.0004, y0 - lean - 0.0010, y1 - lean + 0.0010, bottom_z - base,
              bottom_z, body_material)


def sights(material, y_rear, y_front, z_rear, z_front=None, rear_half=0.0040, mid=0.0018, rear_len=0.0040,
           front_len=0.0030):
    """A rear notch and a front post, each standing on the surface it sits on (`z_rear` the slide's or receiver's
    top, `z_front` the barrel's or suppressor's where that is the higher one): three plain boxes."""
    if z_front is None:
        z_front = z_rear
    plain_box(HX - rear_half, HX - mid, y_rear, y_rear + rear_len, z_rear - 0.0022, z_rear, material)
    plain_box(HX + mid, HX + rear_half, y_rear, y_rear + rear_len, z_rear - 0.0022, z_rear, material)
    plain_box(HX - 0.0011, HX + 0.0011, y_front, y_front + front_len, z_front - 0.0020, z_front, material)


def mag_base(material, y0, y1, half_x=0.0041, half_z=0.0062):
    """The plate at the bottom of the grip, inside/below the fist (a plain box: the hand hides its sides)."""
    plain_box(HX - half_x, HX + half_x, y0, y1, HZ - half_z, HZ + half_z, material)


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


TOTALS = []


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
    tris = sum(len(p.vertices) - 2 for p in me.polygons)
    verts = len(me.vertices)
    # A material slot nobody drew a face with is a free extra draw range in the renderer: say so.
    used = set(p.material_index for p in me.polygons)
    unused = [m.name for i, m in enumerate(me.materials) if i not in used]
    TOTALS.append((os.path.basename(out_glb), tris, verts, len(me.materials), len(used)))
    mins = [min(v.co[i] for v in me.vertices) for i in range(3)]
    maxs = [max(v.co[i] for v in me.vertices) for i in range(3)]
    if tris > BUDGET:
        print("!! %s: %d tris over the %d budget" % (os.path.basename(out_glb), tris, BUDGET))
    if unused:
        print("!! %s: unused material slots %s" % (os.path.basename(out_glb), ", ".join(unused)))
    print("@@JSON@@" + json.dumps({
        "file": out_glb, "tris": tris, "verts": verts, "faces": len(me.polygons),
        "materials": [m.name for m in me.materials], "materials_used": len(used),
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
weapon_frame(BLUED, METAL, GRIP, -0.0012, 0.0092, HY - 0.0198, HY - 0.0060, HY - 0.0130)
mag_base(DARK, HY - 0.0158, HY - 0.0128)
slab(HX - 0.0043, HX + 0.0043, HY - 0.0200, HY + 0.0100, -0.0092, -0.0012, BLUED, 0.0007)   # frame
slab(HX - 0.0041, HX + 0.0041, HY - 0.0280, HY + 0.0120, -0.0202, -0.0088, BLUED, 0.0010)   # slide
# the slide's nose: the last 6 mm narrow and rise a touch, which is what a slide bevel reads as from the side
wedge(HY - 0.0280, HY - 0.0340, (HX - 0.0041, HX + 0.0041, -0.0198, -0.0092),
      (HX - 0.0032, HX + 0.0032, -0.0190, -0.0102), BLUED)
tube([(HY - 0.0336, 0.0021, 0.0021, HX, -0.0145), (HY - 0.0392, 0.0021, 0.0021, HX, -0.0145)], METAL, sides=8)
tube([(HY - 0.0396, 0.0013, 0.0013, HX, -0.0145), (HY - 0.0393, 0.0013, 0.0013, HX, -0.0145)], DARK, sides=8)
sights(DARK, HY + 0.0050, HY - 0.0318, -0.0202, -0.0190)
# the hammer, cocked back, over a beavertail that reaches behind the slide
wedge(HY + 0.0115, HY + 0.0178, (HX - 0.0016, HX + 0.0016, -0.0176, -0.0120),
      (HX - 0.0012, HX + 0.0012, -0.0168, -0.0128), BLUED)
wedge(HY + 0.0100, HY + 0.0190, (HX - 0.0040, HX + 0.0040, -0.0112, -0.0070),
      (HX - 0.0024, HX + 0.0024, -0.0102, -0.0078), BLUED)
plain_box(HX + 0.0004, HX + 0.0036, HY - 0.0250, HY - 0.0170, -0.0206, -0.0199, DARK)         # ejection port
for k in range(3):  # grip serrations on the slide's rear top
    plain_box(HX - 0.0042, HX + 0.0042, HY + 0.0006 + k * 0.0030, HY + 0.0016 + k * 0.0030, -0.0206, -0.0199, DARK)
plain_box(HX + 0.0040, HX + 0.0052, HY - 0.0130, HY - 0.0040, -0.0080, -0.0046, METAL)         # slide stop
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponPistol", os.path.join(out_dir, "wpn_0.glb"))

# ---- wpn_1: smg (icon 86: a compact machine pistol, magazine forward of the trigger guard, wire stock) ------------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"])
BLUED, METAL, DARK, GRIP = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"]
weapon_frame(BLUED, METAL, GRIP, -0.0060, 0.0090, HY - 0.0200, HY - 0.0060, HY - 0.0132, trigger_len=0.0065)
slab(HX - 0.0050, HX + 0.0050, HY - 0.0700, HY + 0.0180, -0.0180, -0.0060, BLUED, 0.0010)   # receiver
plain_box(HX - 0.0036, HX + 0.0036, HY - 0.0660, HY + 0.0150, -0.0200, -0.0175, DARK)         # top rib
tube([(HY - 0.0690, 0.0024, 0.0024, HX, -0.0120), (HY - 0.0770, 0.0024, 0.0024, HX, -0.0120)], METAL, sides=8)
tube([(HY - 0.0770, 0.0034, 0.0034, HX, -0.0120), (HY - 0.0820, 0.0034, 0.0034, HX, -0.0120)], METAL, sides=8)
tube([(HY - 0.0824, 0.0015, 0.0015, HX, -0.0120), (HY - 0.0821, 0.0015, 0.0015, HX, -0.0120)], DARK, sides=8)
# the magazine at the support point, leaning forward towards its base plate
magazine_hanging(BLUED, DARK, -0.0060, 0.0532, HY - 0.0640, HY - 0.0520, lean=0.0026)
# the wire stock: two rods, a crossbar and a butt plate set a little below the receiver axis
plain_box(HX - 0.0046, HX - 0.0034, HY + 0.0180, HY + 0.0440, -0.0180, -0.0164, METAL)
plain_box(HX + 0.0034, HX + 0.0046, HY + 0.0180, HY + 0.0440, -0.0180, -0.0164, METAL)
plain_box(HX - 0.0046, HX + 0.0046, HY + 0.0356, HY + 0.0372, -0.0180, -0.0164, METAL)
wedge(HY + 0.0440, HY + 0.0496, (HX - 0.0048, HX + 0.0048, -0.0192, -0.0152),
      (HX - 0.0044, HX + 0.0044, -0.0192, -0.0128), DARK)
plain_box(HX - 0.0016, HX + 0.0016, HY - 0.0040, HY + 0.0040, -0.0245, -0.0200, METAL)         # cocking knob
sights(DARK, HY + 0.0060, HY - 0.0730, -0.0200, -0.0144)
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponSmg", os.path.join(out_dir, "wpn_1.glb"))

# ---- wpn_2: rocket launcher (icon 87: a tube with a scope, a rear grip in the fist and a fore grip) --------------
M = start(["wpn_tank", "wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip", "wpn_grenade"])
TANK, BLUED, METAL, DARK, GRIP, WARHEAD = (M["wpn_tank"], M["wpn_blued"], M["wpn_metal"], M["wpn_dark"],
                                           M["wpn_grip"], M["wpn_grenade"])
TUBE_Z = -0.0185
weapon_frame(BLUED, METAL, GRIP, -0.0088, 0.0100, HY - 0.0198, HY - 0.0060, HY - 0.0130)
tube([(HY + 0.0900, 0.0092, 0.0092, HX, TUBE_Z), (HY - 0.1250, 0.0092, 0.0092, HX, TUBE_Z)], TANK, sides=12)
for y in (HY + 0.0400, HY - 0.0400, HY - 0.1000):  # bands round the tube
    tube([(y + 0.0030, 0.0098, 0.0098, HX, TUBE_Z), (y - 0.0030, 0.0098, 0.0098, HX, TUBE_Z)], BLUED, sides=12,
         cap=(False, False))
# the muzzle collar: a chamfered heat shield, then the warhead's rounded ogive
tube([(HY - 0.1250, 0.0092, 0.0092, HX, TUBE_Z), (HY - 0.1272, 0.0104, 0.0104, HX, TUBE_Z),
      (HY - 0.1382, 0.0108, 0.0108, HX, TUBE_Z), (HY - 0.1402, 0.0098, 0.0098, HX, TUBE_Z)], BLUED, sides=12)
tube([(HY - 0.1400, 0.0072, 0.0072, HX, TUBE_Z), (HY - 0.1470, 0.0068, 0.0068, HX, TUBE_Z),
      (HY - 0.1530, 0.0054, 0.0054, HX, TUBE_Z), (HY - 0.1575, 0.0034, 0.0034, HX, TUBE_Z),
      (HY - 0.1604, 0.0014, 0.0014, HX, TUBE_Z)], WARHEAD, sides=10)
tube([(HY + 0.0700, 0.0092, 0.0092, HX, TUBE_Z), (HY + 0.0760, 0.0110, 0.0110, HX, TUBE_Z),
      (HY + 0.0900, 0.0110, 0.0110, HX, TUBE_Z)], BLUED, sides=12)
tube([(HY + 0.0904, 0.0080, 0.0080, HX, TUBE_Z), (HY + 0.0894, 0.0080, 0.0080, HX, TUBE_Z)], DARK, sides=10,
     cap=(True, False))
# the scope on the tube's top, in two plain rings instead of two clamped boxes
tube([(HY + 0.0060, 0.0034, 0.0034, HX, TUBE_Z - 0.0140), (HY - 0.0360, 0.0034, 0.0034, HX, TUBE_Z - 0.0140)],
     DARK, sides=8, cap=(False, False))
tube([(HY - 0.0360, 0.0040, 0.0040, HX, TUBE_Z - 0.0140), (HY - 0.0410, 0.0040, 0.0040, HX, TUBE_Z - 0.0140)],
     METAL, sides=8)
tube([(HY + 0.0125, 0.0040, 0.0040, HX, TUBE_Z - 0.0140), (HY + 0.0060, 0.0040, 0.0040, HX, TUBE_Z - 0.0140)],
     METAL, sides=8, cap=(True, False))
for y in (HY + 0.0020, HY - 0.0300):
    tube([(y + 0.0024, 0.0048, 0.0048, HX, TUBE_Z - 0.0140), (y - 0.0024, 0.0048, 0.0048, HX, TUBE_Z - 0.0140)],
         DARK, sides=8, cap=(False, False))
# the fore grip, at the support point
plain_box(HX - 0.0034, HX + 0.0034, HY - 0.0620, HY - 0.0540, -0.0090, 0.0140, GRIP)
plain_box(HX - 0.0038, HX + 0.0038, HY - 0.0630, HY - 0.0530, 0.0130, 0.0160, DARK)
finish(bm, ["wpn_tank", "wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip", "wpn_grenade"], "WeaponRocket",
       os.path.join(out_dir, "wpn_2.glb"))

# ---- wpn_3: shocker (icon 88: a short gun with a live coil and a bulbous emitter) --------------------------------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip", "wpn_coil"])
BLUED, METAL, DARK, GRIP, COIL = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"], M["wpn_coil"]
weapon_frame(BLUED, METAL, GRIP, -0.0060, 0.0090, HY - 0.0198, HY - 0.0060, HY - 0.0130, trigger_len=0.0062)
slab(HX - 0.0046, HX + 0.0046, HY - 0.0300, HY + 0.0150, -0.0195, -0.0060, BLUED, 0.0009)   # body
COIL_Z = -0.0125
tube([(HY - 0.0300, 0.0030, 0.0034, HX, COIL_Z), (HY - 0.0560, 0.0030, 0.0034, HX, COIL_Z)], BLUED, sides=8,
     cap=(False, False))
coil(HY - 0.0316, HY - 0.0544, 0.0032, 0.0056, COIL, bumps=4, sides=8, cz=COIL_Z)
tube([(HY - 0.0560, 0.0036, 0.0040, HX, COIL_Z), (HY - 0.0620, 0.0060, 0.0066, HX, COIL_Z),
      (HY - 0.0680, 0.0062, 0.0068, HX, COIL_Z), (HY - 0.0730, 0.0044, 0.0048, HX, COIL_Z),
      (HY - 0.0760, 0.0016, 0.0018, HX, COIL_Z)], METAL, sides=10)
tube([(HY - 0.0762, 0.0014, 0.0016, HX, COIL_Z), (HY - 0.0780, 0.0012, 0.0014, HX, COIL_Z)], COIL, sides=6)
sights(DARK, HY + 0.0060, HY - 0.0292, -0.0195, -0.0195)
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip", "wpn_coil"], "WeaponShocker",
       os.path.join(out_dir, "wpn_3.glb"))

# ---- wpn_4: molotov bottle (icon 89: the green bottle, its rag and the flame) -------------------------------------
M = start(["wpn_bottle", "wpn_rag", "wpn_dark", "wpn_flame"])
GLASS, RAG, DARK, FLAME = M["wpn_bottle"], M["wpn_rag"], M["wpn_dark"], M["wpn_flame"]
tube([(HY - 0.0250, 0.0038, 0.0038), (HY - 0.0222, 0.0086, 0.0086), (HY - 0.0180, 0.0100, 0.0100),
      (HY + 0.0020, 0.0100, 0.0100), (HY + 0.0120, 0.0088, 0.0088), (HY + 0.0180, 0.0052, 0.0052),
      (HY + 0.0230, 0.0038, 0.0038), (HY + 0.0380, 0.0038, 0.0038), (HY + 0.0400, 0.0048, 0.0048),
      (HY + 0.0422, 0.0036, 0.0036)], GLASS, sides=10, cap=(True, True))
tube([(HY - 0.0080, 0.0103, 0.0103), (HY + 0.0040, 0.0103, 0.0103)], DARK, sides=10, cap=(False, False))  # label band
tube([(HY + 0.0422, 0.0034, 0.0034), (HY + 0.0460, 0.0044, 0.0044), (HY + 0.0520, 0.0030, 0.0030),
      (HY + 0.0580, 0.0036, 0.0036)], RAG, sides=8)
# the flame: three short splayed tongues instead of one straight cone, so it does not read as a spike
for cx, cz, tip, length in ((-0.0016, 0.0005, -0.0024, 0.0130), (0.0014, 0.0010, 0.0022, 0.0115),
                            (0.0002, -0.0014, 0.0004, 0.0120)):
    tube([(HY + 0.0572, 0.0022, 0.0022, HX + 0.0, 0.0), (HY + 0.0572 + length * 0.5, 0.0017, 0.0017, HX + cx * 0.5,
          cz * 0.5), (HY + 0.0572 + length, 0.0005, 0.0005, HX + tip, cz)], FLAME, sides=6)
finish(bm, ["wpn_bottle", "wpn_rag", "wpn_dark", "wpn_flame"], "WeaponMolotov", os.path.join(out_dir, "wpn_4.glb"))

# ---- wpn_5: grenade (icon 90: the fragmentation grenade, cap, lever and pin ring) ---------------------------------
M = start(["wpn_grenade", "wpn_metal", "wpn_dark"])
BODY, METAL, DARK = M["wpn_grenade"], M["wpn_metal"], M["wpn_dark"]
tube([(HY - 0.0110, 0.0022, 0.0022), (HY - 0.0080, 0.0056, 0.0060), (HY - 0.0020, 0.0076, 0.0078),
      (HY + 0.0040, 0.0076, 0.0078), (HY + 0.0090, 0.0056, 0.0060), (HY + 0.0112, 0.0030, 0.0034)], BODY,
     sides=10, cap=(True, True))
tube([(HY + 0.0008, 0.0080, 0.0082), (HY + 0.0026, 0.0080, 0.0082)], DARK, sides=10, cap=(False, False))
tube([(HY + 0.0112, 0.0028, 0.0032), (HY + 0.0160, 0.0022, 0.0026)], METAL, sides=8)          # the fuse
plain_box(HX - 0.0030, HX + 0.0030, HY + 0.0146, HY + 0.0170, -0.0066, -0.0034, METAL)         # the hinge block
# the lever (spoon): one tapered arm from the hinge down the body
wedge(HY + 0.0050, HY + 0.0150, (HX - 0.0014, HX + 0.0014, -0.0096, -0.0080),
      (HX - 0.0011, HX + 0.0011, -0.0080, -0.0066), METAL)
# the pin ring: four plain bars forming the loop beside the fuse
plain_box(HX - 0.0058, HX - 0.0046, HY + 0.0110, HY + 0.0166, 0.0026, 0.0034, METAL)
plain_box(HX - 0.0058, HX - 0.0046, HY + 0.0110, HY + 0.0166, -0.0034, -0.0026, METAL)
plain_box(HX - 0.0058, HX - 0.0046, HY + 0.0158, HY + 0.0166, -0.0034, 0.0034, METAL)
plain_box(HX - 0.0058, HX - 0.0046, HY + 0.0110, HY + 0.0118, -0.0034, 0.0034, METAL)
finish(bm, ["wpn_grenade", "wpn_metal", "wpn_dark"], "WeaponGrenade", os.path.join(out_dir, "wpn_5.glb"))

# ---- wpn_6: shotgun (icon 91: barrel, magazine tube, pump fore-end and a wooden stock) ---------------------------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_wood", "wpn_brass"])
BLUED, METAL, DARK, WOOD, BRASS = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_wood"], M["wpn_brass"]
weapon_frame(BLUED, METAL, DARK, -0.0060, 0.0090, HY - 0.0215, HY - 0.0080, HY - 0.0155, trigger_len=0.0062)
slab(HX - 0.0048, HX + 0.0048, HY - 0.0150, HY + 0.0300, -0.0190, -0.0060, BLUED, 0.0010)   # receiver
tube([(HY - 0.0140, 0.0034, 0.0034, HX, -0.0125), (HY - 0.0890, 0.0034, 0.0034, HX, -0.0125)], BLUED, sides=8)
tube([(HY - 0.0894, 0.0022, 0.0022, HX, -0.0125), (HY - 0.0891, 0.0022, 0.0022, HX, -0.0125)], DARK, sides=8)
tube([(HY - 0.0140, 0.0030, 0.0030, HX, -0.0050), (HY - 0.0780, 0.0030, 0.0030, HX, -0.0050)], BLUED, sides=8)
tube([(HY - 0.0780, 0.0032, 0.0032, HX, -0.0050), (HY - 0.0812, 0.0030, 0.0030, HX, -0.0050)], BRASS, sides=8)
# the pump fore-end at the support point
tube([(HY - 0.0710, 0.0050, 0.0058, HX, -0.0030), (HY - 0.0680, 0.0062, 0.0074, HX, -0.0030),
      (HY - 0.0640, 0.0054, 0.0062, HX, -0.0030), (HY - 0.0570, 0.0054, 0.0062, HX, -0.0030),
      (HY - 0.0520, 0.0064, 0.0076, HX, -0.0030), (HY - 0.0470, 0.0054, 0.0062, HX, -0.0030),
      (HY - 0.0440, 0.0050, 0.0058, HX, -0.0030)], WOOD, sides=10, cap=(True, True))
# the stock: a narrow neck behind the receiver opening into a deep butt that drops below the bore
tube([(HY + 0.0290, 0.0038, 0.0058, HX, -0.0130), (HY + 0.0440, 0.0048, 0.0080, HX, -0.0090),
      (HY + 0.0680, 0.0056, 0.0102, HX, -0.0032), (HY + 0.0850, 0.0060, 0.0120, HX, -0.0005)], WOOD, sides=10)
slab(HX - 0.0064, HX + 0.0064, HY + 0.0850, HY + 0.0880, -0.0126, 0.0112, DARK, 0.0010)       # butt plate
plain_box(HX - 0.0018, HX + 0.0018, HY + 0.0880, HY + 0.0892, -0.0100, -0.0050, WOOD)         # the butt's ribs
plain_box(HX - 0.0018, HX + 0.0018, HY + 0.0880, HY + 0.0892, 0.0044, 0.0094, WOOD)
plain_box(HX - 0.0009, HX + 0.0009, HY - 0.0862, HY - 0.0836, -0.0172, -0.0156, BRASS)         # front bead
plain_box(HX - 0.0022, HX + 0.0022, HY - 0.0060, HY + 0.0040, -0.0200, -0.0190, DARK)          # loading port
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_wood", "wpn_brass"], "WeaponShotgun",
       os.path.join(out_dir, "wpn_6.glb"))

# ---- wpn_7: electro baton (icon 92: a short rod, ribbed handle, live collar) -------------------------------------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_coil", "wpn_brass"])
BLUED, METAL, DARK, COIL, BRASS = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_coil"], M["wpn_brass"]
tube([(HY + 0.0210, 0.0052, 0.0052), (HY + 0.0240, 0.0048, 0.0048), (HY + 0.0255, 0.0030, 0.0030)], BRASS,
     sides=8)                                                                                  # pommel
tube([(HY + 0.0210, 0.0050, 0.0050), (HY + 0.0100, 0.0046, 0.0046), (HY - 0.0020, 0.0042, 0.0042),
      (HY - 0.0060, 0.0038, 0.0038)], DARK, sides=8, cap=(False, False))                      # tapered handle
tube([(HY - 0.0058, 0.0064, 0.0064), (HY - 0.0078, 0.0062, 0.0062), (HY - 0.0092, 0.0040, 0.0040)], METAL,
     sides=10, cap=(True, True))                                                               # hand guard
tube([(HY - 0.0090, 0.0032, 0.0032), (HY - 0.0700, 0.0030, 0.0030), (HY - 0.0850, 0.0026, 0.0026),
      (HY - 0.0890, 0.0018, 0.0018), (HY - 0.0905, 0.0008, 0.0008)], BLUED, sides=8)
coil(HY - 0.0560, HY - 0.0745, 0.0030, 0.0046, COIL, bumps=3, sides=8)                        # the live collar
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_coil", "wpn_brass"], "WeaponBaton",
       os.path.join(out_dir, "wpn_7.glb"))

# ---- wpn_8: flamethrower (icon 93: fuel tanks on the receiver, nozzle and a pilot burner) ------------------------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_tank", "wpn_flame", "wpn_hose", "wpn_grip"])
BLUED, METAL, DARK, TANK, FLAME, HOSE, GRIP = (M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_tank"],
                                               M["wpn_flame"], M["wpn_hose"], M["wpn_grip"])
weapon_frame(BLUED, METAL, GRIP, -0.0055, 0.0092, HY - 0.0198, HY - 0.0060, HY - 0.0130, trigger_len=0.0062)
slab(HX - 0.0050, HX + 0.0050, HY - 0.0450, HY + 0.0250, -0.0190, -0.0055, BLUED, 0.0010)   # receiver
# the two fuel tanks on the flanks of the receiver (above it they read as ears against the sight line), one clamp
for sx in (-1.0, 1.0):
    tube([(HY + 0.0160, 0.0032, 0.0032, HX + sx * 0.0092, -0.0122), (HY + 0.0110, 0.0042, 0.0042, HX + sx * 0.0092, -0.0122),
          (HY - 0.0300, 0.0042, 0.0042, HX + sx * 0.0092, -0.0122), (HY - 0.0350, 0.0032, 0.0032, HX + sx * 0.0092, -0.0122)],
         TANK, sides=8, cap=(True, True))
    tube([(HY + 0.0070, 0.0046, 0.0046, HX + sx * 0.0092, -0.0122), (HY + 0.0058, 0.0046, 0.0046, HX + sx * 0.0092, -0.0122)],
         METAL, sides=8, cap=(False, False))
plain_box(HX - 0.0134, HX + 0.0134, HY - 0.0140, HY - 0.0100, -0.0174, -0.0070, METAL)          # the tank clamp
tube([(HY - 0.0440, 0.0038, 0.0038, HX, -0.0120), (HY - 0.0700, 0.0038, 0.0038, HX, -0.0120)], BLUED, sides=8,
     cap=(False, False))
tube([(HY - 0.0700, 0.0038, 0.0038, HX, -0.0120), (HY - 0.0760, 0.0052, 0.0052, HX, -0.0120),
      (HY - 0.0810, 0.0056, 0.0056, HX, -0.0120)], METAL, sides=10)
tube([(HY - 0.0818, 0.0040, 0.0040, HX, -0.0120), (HY - 0.0813, 0.0040, 0.0040, HX, -0.0120)], DARK, sides=8)
tube([(HY - 0.0480, 0.0018, 0.0018, HX, -0.0030), (HY - 0.0620, 0.0018, 0.0018, HX, -0.0030)], METAL, sides=6)
tube([(HY - 0.0620, 0.0026, 0.0026, HX, -0.0030), (HY - 0.0660, 0.0018, 0.0018, HX, -0.0030),
      (HY - 0.0690, 0.0004, 0.0004, HX, -0.0030)], FLAME, sides=6)
# the fore grip at the support point
plain_box(HX - 0.0032, HX + 0.0032, HY - 0.0620, HY - 0.0540, -0.0060, 0.0135, GRIP)
plain_box(HX - 0.0036, HX + 0.0036, HY - 0.0630, HY - 0.0530, 0.0125, 0.0155, DARK)
# the hose: a wider arc from the right-hand tank round to the receiver's rear
tube([(HY + 0.0140, 0.0030, 0.0030, HX + 0.0100, -0.0130), (HY + 0.0270, 0.0030, 0.0030, HX + 0.0124, -0.0090),
      (HY + 0.0370, 0.0030, 0.0030, HX + 0.0124, 0.0000), (HY + 0.0400, 0.0030, 0.0030, HX + 0.0094, 0.0060),
      (HY + 0.0330, 0.0030, 0.0030, HX + 0.0060, 0.0064)], HOSE, sides=6)
plain_box(HX - 0.0036, HX + 0.0036, HY - 0.0430, HY - 0.0300, -0.0210, -0.0190, DARK)          # sight rail
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_tank", "wpn_flame", "wpn_hose", "wpn_grip"],
       "WeaponFlamethrower", os.path.join(out_dir, "wpn_8.glb"))

# ---- wpn_9: silenced smg (icon 94: the smg with a long can on its muzzle) ----------------------------------------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"])
BLUED, METAL, DARK, GRIP = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"]
weapon_frame(BLUED, METAL, GRIP, -0.0060, 0.0095, HY - 0.0200, HY - 0.0060, HY - 0.0132, trigger_len=0.0065)
slab(HX - 0.0048, HX + 0.0048, HY - 0.0300, HY + 0.0250, -0.0190, -0.0060, BLUED, 0.0010)   # receiver
# the suppressor: a smooth flare out of the receiver, a rib near the end and a narrowed mouth
tube([(HY - 0.0250, 0.0044, 0.0044, HX, -0.0125), (HY - 0.0300, 0.0058, 0.0058, HX, -0.0125),
      (HY - 0.0840, 0.0058, 0.0058, HX, -0.0125), (HY - 0.0862, 0.0063, 0.0063, HX, -0.0125),
      (HY - 0.0884, 0.0056, 0.0056, HX, -0.0125), (HY - 0.0970, 0.0052, 0.0052, HX, -0.0125),
      (HY - 0.0980, 0.0044, 0.0044, HX, -0.0125)], BLUED, sides=10)
tube([(HY - 0.0984, 0.0024, 0.0024, HX, -0.0125), (HY - 0.0981, 0.0024, 0.0024, HX, -0.0125)], DARK, sides=8)
magazine_hanging(BLUED, DARK, -0.0060, 0.0512, HY - 0.0640, HY - 0.0520, lean=0.0026)
tube([(HY + 0.0240, 0.0040, 0.0050, HX, -0.0125), (HY + 0.0500, 0.0046, 0.0068, HX, -0.0105),
      (HY + 0.0750, 0.0050, 0.0088, HX, -0.0085)], BLUED, sides=8, cap=(False, False))       # stock
plain_box(HX - 0.0056, HX + 0.0056, HY + 0.0750, HY + 0.0778, -0.0176, 0.0014, DARK)
plain_box(HX - 0.0016, HX + 0.0016, HY - 0.0100, HY - 0.0020, -0.0218, -0.0190, METAL)         # cocking knob
sights(DARK, HY + 0.0100, HY - 0.0950, -0.0190, -0.0183)
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponSilencedSmg",
       os.path.join(out_dir, "wpn_9.glb"))

# ---- wpn_10: dual pistol (icon 95: the machine pistol with a magazine ahead of the trigger guard) ----------------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"])
BLUED, METAL, DARK, GRIP = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"]
weapon_frame(BLUED, METAL, GRIP, -0.0015, 0.0092, HY - 0.0198, HY - 0.0060, HY - 0.0130, trigger_len=0.0062)
slab(HX - 0.0043, HX + 0.0043, HY - 0.0300, HY + 0.0100, -0.0095, -0.0015, BLUED, 0.0007)   # frame
slab(HX - 0.0041, HX + 0.0041, HY - 0.0450, HY + 0.0120, -0.0202, -0.0090, BLUED, 0.0010)   # slide
slab(HX - 0.0038, HX + 0.0038, HY - 0.0520, HY - 0.0450, -0.0194, -0.0104, DARK, 0.0005)    # compensator
tube([(HY - 0.0516, 0.0019, 0.0019, HX, -0.0141), (HY - 0.0560, 0.0019, 0.0019, HX, -0.0141)], METAL, sides=8)
tube([(HY - 0.0564, 0.0012, 0.0012, HX, -0.0141), (HY - 0.0561, 0.0012, 0.0012, HX, -0.0141)], DARK, sides=8)
magazine_hanging(BLUED, DARK, -0.0060, 0.0470, HY - 0.0640, HY - 0.0520, lean=0.0032, base=0.0030)
sights(DARK, HY + 0.0050, HY - 0.0420, -0.0202)
wedge(HY + 0.0115, HY + 0.0178, (HX - 0.0016, HX + 0.0016, -0.0176, -0.0120),
      (HX - 0.0012, HX + 0.0012, -0.0168, -0.0128), BLUED)                                  # hammer
wedge(HY + 0.0100, HY + 0.0190, (HX - 0.0040, HX + 0.0040, -0.0112, -0.0070),
      (HX - 0.0024, HX + 0.0024, -0.0102, -0.0078), BLUED)                                  # beavertail
plain_box(HX + 0.0004, HX + 0.0036, HY - 0.0330, HY - 0.0250, -0.0206, -0.0199, DARK)         # ejection port
plain_box(HX + 0.0040, HX + 0.0052, HY - 0.0130, HY - 0.0040, -0.0080, -0.0046, METAL)         # slide stop
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponDualPistol",
       os.path.join(out_dir, "wpn_10.glb"))

print("@@SUMMARY@@" + json.dumps({
    "budget": BUDGET, "total_tris": sum(t[1] for t in TOTALS), "max_tris": max(t[1] for t in TOTALS),
    "weapons": [{"file": f, "tris": t, "verts": v, "materials": m, "used": u} for f, t, v, m, u in TOTALS]}))
