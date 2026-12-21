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


def profile_x(profile, material, half_x=0.0045, chamfer=0.0012, inset=0.0012, panel=None, panel_scale=0.80,
              panel_out=0.00035, x=HX, smooth=False):
    """A solid whose side silhouette is `profile` — a convex polygon of (y, z) points in order, read off the game's
    icon — extruded across x: a grip or the wrist of a stock. The two long edges are bevelled (the outer two rings
    are pulled `inset` towards the outline's centre and sit `chamfer` inside the full outline), and `panel` (a
    material) lays the grip's plate on both flanks, a hair proud of the bevelled face so it catches the light."""
    n = len(profile)
    cy = sum(q[0] for q in profile) / n
    cz = sum(q[1] for q in profile) / n
    turn = 0
    for i in range(n):
        y0, z0 = profile[i]
        y1, z1 = profile[(i + 1) % n]
        y2, z2 = profile[(i + 2) % n]
        cross = (y1 - y0) * (z2 - z1) - (z1 - z0) * (y2 - y1)
        if abs(cross) > 1e-12:
            s = 1 if cross > 0 else -1
            if turn and s != turn:
                raise ValueError("profile_x: the outline is not convex")
            turn = s

    def ring(xk, shrink):
        out = []
        for (y, z) in profile:
            dy, dz = y - cy, z - cz
            length = math.hypot(dy, dz) or 1.0
            k = max(0.25, (length - shrink) / length)
            out.append(bm.verts.new(to_blender((xk, cy + dy * k, cz + dz * k))))
        return out

    rings = [ring(x - half_x, inset), ring(x - half_x + chamfer, 0.0), ring(x + half_x - chamfer, 0.0),
             ring(x + half_x, inset)]
    centre = to_blender((x, cy, cz))

    def face(verts, mat):
        f = bm.faces.new(verts)
        f.material_index = mat
        f.smooth = smooth
        f.normal_update()
        mid = Vector((0.0, 0.0, 0.0))
        for v in verts:
            mid += v.co
        mid /= len(verts)
        if f.normal.dot(mid - centre) < 0.0:
            f.normal_flip()
        return f

    for k in range(len(rings) - 1):
        a, b = rings[k], rings[k + 1]
        for i in range(n):
            j = (i + 1) % n
            face([a[i], a[j], b[j], b[i]], material)
    face(list(reversed(rings[0])), material)
    face(list(rings[-1]), material)
    if panel is not None:
        for sx in (-1.0, 1.0):
            plate = [bm.verts.new(to_blender((x + sx * (half_x + panel_out), cy + (q[0] - cy) * panel_scale,
                                              cz + (q[1] - cz) * panel_scale))) for q in profile]
            face(plate, panel)


def trigger_guard(material, y_front, y_back, z_top, z_bottom, half_x=0.0025, thick=0.0020):
    """The trigger guard: a strap in front of the trigger at `y_front` and the bow under it running back to the
    grip at `y_back`, from the frame's underside `z_top` down to `z_bottom`. Two plain boxes."""
    plain_box(HX - half_x, HX + half_x, y_front, y_front + thick, z_top, z_bottom, material)
    plain_box(HX - half_x, HX + half_x, y_front, y_back, z_bottom - thick, z_bottom, material)


def trigger(material, y, z_top, length=0.0060, half_x=0.0014):
    plain_box(HX - half_x, HX + half_x, y - 0.0017, y + 0.0017, z_top, z_top + length, material)


def weapon_frame(guard_material, trigger_material, grip_material, z_top, z_bottom, y_guard, y_back, y_trigger,
                 half_x=0.0025, trigger_len=0.0060, grip_profile=None, grip_panel=None, grip_thick=0.0046):
    """The grip in the fist, the trigger guard and the trigger: every gun has them in the same order at the same
    place, and the seven weapons that call this keep them identical. `grip_profile` is the grip's side silhouette
    (a convex polygon of (y, z) points read off the game's icon): a bevelled `profile_x` solid, `grip_panel` on its
    flanks, its front strap meeting the guard's bow at `y_back` and its top running up into the frame."""
    assert grip_profile is not None, "weapon_frame: the grip needs its icon outline (grip_profile)"
    profile_x(grip_profile, grip_material, half_x=grip_thick, panel=grip_panel)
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


def flank(x_hi, x_lo, y0, y1, z0, z1, material):
    """The same detail on both flanks of a gun: the game looks down on a walking body from every side, so a slide
    stop or an ejection port on one flank only is half the time a blank plate (a port sits on the top instead:
    `plain_box` across the slide)."""
    plain_box(HX + x_lo, HX + x_hi, y0, y1, z0, z1, material)
    plain_box(HX - x_hi, HX - x_lo, y0, y1, z0, z1, material)


def bore(y, z, r, material, sides=8, x=None, depth=0.0006):
    """The dark mouth of the barrel on a squared or flat muzzle: a disc a hair in front of the face it sits in, so
    the front of the slide or the tube reads as an opening rather than a flat plate."""
    x = HX if x is None else x
    tube([(y + depth, r, r, x, z), (y, r, r, x, z)], material, sides=sides, cap=(False, True))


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


# ---- wpn_0: pistol (icon 085: a squared automatic; every dimension is the icon's pixel row/column at 1.51 mm/px) ----
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"])
BLUED, METAL, DARK, GRIP = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"]
# The grip's side silhouette read off the icon: it leans back, the backstrap swells at z 0.008 and the butt rounds
# off 19 mm below the frame. The fist (z -0.008..0.008) closes round its upper third, the rest shows below it.
GRIP0 = [(HY - 0.0142, -0.0034), (HY + 0.0030, -0.0034), (HY + 0.0076, 0.0080), (HY + 0.0064, 0.0160),
         (HY - 0.0030, 0.0188), (HY - 0.0106, 0.0104), (HY - 0.0132, 0.0020)]
trigger_guard(BLUED, HY - 0.0229, HY - 0.0125, -0.0032, 0.0028, half_x=0.0024, thick=0.0018)
trigger(METAL, HY - 0.0168, -0.0032, length=0.0042, half_x=0.0013)
profile_x(GRIP0, GRIP, half_x=0.0046, panel=DARK)
# the frame: a short dust cover under the rear half of the slide (the icon's step under the barrel)
slab(HX - 0.0042, HX + 0.0042, HY - 0.0290, HY + 0.0110, -0.0092, -0.0032, BLUED, 0.0007)
# the slide: the full length of the gun, square at the muzzle, 15.1 mm tall
slab(HX - 0.0041, HX + 0.0041, HY - 0.0501, HY + 0.0089, -0.0240, -0.0089, BLUED, 0.0008)
# the rear of the slide stands 1.5 mm higher (the icon's step one row above the slide, from x = 14 back)
plain_box(HX - 0.0037, HX + 0.0037, HY - 0.0290, HY + 0.0082, -0.0255, -0.0239, BLUED)
bore(HY - 0.0501, -0.0165, 0.0021, DARK)
sights(DARK, HY + 0.0000, HY - 0.0460, -0.0255, -0.0240, rear_half=0.0030, rear_len=0.0034)
wedge(HY + 0.0089, HY + 0.0142, (HX - 0.0016, HX + 0.0016, -0.0232, -0.0178),
      (HX - 0.0012, HX + 0.0012, -0.0218, -0.0186), BLUED)                       # the hammer spur
wedge(HY + 0.0060, HY + 0.0172, (HX - 0.0036, HX + 0.0036, -0.0096, -0.0050),
      (HX - 0.0022, HX + 0.0022, -0.0086, -0.0058), BLUED)                       # the beavertail
plain_box(HX - 0.0026, HX + 0.0026, HY - 0.0270, HY - 0.0180, -0.0244, -0.0236, DARK)   # ejection port
for k in range(3):  # the serrations behind the port
    plain_box(HX - 0.0042, HX + 0.0042, HY - 0.0100 + k * 0.0028, HY - 0.0092 + k * 0.0028, -0.0242, -0.0236, DARK)
flank(0.0048, 0.0041, HY - 0.0244, HY - 0.0093, -0.0186, -0.0160, METAL)                 # slide stop
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponPistol", os.path.join(out_dir, "wpn_0.glb"))

# ---- wpn_1: smg (icon 086: a tall square receiver, a long forward magazine, a short barrel; 2.69 mm/px) -----------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"])
BLUED, METAL, DARK, GRIP = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"]
# the grip: a long straight handle under the receiver, 33 mm of it below the frame, leaning back to its butt
GRIP1 = [(HY - 0.0220, -0.0060), (HY + 0.0060, -0.0060), (HY + 0.0150, 0.0120), (HY + 0.0170, 0.0240),
         (HY + 0.0100, 0.0360), (HY - 0.0030, 0.0390), (HY - 0.0104, 0.0240), (HY - 0.0170, 0.0080)]
weapon_frame(BLUED, METAL, GRIP, -0.0060, 0.0120, HY - 0.0419, HY - 0.0160, HY - 0.0350, trigger_len=0.0065,
             grip_profile=GRIP1, grip_panel=DARK, grip_thick=0.0044)
# the receiver: 21.6 mm tall from the muzzle step back to the rear
slab(HX - 0.0050, HX + 0.0050, HY - 0.0745, HY + 0.0161, -0.0276, -0.0060, BLUED, 0.0010)
# the raised rear top (the icon's hump): 10.8 mm over the rear two thirds
slab(HX - 0.0044, HX + 0.0044, HY - 0.0809, HY + 0.0161, -0.0384, -0.0276, BLUED, 0.0008)
plain_box(HX - 0.0030, HX + 0.0030, HY - 0.0057, HY + 0.0024, -0.0411, -0.0384, DARK)      # rear sight
flank(0.0058, 0.0044, HY - 0.0290, HY - 0.0180, -0.0360, -0.0320, METAL)                   # cocking knob
# the barrel: a 13.4 mm tube out of the receiver's front, 39 mm of it showing
tube([(HY - 0.0700, 0.0067, 0.0067, HX, -0.0222), (HY - 0.1132, 0.0067, 0.0067, HX, -0.0222)], BLUED, sides=10)
tube([(HY - 0.1070, 0.0070, 0.0070, HX, -0.0222), (HY - 0.1100, 0.0070, 0.0070, HX, -0.0222)], METAL, sides=10,
     cap=(False, False))
bore(HY - 0.1132, -0.0222, 0.0032, DARK)
# the magazine: the icon's long straight box in front of the trigger, and the mag well it leaves
magazine_hanging(BLUED, DARK, -0.0060, 0.0660, HY - 0.0674, HY - 0.0486, lean=0.0020, half_x=0.0036, base=0.0032)
slab(HX - 0.0050, HX + 0.0050, HY - 0.0755, HY - 0.0432, -0.0060, 0.0120, BLUED, 0.0008)
flank(0.0054, 0.0050, HY - 0.0300, HY - 0.0140, -0.0262, -0.0222, DARK)                    # ejection port
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponSmg", os.path.join(out_dir, "wpn_1.glb"))

# ---- wpn_2: rocket launcher (icon 087: a fat tube, a big scope over the middle, a long fore grip; 2.82 mm/px) -----
M = start(["wpn_tank", "wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"])
TANK, BLUED, METAL, DARK, GRIP = M["wpn_tank"], M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"]
TUBE_Z = -0.0270
R = 0.0168
tube([(HY - 0.1215, R, R, HX, TUBE_Z), (HY + 0.1295, R, R, HX, TUBE_Z)], TANK, sides=12, cap=(True, True))
bore(HY - 0.1215, TUBE_Z, R * 0.78, DARK, sides=12)
for y in (HY - 0.1120, HY + 0.1200):  # the reinforcing rims at both ends
    tube([(y + 0.0040, R + 0.0012, R + 0.0012, HX, TUBE_Z), (y - 0.0040, R + 0.0012, R + 0.0012, HX, TUBE_Z)],
         BLUED, sides=12, cap=(False, False))
# the scope: 23 mm across, 82 mm long, on top of the tube with a hooded lens at each end
SCOPE_Z = TUBE_Z - R - 0.0113
tube([(HY - 0.0566, 0.0113, 0.0113, HX, SCOPE_Z), (HY + 0.0252, 0.0113, 0.0113, HX, SCOPE_Z)], DARK, sides=8)
tube([(HY - 0.0566, 0.0128, 0.0128, HX, SCOPE_Z), (HY - 0.0470, 0.0128, 0.0128, HX, SCOPE_Z)], METAL, sides=8,
     cap=(True, False))
tube([(HY + 0.0180, 0.0128, 0.0128, HX, SCOPE_Z), (HY + 0.0252, 0.0128, 0.0128, HX, SCOPE_Z)], METAL, sides=8)
for y in (HY - 0.0320, HY - 0.0080):
    plain_box(HX - 0.0045, HX + 0.0045, y, y + 0.0090, SCOPE_Z, TUBE_Z - R + 0.0008, BLUED)  # the two mounts
# the housing under the tube, its trigger guard, and the two hands
slab(HX - 0.0052, HX + 0.0052, HY - 0.0763, HY + 0.0055, -0.0104, 0.0078, BLUED, 0.0010)
trigger_guard(BLUED, HY - 0.0411, HY - 0.0180, 0.0078, 0.0128, half_x=0.0024, thick=0.0018)
trigger(METAL, HY - 0.0320, 0.0078, length=0.0042)
# the rear grip: the icon's slanted handle 36 mm down from the housing, the fist round its top
GRIP2 = [(HY - 0.0220, 0.0000), (HY + 0.0060, 0.0000), (HY + 0.0150, 0.0160), (HY + 0.0145, 0.0300),
         (HY + 0.0060, 0.0400), (HY - 0.0050, 0.0372), (HY - 0.0140, 0.0200)]
profile_x(GRIP2, GRIP, half_x=0.0046, panel=DARK)
# the fore grip: the icon's long vertical handle, the left palm on its top (SUPPORT)
plain_box(HX - 0.0050, HX + 0.0050, HY - 0.0679, HY - 0.0481, -0.0080, 0.0600, GRIP)
plain_box(HX - 0.0054, HX + 0.0054, HY - 0.0683, HY - 0.0477, 0.0562, 0.0600, DARK)
finish(bm, ["wpn_tank", "wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponRocket",
       os.path.join(out_dir, "wpn_2.glb"))

# ---- wpn_3: shocker (icon 088: a boxy body with a ribbed live emitter narrowing to the front; 1.84 mm/px) ---------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip", "wpn_coil"])
BLUED, METAL, DARK, GRIP, COIL = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"], M["wpn_coil"]
# the grip: 24 mm below the body, leaning back to the butt as the icon's does
GRIP3 = [(HY - 0.0210, -0.0054), (HY + 0.0050, -0.0054), (HY + 0.0120, 0.0080), (HY + 0.0120, 0.0190),
         (HY + 0.0050, 0.0258), (HY + 0.0000, 0.0240), (HY - 0.0120, 0.0080)]
weapon_frame(BLUED, METAL, GRIP, -0.0054, 0.0060, HY - 0.0230, HY - 0.0080, HY - 0.0150, trigger_len=0.0060,
             grip_profile=GRIP3, grip_panel=DARK, grip_thick=0.0044)
slab(HX - 0.0046, HX + 0.0046, HY - 0.0479, HY + 0.0203, -0.0330, -0.0054, BLUED, 0.0009)   # body
# the emitter: the coil's ribbed cone, half the body's height, narrowing to a nub
tube([(HY - 0.0479, 0.0046, 0.0110, HX, -0.0155), (HY - 0.0505, 0.0038, 0.0098, HX, -0.0155),
      (HY - 0.0530, 0.0042, 0.0104, HX, -0.0155), (HY - 0.0555, 0.0032, 0.0086, HX, -0.0155),
      (HY - 0.0580, 0.0036, 0.0092, HX, -0.0155), (HY - 0.0605, 0.0026, 0.0074, HX, -0.0155),
      (HY - 0.0630, 0.0030, 0.0080, HX, -0.0155), (HY - 0.0655, 0.0020, 0.0060, HX, -0.0155),
      (HY - 0.0680, 0.0022, 0.0064, HX, -0.0155), (HY - 0.0705, 0.0014, 0.0044, HX, -0.0155),
      (HY - 0.0719, 0.0008, 0.0022, HX, -0.0155)], COIL, sides=10)
tube([(HY - 0.0719, 0.0008, 0.0022, HX, -0.0155), (HY - 0.0745, 0.0004, 0.0009, HX, -0.0155)], METAL, sides=6)
plain_box(HX - 0.0022, HX + 0.0022, HY - 0.0369, HY - 0.0314, -0.0354, -0.0330, DARK)        # front sight
for y in (HY - 0.0443, HY - 0.0369):  # the live bands the body shows behind the emitter
    plain_box(HX - 0.0049, HX + 0.0049, y, y + 0.0038, -0.0316, -0.0070, COIL)
plain_box(HX - 0.0026, HX + 0.0026, HY + 0.0000, HY + 0.0111, -0.0372, -0.0330, METAL)      # the top knob
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip", "wpn_coil"], "WeaponShocker",
       os.path.join(out_dir, "wpn_3.glb"))

# ---- wpn_4: molotov bottle (icon 089: a wide green bottle, a short neck, a leaning flame; 2.26 mm/px) ------------
M = start(["wpn_bottle", "wpn_rag", "wpn_dark", "wpn_flame"])
GLASS, RAG, DARK, FLAME = M["wpn_bottle"], M["wpn_rag"], M["wpn_dark"], M["wpn_flame"]
tube([(HY - 0.0300, 0.0136, 0.0136), (HY + 0.0200, 0.0136, 0.0136), (HY + 0.0240, 0.0104, 0.0104),
      (HY + 0.0268, 0.0068, 0.0068), (HY + 0.0404, 0.0068, 0.0068), (HY + 0.0420, 0.0082, 0.0082),
      (HY + 0.0436, 0.0068, 0.0068)], GLASS, sides=10, cap=(True, True))
tube([(HY - 0.0120, 0.0139, 0.0139), (HY + 0.0020, 0.0139, 0.0139)], DARK, sides=10, cap=(False, False))  # label
tube([(HY + 0.0436, 0.0068, 0.0068), (HY + 0.0464, 0.0078, 0.0078), (HY + 0.0490, 0.0060, 0.0060)], RAG, sides=8)
# the flame: three tongues leaning to one side as the icon's does, so it is not a straight spike
for tx, tz, length in ((0.0054, 0.0008, 0.0220), (0.0026, 0.0018, 0.0186), (0.0040, -0.0024, 0.0158)):
    tube([(HY + 0.0470, 0.0052, 0.0052, HX, 0.0), (HY + 0.0470 + length * 0.55, 0.0034, 0.0034, HX + tx * 0.45, tz * 0.6),
          (HY + 0.0470 + length, 0.0007, 0.0007, HX + tx, tz)], FLAME, sides=6)
finish(bm, ["wpn_bottle", "wpn_rag", "wpn_dark", "wpn_flame"], "WeaponMolotov", os.path.join(out_dir, "wpn_4.glb"))

# ---- wpn_5: grenade (icon 090: the ribbed body with a wide cap, the spoon and the pin ring; 2.0 mm/px) ------------
M = start(["wpn_grenade", "wpn_blued", "wpn_metal", "wpn_dark"])
BODY, BLUED, METAL, DARK = M["wpn_grenade"], M["wpn_blued"], M["wpn_metal"], M["wpn_dark"]
# The body is 25 mm across — wider than the mitten of the ped's fist — and sits forward of the palm, so the
# pineapple shows round the fingers and out past the knuckles instead of disappearing inside the hand.
tube([(HY - 0.0260, 0.0052, 0.0052), (HY - 0.0246, 0.0100, 0.0100), (HY - 0.0222, 0.0118, 0.0118),
      (HY - 0.0204, 0.0108, 0.0108), (HY - 0.0162, 0.0122, 0.0122), (HY - 0.0144, 0.0108, 0.0108),
      (HY - 0.0102, 0.0122, 0.0122), (HY - 0.0084, 0.0108, 0.0108), (HY - 0.0042, 0.0120, 0.0120),
      (HY - 0.0024, 0.0106, 0.0106), (HY + 0.0010, 0.0088, 0.0088)], BODY, sides=10, cap=(True, True))
# the cap: a wide flat collar with the fuse stem on it
tube([(HY + 0.0010, 0.0086, 0.0086), (HY + 0.0022, 0.0092, 0.0092), (HY + 0.0052, 0.0092, 0.0092),
      (HY + 0.0060, 0.0052, 0.0052)], BLUED, sides=10, cap=(False, False))
tube([(HY + 0.0034, 0.0040, 0.0040), (HY + 0.0080, 0.0032, 0.0032)], METAL, sides=10, cap=(False, True))
flank(0.0036, 0.0024, HY + 0.0058, HY + 0.0084, -0.0026, 0.0026, METAL)                      # the hinge block
wedge(HY + 0.0010, HY + 0.0076, (HX - 0.0018, HX + 0.0018, -0.0046, -0.0028),
      (HX - 0.0014, HX + 0.0014, -0.0028, -0.0014), METAL)                                  # the spoon
for z0, z1 in ((0.0008, 0.0016), (-0.0044, -0.0036)):  # the pin ring: four bars forming the loop beside the fuse
    plain_box(HX - 0.0046, HX - 0.0038, HY + 0.0034, HY + 0.0084, z0, z1, DARK)
for y in (HY + 0.0034, HY + 0.0076):
    plain_box(HX - 0.0046, HX - 0.0038, y, y + 0.0008, -0.0044, 0.0016, DARK)
finish(bm, ["wpn_grenade", "wpn_blued", "wpn_metal", "wpn_dark"], "WeaponGrenade", os.path.join(out_dir, "wpn_5.glb"))

# ---- wpn_6: shotgun (icon 091: barrel and magazine tube, a ribbed pump, the stock dropping; 2.39 mm/px) -----------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_wood", "wpn_brass"])
BLUED, METAL, DARK, WOOD, BRASS = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_wood"], M["wpn_brass"]
# the wrist of the stock and the butt: the icon's wood dropping from the receiver's rear underside, the fist round
# its front; the butt plate closes it off behind
WRIST6 = [(HY - 0.0150, 0.0016), (HY + 0.0280, 0.0016), (HY + 0.0370, 0.0120), (HY + 0.0440, 0.0260),
          (HY + 0.0440, 0.0362), (HY + 0.0320, 0.0390), (HY + 0.0124, 0.0288), (HY - 0.0050, 0.0120)]
weapon_frame(BLUED, METAL, WOOD, 0.0016, 0.0095, HY - 0.0274, HY - 0.0070, HY - 0.0177, trigger_len=0.0062,
             grip_profile=WRIST6, grip_thick=0.0052)
slab(HX - 0.0048, HX + 0.0048, HY - 0.0583, HY + 0.0300, -0.0330, 0.0016, BLUED, 0.0010)    # receiver
tube([(HY - 0.0250, 0.0072, 0.0072, HX, -0.0186), (HY - 0.1324, 0.0072, 0.0072, HX, -0.0186)], BLUED, sides=8)
bore(HY - 0.1324, -0.0186, 0.0040, DARK)
tube([(HY - 0.0250, 0.0065, 0.0065, HX, -0.0049), (HY - 0.1280, 0.0065, 0.0065, HX, -0.0049)], BLUED, sides=8)
tube([(HY - 0.1280, 0.0069, 0.0069, HX, -0.0049), (HY - 0.1300, 0.0069, 0.0069, HX, -0.0049)], BRASS, sides=8)
# the pump fore-end at the support point: three ribs
tube([(HY - 0.0274, 0.0074, 0.0074, HX, -0.0049), (HY - 0.0330, 0.0090, 0.0090, HX, -0.0049),
      (HY - 0.0430, 0.0080, 0.0080, HX, -0.0049), (HY - 0.0520, 0.0090, 0.0090, HX, -0.0049),
      (HY - 0.0620, 0.0080, 0.0080, HX, -0.0049), (HY - 0.0679, 0.0074, 0.0074, HX, -0.0049)], WOOD, sides=8,
     cap=(True, True))
slab(HX - 0.0060, HX + 0.0060, HY + 0.0443, HY + 0.0470, 0.0200, 0.0362, DARK, 0.0008)    # the butt plate
plain_box(HX - 0.0012, HX + 0.0012, HY - 0.1204, HY - 0.1132, -0.0290, -0.0258, BRASS)      # front bead
plain_box(HX - 0.0022, HX + 0.0022, HY - 0.0100, HY + 0.0020, -0.0340, -0.0330, DARK)       # loading port
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_wood", "wpn_brass"], "WeaponShotgun",
       os.path.join(out_dir, "wpn_6.glb"))

# ---- wpn_7: electro baton (icon 092: a thick ribbed handle, a collar, the live coil and the tip; 1.63 mm/px) ------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_coil", "wpn_brass"])
BLUED, METAL, DARK, COIL, BRASS = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_coil"], M["wpn_brass"]
tube([(HY + 0.0335, 0.0074, 0.0074), (HY + 0.0355, 0.0078, 0.0078), (HY + 0.0372, 0.0070, 0.0070)], BRASS,
     sides=10)                                                                                 # the pommel
tube([(HY + 0.0335, 0.0074, 0.0074), (HY + 0.0100, 0.0074, 0.0074), (HY - 0.0200, 0.0072, 0.0072),
      (HY - 0.0335, 0.0068, 0.0068)], DARK, sides=10, cap=(False, False))                     # the handle
tube([(HY - 0.0335, 0.0090, 0.0090), (HY - 0.0360, 0.0088, 0.0088), (HY - 0.0374, 0.0060, 0.0060)], METAL,
     sides=10, cap=(True, True))                                                               # the collar
tube([(HY - 0.0374, 0.0048, 0.0048), (HY - 0.0720, 0.0046, 0.0046), (HY - 0.0760, 0.0038, 0.0038),
      (HY - 0.0809, 0.0016, 0.0016)], BLUED, sides=8)                                          # the shaft and tip
coil(HY - 0.0390, HY - 0.0680, 0.0048, 0.0088, COIL, bumps=4, sides=8)                        # the live coil
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_coil", "wpn_brass"], "WeaponBaton",
       os.path.join(out_dir, "wpn_7.glb"))

# ---- wpn_8: flamethrower (icon 093: a long boxy body, the rear tank on top, the belly tank, the hose; 1.74 mm/px) -
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_tank", "wpn_flame", "wpn_hose", "wpn_grip"])
BLUED, METAL, DARK, TANK, FLAME, HOSE, GRIP = (M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_tank"],
                                               M["wpn_flame"], M["wpn_hose"], M["wpn_grip"])
# the grip: the icon's short handle under the guard, 19 mm from the body's underside
GRIP8 = [(HY - 0.0160, -0.0040), (HY + 0.0080, -0.0040), (HY + 0.0120, 0.0030), (HY + 0.0110, 0.0110),
         (HY + 0.0020, 0.0150), (HY - 0.0060, 0.0130), (HY - 0.0130, 0.0040)]
weapon_frame(BLUED, METAL, GRIP, -0.0171, 0.0060, HY - 0.0210, HY - 0.0080, HY - 0.0130, trigger_len=0.0062,
             grip_profile=GRIP8, grip_panel=DARK, grip_thick=0.0044)
slab(HX - 0.0052, HX + 0.0052, HY - 0.0975, HY + 0.0244, -0.0380, -0.0171, BLUED, 0.0010)   # the body
slab(HX - 0.0048, HX + 0.0048, HY - 0.0400, HY + 0.0158, -0.0450, -0.0380, TANK, 0.0008)    # the rear tank on top
plain_box(HX - 0.0018, HX + 0.0018, HY - 0.0041, HY + 0.0085, -0.0472, -0.0450, METAL)       # its valve
tube([(HY - 0.0888, 0.0052, 0.0052, HX, -0.0119), (HY - 0.0180, 0.0052, 0.0052, HX, -0.0119)], TANK, sides=10,
     cap=(True, True))                                                                       # the belly tank
tube([(HY - 0.0975, 0.0066, 0.0066, HX, -0.0275), (HY - 0.0992, 0.0068, 0.0068, HX, -0.0275),
      (HY - 0.1012, 0.0054, 0.0054, HX, -0.0275)], METAL, sides=10)                          # the nozzle
bore(HY - 0.1012, -0.0275, 0.0040, DARK)
tube([(HY - 0.0900, 0.0016, 0.0016, HX, -0.0186), (HY - 0.0970, 0.0018, 0.0018, HX, -0.0196),
      (HY - 0.1030, 0.0005, 0.0005, HX, -0.0204)], FLAME, sides=6)                          # the pilot flame
# the hose: from the tank on top, round the right flank, down to the belly's front
for sx in (-1.0, 1.0):
    tube([(HY + 0.0120, 0.0022, 0.0022, HX + sx * 0.0056, -0.0390),
          (HY + 0.0020, 0.0022, 0.0022, HX + sx * 0.0074, -0.0300),
          (HY - 0.0220, 0.0022, 0.0022, HX + sx * 0.0076, -0.0170),
          (HY - 0.0480, 0.0022, 0.0022, HX + sx * 0.0070, -0.0100),
          (HY - 0.0720, 0.0022, 0.0022, HX + sx * 0.0054, -0.0086)], HOSE, sides=6)
plain_box(HX - 0.0034, HX + 0.0034, HY - 0.0592, HY - 0.0365, -0.0070, 0.0120, GRIP)         # the fore grip
plain_box(HX - 0.0038, HX + 0.0038, HY - 0.0596, HY - 0.0361, 0.0105, 0.0120, DARK)
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_tank", "wpn_flame", "wpn_hose", "wpn_grip"],
       "WeaponFlamethrower", os.path.join(out_dir, "wpn_8.glb"))

# ---- wpn_9: silenced smg (icon 094: the smg's receiver with a fat can on its muzzle; 2.75 mm/px) -----------------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"])
BLUED, METAL, DARK, GRIP = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"]
# the grip: the smg's long handle behind the magazine (33 mm below the receiver), leaning back
GRIP9 = [(HY - 0.0220, -0.0060), (HY + 0.0080, -0.0060), (HY + 0.0170, 0.0120), (HY + 0.0190, 0.0240),
         (HY + 0.0120, 0.0360), (HY - 0.0010, 0.0392), (HY - 0.0100, 0.0240), (HY - 0.0169, 0.0080)]
weapon_frame(BLUED, METAL, GRIP, -0.0060, 0.0120, HY - 0.0450, HY - 0.0155, HY - 0.0375, trigger_len=0.0065,
             grip_profile=GRIP9, grip_panel=DARK, grip_thick=0.0044)
slab(HX - 0.0048, HX + 0.0048, HY - 0.0938, HY + 0.0273, -0.0308, -0.0060, BLUED, 0.0010)   # receiver
slab(HX - 0.0044, HX + 0.0044, HY - 0.0745, HY + 0.0273, -0.0418, -0.0308, BLUED, 0.0008)   # the raised rear top
plain_box(HX - 0.0030, HX + 0.0030, HY + 0.0025, HY + 0.0108, -0.0445, -0.0418, DARK)       # rear sight
flank(0.0058, 0.0044, HY - 0.0260, HY - 0.0150, -0.0395, -0.0355, METAL)                    # cocking knob
# the suppressor: one fat can with a flared rear and a narrowed mouth
tube([(HY - 0.0900, 0.0110, 0.0110, HX, -0.0198), (HY - 0.0960, 0.0114, 0.0114, HX, -0.0198),
      (HY - 0.1440, 0.0114, 0.0114, HX, -0.0198), (HY - 0.1462, 0.0110, 0.0110, HX, -0.0198),
      (HY - 0.1488, 0.0100, 0.0100, HX, -0.0198)], BLUED, sides=12)
bore(HY - 0.1488, -0.0198, 0.0060, DARK, sides=10)
magazine_hanging(BLUED, DARK, -0.0060, 0.0620, HY - 0.0690, HY - 0.0470, lean=0.0022, half_x=0.0038, base=0.0032)
slab(HX - 0.0050, HX + 0.0050, HY - 0.0760, HY - 0.0440, -0.0060, 0.0120, BLUED, 0.0008)
flank(0.0052, 0.0048, HY - 0.0350, HY - 0.0180, -0.0292, -0.0252, DARK)                     # ejection port
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponSilencedSmg",
       os.path.join(out_dir, "wpn_9.glb"))

# ---- wpn_10: dual pistol (icon 095: the paired long-slide automatics — one model, a pistol in each hand) ---------
M = start(["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"])
BLUED, METAL, DARK, GRIP = M["wpn_blued"], M["wpn_metal"], M["wpn_dark"], M["wpn_grip"]
# The icon is two pistols held crossed. The renderer puts this one model in both fists (weapon_type 10 draws it
# with the right hand's matrix and again mirrored with the left's, models3d_draw.cpp), so it is one of the pair:
# the long slide (38 px of the icon, 83 mm), the frame rail under it, the guard just ahead of the grip, the hammer,
# the beavertail and the slanted handle. There is no forward magazine — the block the earlier turns took for one
# is the second pistol's own frame.
GRIP10 = [(HY - 0.0210, -0.0062), (HY + 0.0070, -0.0062), (HY + 0.0160, 0.0140), (HY + 0.0170, 0.0280),
          (HY + 0.0090, 0.0400), (HY - 0.0040, 0.0424), (HY - 0.0130, 0.0260), (HY - 0.0180, 0.0080)]
weapon_frame(BLUED, METAL, GRIP, -0.0062, 0.0110, HY - 0.0300, HY - 0.0175, HY - 0.0240, trigger_len=0.0052,
             grip_profile=GRIP10, grip_panel=DARK, grip_thick=0.0044)
slab(HX - 0.0042, HX + 0.0042, HY - 0.0500, HY + 0.0246, -0.0062, -0.0024, BLUED, 0.0007)   # frame
slab(HX - 0.0046, HX + 0.0046, HY - 0.0605, HY + 0.0227, -0.0270, -0.0062, BLUED, 0.0009)   # long slide
slab(HX - 0.0038, HX + 0.0038, HY - 0.0300, HY + 0.0220, -0.0310, -0.0270, BLUED, 0.0006)   # top rib
bore(HY - 0.0605, -0.0166, 0.0024, DARK)
sights(DARK, HY + 0.0120, HY - 0.0560, -0.0310, -0.0270, rear_half=0.0032)
wedge(HY + 0.0227, HY + 0.0280, (HX - 0.0016, HX + 0.0016, -0.0232, -0.0178),
      (HX - 0.0012, HX + 0.0012, -0.0218, -0.0186), BLUED)                                  # the hammer spur
wedge(HY + 0.0200, HY + 0.0300, (HX - 0.0036, HX + 0.0036, -0.0096, -0.0050),
      (HX - 0.0022, HX + 0.0022, -0.0086, -0.0058), BLUED)                                  # the beavertail
plain_box(HX - 0.0028, HX + 0.0028, HY - 0.0330, HY - 0.0240, -0.0272, -0.0264, DARK)       # ejection port
flank(0.0052, 0.0046, HY - 0.0280, HY - 0.0140, -0.0210, -0.0182, METAL)                    # slide stop
finish(bm, ["wpn_blued", "wpn_metal", "wpn_dark", "wpn_grip"], "WeaponDualPistol",
       os.path.join(out_dir, "wpn_10.glb"))

print("@@SUMMARY@@" + json.dumps({
    "budget": BUDGET, "total_tris": sum(t[1] for t in TOTALS), "max_tris": max(t[1] for t in TOTALS),
    "weapons": [{"file": f, "tris": t, "verts": v, "materials": m, "used": u} for f, t, v, m, u in TOTALS]}))
