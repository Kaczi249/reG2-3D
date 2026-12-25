# Builds the pickup models the 3D view (TPP) shows where the game draws its code_obj1 pickup sprites:
#
#   blender -b --factory-startup --python-exit-code 1 --python tools/models/blender/build_pickup.py [-- out_dir]
#
#   obj_215.glb   car_bomb       (weapon_type 15)   the dynamite bundle with its timer
#   obj_216.glb   oil_stain      (weapon_type 16)   the oil canister
#   obj_217.glb   car_mines      (weapon_type 17)   the anti-tank mine
#   obj_228..240  power_up_indices 0..12            the 13 powerup medals (Multiplier .. InstantGang)
#   obj_175       the briefcase (code_obj1 10..14)   the mission briefcase object (animated_2, five turning frames)
#   obj_266       secret_token_266 (code_obj1 9)     the GTA2 logo plaque (the collectible secret token)
#   obj_286..293  the kill frenzy / gang icons       the spinning skull coin and the seven gang badges
#
# obj_218.glb (car_smg, weapon_type 18) and the eleven weapon pickups obj_200..210 are exported by build_weapon.py
# from the very geometry of wpn_0..wpn_10 (the smg recoloured to the car-weapon brass). The object numbers are the
# game's object definition indexes (Source/ObjectDefinitions.cpp: CreateCodeObjectDefinitions), the same numbering
# the static props use (obj_0 phone, obj_2 bollard, ...), so the renderer finds them with FindObject(objectIdx).
#
# Space: x lateral, y up, z depth (front -z), origin centred in x/z with the lowest point at y = 0 (the game lifts
# it over the road and spins it about the vertical axis), in cells (64 px = 1 cell). The medals are 0.47 cells across
# (30 px of sprite art) and 0.10 thick, the weapons 0.28..0.61 cells (the code_obj1 sprite's own longest side, with a
# little compression between the grenade and the launcher).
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
os.makedirs(OUT, exist_ok=True)

BASE_COLOUR = {
    # powerup medals (saturated, half-metallic: the sprite art's palette)
    "pwr_gold": (0.780, 0.520, 0.080), "pwr_gold_dark": (0.520, 0.320, 0.050),
    "pwr_orange": (0.720, 0.360, 0.080), "pwr_orange_dark": (0.400, 0.200, 0.050),
    "pwr_orange_light": (0.900, 0.560, 0.200),
    "pwr_red": (0.700, 0.100, 0.080), "pwr_red_light": (0.950, 0.250, 0.200),
    "pwr_cyan": (0.080, 0.420, 0.550), "pwr_cyan_light": (0.550, 0.950, 1.000),
    "pwr_green": (0.140, 0.550, 0.100), "pwr_green_light": (0.420, 0.850, 0.220),
    "pwr_purple": (0.350, 0.100, 0.620), "pwr_lime": (0.450, 0.720, 0.080),
    "pwr_navy": (0.100, 0.140, 0.450), "pwr_blue_light": (0.550, 0.720, 1.000),
    "pwr_light": (0.920, 0.860, 0.620), "pwr_dark": (0.050, 0.050, 0.060),
    "pwr_steel": (0.360, 0.380, 0.420), "pwr_glow": (0.960, 0.550, 0.950),
    "pwr_glow_cyan": (0.600, 0.960, 1.000),
    # car-weapon pickups
    "pck_red": (0.620, 0.080, 0.060), "pck_dark": (0.045, 0.045, 0.050),
    "pck_steel": (0.360, 0.380, 0.420), "pck_light": (0.880, 0.840, 0.700),
    "pck_olive": (0.420, 0.360, 0.120), "pck_olive_light": (0.620, 0.540, 0.260),
    "pck_brass": (0.780, 0.620, 0.120), "pck_wire_red": (0.700, 0.120, 0.080),
    "pck_wire_green": (0.150, 0.500, 0.150),
    # the briefcase (object 175): the case's red leather, its lighter panel and brass latches (pck_brass / pck_dark)
    "pck_brief": (0.430, 0.110, 0.080), "pck_brief_light": (0.560, 0.175, 0.120),
    # the secret token, the kill frenzy coin and the seven gang badges (objects 266, 286..293): the icon colours
    # sampled from the code_obj1 sprites themselves
    "pck_ico_grey": (0.300, 0.290, 0.280), "pck_ico_grey_light": (0.620, 0.620, 0.620),
    "pck_ico_dark": (0.040, 0.040, 0.045), "pck_ico_red": (0.780, 0.110, 0.080),
    "pck_ico_red_light": (0.960, 0.320, 0.240), "pck_ico_blue": (0.290, 0.470, 0.740),
    "pck_ico_blue_pale": (0.700, 0.815, 0.930), "pck_ico_white": (0.940, 0.950, 0.950),
    "pck_ico_yellow": (0.950, 0.840, 0.100), "pck_ico_green": (0.540, 0.800, 0.210),
    "pck_ico_green_light": (0.985, 0.995, 0.640), "pck_ico_amber": (0.930, 0.620, 0.140),
    "pck_ico_amber_light": (1.000, 0.870, 0.320), "pck_ico_slate": (0.240, 0.270, 0.210),
    "pck_ico_cyan": (0.560, 0.920, 0.950),
}
ROUGHNESS = {"pwr_gold": 0.35, "pwr_steel": 0.38, "pck_steel": 0.38, "pck_brass": 0.30}
METALLIC = {"pwr_gold": 0.65, "pwr_gold_dark": 0.6, "pwr_orange": 0.45, "pwr_red": 0.4, "pwr_cyan": 0.45,
            "pwr_green": 0.45, "pwr_purple": 0.45, "pwr_lime": 0.45, "pwr_navy": 0.5, "pwr_steel": 0.6,
            "pck_steel": 0.6, "pck_brass": 0.7, "pck_olive": 0.3}

bm = None
TOTALS = []


def to_blender(p):
    return Vector((p[0], -p[2], p[1]))


def add_face(verts, material, outward, smooth=False):
    f = bm.faces.new(verts)
    f.material_index = material
    f.smooth = smooth
    f.normal_update()
    if f.normal.dot(to_blender(outward)) < 0.0:
        f.normal_flip()
    return f


def pts_dir(va, vb):
    """Outward direction of an x/y facet (the ring is counter-clockwise seen from +z). In Blender space x is the
    game's x and z is the game's y."""
    ax, ay = va.co.x, va.co.z
    bx, by = vb.co.x, vb.co.z
    dx, dy = bx - ax, by - ay
    l = math.hypot(dx, dy) or 1.0
    return dy / l, -dx / l


def box(x0, x1, y0, y1, z0, z1, material, smooth=False):
    if x0 > x1:
        x0, x1 = x1, x0
    if y0 > y1:
        y0, y1 = y1, y0
    if z0 > z1:
        z0, z1 = z1, z0
    c = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
         (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    v = [bm.verts.new(to_blender(p)) for p in c]
    for a, b, d, e, out in ((1, 2, 6, 5, (1, 0, 0)), (0, 4, 7, 3, (-1, 0, 0)), (3, 7, 6, 2, (0, 1, 0)),
                            (0, 1, 5, 4, (0, -1, 0)), (4, 5, 6, 7, (0, 0, 1)), (0, 3, 2, 1, (0, 0, -1))):
        add_face([v[a], v[b], v[d], v[e]], material, Vector(out), smooth)


def slab(x0, x1, y0, y1, z0, z1, material, chamfer=0.0, smooth=False):
    """An axis-aligned block with its four edges parallel to z cut (an octagon in the x/y plane): a canister."""
    if chamfer <= 1e-6:
        box(x0, x1, y0, y1, z0, z1, material, smooth)
        return
    cx, cy = (x0 + x1) * 0.5, (y0 + y1) * 0.5
    hx, hy = (x1 - x0) * 0.5, (y1 - y0) * 0.5
    r = min(chamfer, hx * 0.7, hy * 0.7)

    def ring(z):
        pts = [(cx - hx + r, y0), (cx + hx - r, y0), (cx + hx, y0 + r), (cx + hx, y1 - r),
               (cx + hx - r, y1), (cx - hx + r, y1), (cx - hx, y1 - r), (cx - hx, y0 + r)]
        return [bm.verts.new(to_blender((x, y, z))) for x, y in pts]
    a, b = ring(z0), ring(z1)
    for i in range(8):
        j = (i + 1) % 8
        px, py = pts_dir(a[i], a[j])
        add_face([a[i], a[j], b[j], b[i]], material, Vector((px, py, 0.0)), smooth)
    add_face(list(reversed(a)), material, Vector((0.0, 0.0, -1.0)), False)
    add_face(list(b), material, Vector((0.0, 0.0, 1.0)), False)


def bar(x0, y0, x1, y1, width, z0, z1, material, chamfer=0.0, smooth=False):
    """A block along the segment (x0,y0)-(x1,y1) in the x/y plane, `width` across and z0..z1 deep."""
    dx, dy = x1 - x0, y1 - y0
    l = math.hypot(dx, dy)
    if l < 1e-9:
        return
    ux, uy = dx / l, dy / l
    nx, ny = -uy, ux
    hw = width * 0.5
    if chamfer > 1e-6:
        c = min(chamfer, hw * 0.6, l * 0.3)
        loc = [(0.0, -hw + c), (0.0, hw - c), (c, hw), (l - c, hw), (l, hw - c), (l, -hw + c), (l - c, -hw),
               (c, -hw)]
        out = [(0.0, -1.0), (0.0, 1.0), (c, 1.0), (l - c, 1.0), (l, 1.0), (l, -1.0), (l - c, -1.0), (c, -1.0)]
    else:
        loc = [(0.0, -hw), (0.0, hw), (l, hw), (l, -hw)]
        out = [(0.0, -1.0), (0.0, 1.0), (0.0, 1.0), (0.0, -1.0)]
    n = len(loc)

    def ring(z):
        return [bm.verts.new(to_blender((x0 + ux * t + nx * s, y0 + uy * t + ny * s, z))) for t, s in loc]
    a, b = ring(z0), ring(z1)
    for i in range(n):
        j = (i + 1) % n
        tx, ty = out[i]
        ox = ux * tx + nx * ty
        oy = uy * tx + ny * ty
        add_face([a[i], a[j], b[j], b[i]], material, Vector((ox, oy, 0.0)), smooth)
    add_face(list(reversed(a)), material, Vector((0.0, 0.0, -1.0)), False)
    add_face(list(b), material, Vector((0.0, 0.0, 1.0)), False)


def prism_xy(poly, z0, z1, material, smooth=False):
    """A polygon of (x, y) points extruded from z0 to z1 (a silhouette plate: the shield, the bolt)."""
    pts = list(poly)
    area = 0.0
    for i in range(len(pts)):
        x0, y0 = pts[i]
        x1, y1 = pts[(i + 1) % len(pts)]
        area += x0 * y1 - x1 * y0
    if area < 0.0:
        pts.reverse()
    a = [bm.verts.new(to_blender((x, y, z0))) for x, y in pts]
    b = [bm.verts.new(to_blender((x, y, z1))) for x, y in pts]
    for i in range(len(pts)):
        j = (i + 1) % len(pts)
        ox, oy = pts_dir(a[i], a[j])
        add_face([a[i], a[j], b[j], b[i]], material, Vector((ox, oy, 0.0)), smooth)
    ca = add_face(list(reversed(a)), material, Vector((0.0, 0.0, -1.0)), False)
    cb = add_face(list(b), material, Vector((0.0, 0.0, 1.0)), False)
    bmesh.ops.triangulate(bm, faces=[ca, cb], quad_method='BEAUTY', ngon_method='EAR_CLIP')


def cyl(p0, p1, r, material, sides=8, smooth=True):
    """A capped cylinder between two points of any direction."""
    a = Vector(p0)
    b = Vector(p1)
    axis = b - a
    l = axis.length
    if l < 1e-9:
        return
    w = axis / l
    ref = Vector((0.0, 0.0, 1.0)) if abs(w.z) < 0.9 else Vector((1.0, 0.0, 0.0))
    u = w.cross(ref)
    u.normalize()
    v = w.cross(u)
    ring_a, ring_b = [], []
    for i in range(sides):
        ang = 2.0 * math.pi * i / sides
        off = u * (r * math.cos(ang)) + v * (r * math.sin(ang))
        ring_a.append(bm.verts.new(to_blender(tuple(a + off))))
        ring_b.append(bm.verts.new(to_blender(tuple(b + off))))
    for i in range(sides):
        j = (i + 1) % sides
        ang = 2.0 * math.pi * (i + 0.5) / sides
        out = u * math.cos(ang) + v * math.sin(ang)
        add_face([ring_a[i], ring_a[j], ring_b[j], ring_b[i]], material, Vector(tuple(out)), smooth)
    add_face(list(reversed(ring_a)), material, Vector(tuple(-w)), False)
    add_face(list(ring_b), material, Vector(tuple(w)), False)


def lathe(profile, material, sides=16, cx=0.0, cy=0.0, smooth=True):
    """A solid of revolution about the z axis (the coin, the mine, the capsule): `profile` is (r, z) from the back
    centre (r = 0) round the rim to the front centre."""
    def ring(r, z):
        if r <= 1e-7:
            return None
        return [bm.verts.new(to_blender((cx + r * math.cos(2.0 * math.pi * i / sides),
                                         cy + r * math.sin(2.0 * math.pi * i / sides), z))) for i in range(sides)]
    rings = [ring(r, z) for r, z in profile]
    back_pole = None
    front_pole = None
    for k in range(len(profile) - 1):
        ra, za = profile[k]
        rb, zb = profile[k + 1]
        a, b = rings[k], rings[k + 1]
        if a is None and b is None:
            continue
        if a is None:
            back_pole = bm.verts.new(to_blender((cx, cy, za)))
            for i in range(sides):
                j = (i + 1) % sides
                add_face([back_pole, b[j], b[i]], material, Vector((0.0, 0.0, -1.0 if za < zb else 1.0)), smooth)
            continue
        if b is None:
            front_pole = bm.verts.new(to_blender((cx, cy, zb)))
            for i in range(sides):
                j = (i + 1) % sides
                add_face([a[i], a[j], front_pole], material, Vector((0.0, 0.0, 1.0 if zb > za else -1.0)), smooth)
            continue
        dr = rb - ra
        dz = zb - za
        nl = math.hypot(dr, dz) or 1.0
        nr, nz = dz / nl, -dr / nl
        for i in range(sides):
            j = (i + 1) % sides
            ang = 2.0 * math.pi * (i + 0.5) / sides
            add_face([a[i], a[j], b[j], b[i]], material, Vector((math.cos(ang) * nr, math.sin(ang) * nr, nz)), smooth)


def sphere(cx, cy, cz, r, material, sides=8, rings=4):
    """A ball as stations along y (the heads and lobes of the emblems)."""
    loops = []
    for k in range(rings + 1):
        ang = math.pi * k / rings
        yy = cy - r * math.cos(ang)
        rr = max(r * math.sin(ang), 0.0005)
        loops.append([bm.verts.new(to_blender((cx + rr * math.cos(2.0 * math.pi * i / sides), yy,
                                              cz + rr * math.sin(2.0 * math.pi * i / sides))))
                      for i in range(sides)])
    for k in range(rings):
        a, b = loops[k], loops[k + 1]
        for i in range(sides):
            j = (i + 1) % sides
            am = 2.0 * math.pi * (i + 0.5) / sides
            add_face([a[i], a[j], b[j], b[i]], material, Vector((math.cos(am), 0.0, math.sin(am))), True)
    for loop, ny in ((loops[0], -1.0), (loops[-1], 1.0)):
        add_face(list(reversed(loop)) if ny < 0.0 else list(loop), material, Vector((0.0, ny, 0.0)), False)


def torus_xy(radius, wire, material, cx=0.0, cy=0.0, z=0.0, seg=12, sides=4):
    """A ring lying in the x/y plane (the medal's rim, the key's bow)."""
    loops = []
    for k in range(seg):
        a = 2.0 * math.pi * k / seg
        px, py = cx + radius * math.cos(a), cy + radius * math.sin(a)
        radial = Vector((math.cos(a), math.sin(a), 0.0))
        loop = []
        for i in range(sides):
            b = 2.0 * math.pi * i / sides
            p = Vector((px, py, z)) + radial * (wire * math.cos(b)) + Vector((0.0, 0.0, wire * math.sin(b)))
            loop.append(bm.verts.new(to_blender(tuple(p))))
        loops.append(loop)
    for k in range(seg):
        a, b = loops[k], loops[(k + 1) % seg]
        am = 2.0 * math.pi * (k + 0.5) / seg
        for i in range(sides):
            j = (i + 1) % sides
            bm_ang = 2.0 * math.pi * (i + 0.5) / sides
            outward = Vector((math.cos(am) * math.cos(bm_ang), math.sin(am) * math.cos(bm_ang), math.sin(bm_ang)))
            add_face([a[i], a[j], b[j], b[i]], material, outward, True)


def mirror_z(faces, turn=False):
    """Copies `faces` mirrored across the z = 0 plane (the emblem on the back face of a medal). With `turn` the copy
    is mirrored in x as well — a half turn about the vertical axis — so a lettered or lopsided emblem (the GTA2
    plaque, the Z of a badge, the flag's diagonal) reads the right way round from behind instead of reversed."""
    vmap = {}
    new = []
    for f in faces:
        vs = []
        for v in f.verts:
            if id(v) not in vmap:
                c = v.co
                vmap[id(v)] = bm.verts.new(Vector((-c.x if turn else c.x, -c.y, c.z)))   # Blender -y is the game's z
            vs.append(vmap[id(v)])
        nf = bm.faces.new(list(reversed(vs)))
        nf.material_index = f.material_index
        nf.smooth = f.smooth
        new.append(nf)
    return new


def emblem(fn, turn=False):
    """Runs `fn` (which adds the relief on the +z face) and copies every face it made onto the -z face, mirrored —
    or turned half round when `turn`."""
    mark = len(bm.faces)
    fn()
    bm.faces.ensure_lookup_table()
    mirror_z(bm.faces[mark:], turn)


def make_materials(names):
    for name in names:
        mat = bpy.data.materials.new(name)
        mat.use_nodes = True
        bsdf = mat.node_tree.nodes.get("Principled BSDF")
        if bsdf:
            bsdf.inputs["Base Color"].default_value = BASE_COLOUR[name] + (1.0,)
            bsdf.inputs["Metallic"].default_value = METALLIC.get(name, 0.0)
            bsdf.inputs["Roughness"].default_value = ROUGHNESS.get(name, 0.55)
        mat.diffuse_color = BASE_COLOUR[name] + (1.0,)


def start(names):
    global bm
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = 'METRIC'
    make_materials(names)
    bm = bmesh.new()
    return {n: i for i, n in enumerate(names)}


def finish(names, name, path, size_cells, anchor=False):
    """Exports the model: centred in x/z with the lowest point on y = 0 (the game hovers it over the road and turns
    it about the vertical axis), scaled so its longest side is `size_cells`. With `anchor` the geometry is kept as
    authored — already in cells, x centred on 0, y measured up from the sprite box's bottom edge, z its depth: the
    icon badges sit at their own height inside the sprite's cell (a gang badge floats 0.5..0.7 up its 1-cell box,
    the GTA2 plaque fills its 17 px), so they must not be recentred."""
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    ngons = [f for f in bm.faces if len(f.verts) > 4]
    if ngons:
        bmesh.ops.triangulate(bm, faces=ngons, quad_method='BEAUTY', ngon_method='EAR_CLIP')
        for f in bm.faces:
            f.normal_update()
    if not anchor:
        lo = [min(v.co[i] for v in bm.verts) for i in range(3)]
        hi = [max(v.co[i] for v in bm.verts) for i in range(3)]
        extent = max(hi[i] - lo[i] for i in range(3))
        k = size_cells / extent
        cx = (lo[0] + hi[0]) * 0.5
        cz = (lo[1] + hi[1]) * 0.5      # Blender y is -game z
        for v in bm.verts:
            # Blender: x = game x, y = -game z, z = game y. Centre x/z, put the bottom on y = 0, scale to size.
            gx = (v.co.x - cx) * k
            gz = -(v.co.y - cz) * k
            gy = (v.co.z - lo[2]) * k
            v.co = to_blender((gx, gy, gz))
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for n in names:
        me.materials.append(bpy.data.materials[n])
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    bpy.ops.export_scene.gltf(filepath=path, export_format='GLB', use_selection=True, export_yup=True,
                              export_apply=True, export_animations=False)
    tris = sum(len(p.vertices) - 2 for p in me.polygons)
    used = set(p.material_index for p in me.polygons)
    unused = [m.name for i, m in enumerate(me.materials) if i not in used]
    TOTALS.append((os.path.basename(path), tris, len(me.materials), len(used)))
    mins = [min(v.co[i] for v in me.vertices) for i in range(3)]
    maxs = [max(v.co[i] for v in me.vertices) for i in range(3)]
    if unused:
        print("!! %s: unused material slots %s" % (os.path.basename(path), ", ".join(unused)))
    print("@@JSON@@" + json.dumps({"file": path, "tris": tris, "verts": len(me.vertices),
                                  "dims": [round(maxs[i] - mins[i], 3) for i in range(3)], "size_cells": size_cells}))


# ---- the powerup medal base ---------------------------------------------------------------------------------------
# 0.47 cells across (the code_obj1 powerup sprites are 30 x 30 px), 0.10 thick (the edge-on frame is 6..18 px of 30):
# a 16-gon disc with a bevelled rim and a slightly dished face on both sides, so the raised emblem catches the light.
MEDAL_R = 0.230
MEDAL_H = 0.050
EMB_Z0 = MEDAL_H - 0.010
EMB_Z1 = MEDAL_H + 0.014


def medal_base(material, sides=16):
    prof = [(0.0, -MEDAL_H + 0.011), (0.45 * MEDAL_R, -MEDAL_H + 0.006), (0.72 * MEDAL_R, -MEDAL_H + 0.001),
            (0.84 * MEDAL_R, -MEDAL_H), (0.94 * MEDAL_R, -MEDAL_H + 0.010), (MEDAL_R, -MEDAL_H + 0.030),
            (MEDAL_R, MEDAL_H - 0.030), (0.94 * MEDAL_R, MEDAL_H - 0.010), (0.84 * MEDAL_R, MEDAL_H),
            (0.72 * MEDAL_R, MEDAL_H - 0.001), (0.45 * MEDAL_R, MEDAL_H - 0.006), (0.0, MEDAL_H - 0.011)]
    lathe(prof, material, sides=sides)


# ---- 228 Multiplier_0: gold coin, a thick crossed bandage X in dark gold ----------------------------------------
N = start(["pwr_gold", "pwr_gold_dark"])
GOLD, GOLD_D = N["pwr_gold"], N["pwr_gold_dark"]
medal_base(GOLD)


def _emb():
    bar(-0.135, -0.135, 0.135, 0.135, 0.075, EMB_Z0, EMB_Z1, GOLD_D, chamfer=0.008)
    bar(-0.135, 0.135, 0.135, -0.135, 0.075, EMB_Z0, EMB_Z1, GOLD_D, chamfer=0.008)
emblem(_emb)
finish(["pwr_gold", "pwr_gold_dark"], "PickupMultiplier", os.path.join(OUT, "obj_228.glb"), 0.47)

# ---- 229 ExtraLife_1: orange coin, a walking figure in light orange ----------------------------------------------
N = start(["pwr_orange", "pwr_orange_light"])
ORANGE, ORANGE_L = N["pwr_orange"], N["pwr_orange_light"]
medal_base(ORANGE)


def _emb():
    sphere(0.012, 0.105, EMB_Z1 - 0.004, 0.034, ORANGE_L, sides=8, rings=3)               # head
    bar(0.008, 0.058, -0.012, -0.030, 0.045, EMB_Z0, EMB_Z1, ORANGE_L, chamfer=0.006)     # torso
    bar(0.012, 0.045, -0.105, 0.000, 0.032, EMB_Z0, EMB_Z1, ORANGE_L, chamfer=0.004)      # leading arm
    bar(0.004, 0.040, 0.100, 0.030, 0.032, EMB_Z0, EMB_Z1, ORANGE_L, chamfer=0.004)       # trailing arm
    bar(-0.012, -0.035, -0.075, -0.120, 0.038, EMB_Z0, EMB_Z1, ORANGE_L, chamfer=0.005)   # front leg
    bar(-0.008, -0.035, 0.055, -0.125, 0.038, EMB_Z0, EMB_Z1, ORANGE_L, chamfer=0.005)    # back leg
emblem(_emb)
finish(["pwr_orange", "pwr_orange_light"], "PickupExtraLife", os.path.join(OUT, "obj_229.glb"), 0.47)

# ---- 230 Health_2: red coin, a bright red heart -------------------------------------------------------------------
N = start(["pwr_red", "pwr_red_light"])
RED, RED_L = N["pwr_red"], N["pwr_red_light"]
medal_base(RED)


def _emb():
    sphere(-0.052, 0.038, EMB_Z1 - 0.010, 0.062, RED_L, sides=8, rings=3)
    sphere(0.052, 0.038, EMB_Z1 - 0.010, 0.062, RED_L, sides=8, rings=3)
    prism_xy([(-0.110, 0.030), (0.110, 0.030), (0.0, -0.135)], EMB_Z0, EMB_Z1, RED_L)
emblem(_emb)
finish(["pwr_red", "pwr_red_light"], "PickupHealth", os.path.join(OUT, "obj_230.glb"), 0.47)

# ---- 231 Armor_3: navy coin, a cyan shield ------------------------------------------------------------------------
N = start(["pwr_navy", "pwr_cyan", "pwr_cyan_light"])
NAVY, CYAN, CYAN_L = N["pwr_navy"], N["pwr_cyan"], N["pwr_cyan_light"]
medal_base(NAVY)


def _emb():
    prism_xy([(0.0, 0.140), (0.095, 0.100), (0.090, -0.020), (0.0, -0.140), (-0.090, -0.020), (-0.095, 0.100)],
             EMB_Z0, EMB_Z1, CYAN_L)
    prism_xy([(0.0, 0.085), (0.050, 0.065), (0.045, -0.020), (0.0, -0.085), (-0.045, -0.020), (-0.050, 0.065)],
             EMB_Z1 - 0.001, EMB_Z1 + 0.006, CYAN)
emblem(_emb)
finish(["pwr_navy", "pwr_cyan", "pwr_cyan_light"], "PickupArmor", os.path.join(OUT, "obj_231.glb"), 0.47)

# ---- 232 JailCard_4: orange coin, a diagonal key (round bow, shaft, two teeth) ------------------------------------
N = start(["pwr_orange", "pwr_orange_dark"])
ORANGE, ORANGE_D = N["pwr_orange"], N["pwr_orange_dark"]
medal_base(ORANGE)


def _emb():
    torus_xy(0.060, 0.020, ORANGE_D, cx=-0.080, cy=0.080, z=(EMB_Z0 + EMB_Z1) * 0.5, seg=10, sides=4)
    bar(-0.045, 0.045, 0.115, -0.115, 0.032, EMB_Z0, EMB_Z1, ORANGE_D, chamfer=0.004)
    bar(0.085, -0.070, 0.040, -0.025, 0.022, EMB_Z0, EMB_Z1, ORANGE_D, chamfer=0.003)     # tooth 1
    bar(0.105, -0.090, 0.055, -0.040, 0.022, EMB_Z0, EMB_Z1, ORANGE_D, chamfer=0.003)     # tooth 2
emblem(_emb)
finish(["pwr_orange", "pwr_orange_dark"], "PickupJailCard", os.path.join(OUT, "obj_232.glb"), 0.47)

# ---- 233 CopBribe_5: green coin, a light green dollar sign -------------------------------------------------------
N = start(["pwr_green", "pwr_green_light"])
GREEN, GREEN_L = N["pwr_green"], N["pwr_green_light"]
medal_base(GREEN)


def _emb():
    bar(-0.080, 0.090, 0.075, 0.090, 0.030, EMB_Z0, EMB_Z1, GREEN_L, chamfer=0.003)      # top bar
    bar(0.072, 0.078, -0.070, 0.000, 0.030, EMB_Z0, EMB_Z1, GREEN_L, chamfer=0.003)       # diagonal down-left
    bar(-0.070, 0.000, 0.070, 0.000, 0.030, EMB_Z0, EMB_Z1, GREEN_L, chamfer=0.003)       # middle
    bar(0.070, -0.012, -0.072, -0.090, 0.030, EMB_Z0, EMB_Z1, GREEN_L, chamfer=0.003)     # diagonal down-right
    bar(-0.078, -0.090, 0.080, -0.090, 0.030, EMB_Z0, EMB_Z1, GREEN_L, chamfer=0.003)     # bottom bar
    bar(0.0, 0.125, 0.0, -0.125, 0.024, EMB_Z0, EMB_Z1, GREEN_L, chamfer=0.003)           # the vertical stroke
emblem(_emb)
finish(["pwr_green", "pwr_green_light"], "PickupCopBribe", os.path.join(OUT, "obj_233.glb"), 0.47)

# ---- 234 Invulnerability_6: purple coin, a glowing vertical capsule ------------------------------------------------
N = start(["pwr_purple", "pwr_glow"])
PURPLE, GLOW = N["pwr_purple"], N["pwr_glow"]
medal_base(PURPLE)


def _emb():
    zc = (EMB_Z0 + EMB_Z1) * 0.5
    cyl((0.0, -0.070, zc), (0.0, 0.070, zc), 0.052, GLOW, sides=10)
    sphere(0.0, 0.070, zc, 0.052, GLOW, sides=10, rings=3)
    sphere(0.0, -0.070, zc, 0.052, GLOW, sides=10, rings=3)
emblem(_emb)
finish(["pwr_purple", "pwr_glow"], "PickupInvulnerability", os.path.join(OUT, "obj_234.glb"), 0.47)

# ---- 235 DoubleDamage_7: a standalone thick lime X (two rounded bars, no disc) ------------------------------------
N = start(["pwr_lime"])
LIME = N["pwr_lime"]


def _x_bar(bx0, by0, bx1, by1, half, material, zc, zh):
    bar(bx0, by0, bx1, by1, half * 2.0, zc - zh, zc + zh, material, chamfer=0.012)
    for (ex, ey) in ((bx0, by0), (bx1, by1)):
        sphere(ex, ey, zc, half, material, sides=8, rings=3)


_x_bar(-0.135, -0.135, 0.135, 0.135, 0.056, LIME, 0.0, 0.046)
_x_bar(-0.135, 0.135, 0.135, -0.135, 0.056, LIME, 0.0, 0.046)
finish(["pwr_lime"], "PickupDoubleDamage", os.path.join(OUT, "obj_235.glb"), 0.47)

# ---- 236 FastReload_8: the red twin of 235 with notches (a slotted bandage X) -------------------------------------
N = start(["pwr_red", "pwr_red_light", "pwr_dark"])
RED, RED_L, DARK = N["pwr_red"], N["pwr_red_light"], N["pwr_dark"]
_x_bar(-0.135, -0.135, 0.135, 0.135, 0.050, RED, 0.0, 0.040)
_x_bar(-0.135, 0.135, 0.135, -0.135, 0.050, RED, 0.0, 0.040)
for (tx, ty) in ((-0.075, -0.075), (0.075, -0.075), (-0.075, 0.075), (0.075, 0.075)):
    box(tx - 0.018, tx + 0.018, ty - 0.018, ty + 0.018, 0.038, 0.048, DARK)   # the slot grooves on the front
    box(tx - 0.018, tx + 0.018, ty - 0.018, ty + 0.018, -0.048, -0.038, DARK)
sphere(0.0, 0.0, 0.0, 0.040, RED_L, sides=10, rings=4)
finish(["pwr_red", "pwr_red_light", "pwr_dark"], "PickupFastReload", os.path.join(OUT, "obj_236.glb"), 0.47)

# ---- 237 Electrofingers_9: teal coin, a cyan lightning bolt (glow) sticking past the rim ---------------------------
N = start(["pwr_cyan", "pwr_glow_cyan"])
CYAN, GLOW = N["pwr_cyan"], N["pwr_glow_cyan"]
medal_base(CYAN)


def _emb():
    prism_xy([(0.045, 0.195), (-0.115, 0.000), (-0.020, 0.005), (-0.060, -0.190), (0.115, -0.005), (0.020, -0.005)],
             EMB_Z0, EMB_Z1 + 0.004, GLOW)
emblem(_emb)
finish(["pwr_cyan", "pwr_glow_cyan"], "PickupElectrofingers", os.path.join(OUT, "obj_237.glb"), 0.47)

# ---- 238 Respect_10: brown coin, a raised hand with two fingers up ------------------------------------------------
N = start(["pwr_orange_dark", "pwr_orange_light"])
BROWN, ORANGE_L = N["pwr_orange_dark"], N["pwr_orange_light"]
medal_base(BROWN)


def _emb():
    bar(-0.062, -0.050, 0.062, -0.050, 0.100, EMB_Z0, EMB_Z1, ORANGE_L, chamfer=0.010)   # palm
    bar(-0.050, -0.015, -0.085, 0.125, 0.034, EMB_Z0, EMB_Z1, ORANGE_L, chamfer=0.005)   # index finger
    bar(0.050, -0.015, 0.085, 0.125, 0.034, EMB_Z0, EMB_Z1, ORANGE_L, chamfer=0.005)     # little finger
    bar(-0.005, -0.090, 0.020, -0.005, 0.050, EMB_Z0, EMB_Z1, ORANGE_L, chamfer=0.008)   # thumb / heel of the palm
emblem(_emb)
finish(["pwr_orange_dark", "pwr_orange_light"], "PickupRespect", os.path.join(OUT, "obj_238.glb"), 0.47)

# ---- 239 Invisibility_11: gold ring, open centre, a head with dark glasses inside --------------------------------
N = start(["pwr_gold", "pwr_steel", "pwr_dark", "pwr_gold_dark"])
GOLD, STEEL, DARK, GOLD_D = N["pwr_gold"], N["pwr_steel"], N["pwr_dark"], N["pwr_gold_dark"]
torus_xy(0.195, 0.040, GOLD, z=0.0, seg=16, sides=6)
torus_xy(0.195, 0.016, GOLD_D, z=0.045, seg=16, sides=4)
torus_xy(0.195, 0.016, GOLD_D, z=-0.045, seg=16, sides=4)
sphere(0.0, -0.010, 0.0, 0.085, STEEL, sides=10, rings=4)
box(-0.075, 0.075, -0.005, 0.030, 0.080, 0.098, DARK)       # the glasses across the face (front)
box(-0.075, 0.075, -0.005, 0.030, -0.098, -0.080, DARK)     # and back
finish(["pwr_gold", "pwr_steel", "pwr_dark", "pwr_gold_dark"], "PickupInvisibility", os.path.join(OUT, "obj_239.glb"),
       0.47)

# ---- 240 InstantGang_12: navy coin, a raised hand (three fingers) in light blue -----------------------------------
N = start(["pwr_navy", "pwr_blue_light"])
NAVY, BLUE_L = N["pwr_navy"], N["pwr_blue_light"]
medal_base(NAVY)


def _emb():
    bar(-0.070, -0.060, 0.070, -0.060, 0.110, EMB_Z0, EMB_Z1, BLUE_L, chamfer=0.012)      # palm
    bar(-0.052, -0.020, -0.060, 0.135, 0.032, EMB_Z0, EMB_Z1, BLUE_L, chamfer=0.005)      # finger 1
    bar(0.000, -0.020, 0.000, 0.150, 0.034, EMB_Z0, EMB_Z1, BLUE_L, chamfer=0.005)        # finger 2 (middle)
    bar(0.052, -0.020, 0.060, 0.135, 0.032, EMB_Z0, EMB_Z1, BLUE_L, chamfer=0.005)        # finger 3
    bar(-0.070, -0.085, -0.020, -0.010, 0.045, EMB_Z0, EMB_Z1, BLUE_L, chamfer=0.008)     # thumb
emblem(_emb)
finish(["pwr_navy", "pwr_blue_light"], "PickupInstantGang", os.path.join(OUT, "obj_240.glb"), 0.47)

# ---- 215 car_bomb (weapon_type 15): a dynamite bundle, two straps, the timer on top ---------------------------------
N = start(["pck_red", "pck_dark", "pck_steel", "pck_light", "pck_wire_red", "pck_wire_green"])
RED, DARK, STEEL, LIGHT, WIRE_R, WIRE_G = (N["pck_red"], N["pck_dark"], N["pck_steel"], N["pck_light"],
                                           N["pck_wire_red"], N["pck_wire_green"])
for sy in (-0.046, 0.046):
    for sz in (-0.036, 0.036):
        cyl((-0.30, sy, sz), (0.30, sy, sz), 0.044, RED, sides=8, smooth=True)
for sx in (-0.17, 0.17):   # the two straps round the bundle
    box(sx - 0.020, sx + 0.020, -0.098, 0.098, -0.088, 0.088, DARK)
# the timer module on top, its bright display, and two wires into the sticks
box(-0.085, 0.085, 0.088, 0.140, -0.045, 0.045, STEEL)
box(-0.060, 0.010, 0.140, 0.146, -0.026, 0.026, LIGHT)
cyl((0.065, 0.140, 0.030), (0.105, 0.092, 0.036), 0.010, WIRE_R, sides=6)
cyl((0.065, 0.120, -0.032), (0.105, 0.092, -0.036), 0.010, WIRE_G, sides=6)
finish(["pck_red", "pck_dark", "pck_steel", "pck_light", "pck_wire_red", "pck_wire_green"], "PickupCarBomb",
       os.path.join(OUT, "obj_215.glb"), 0.39)

# ---- 216 oil_stain (weapon_type 16): the oil canister with its handle, cap and label -------------------------------
N = start(["pck_olive", "pck_olive_light", "pck_dark", "pck_steel"])
OLIVE, OLIVE_L, DARK, STEEL = N["pck_olive"], N["pck_olive_light"], N["pck_dark"], N["pck_steel"]
slab(-0.150, 0.150, 0.020, 0.360, -0.075, 0.075, OLIVE, 0.018)
box(-0.110, 0.110, 0.075, 0.310, 0.075, 0.083, OLIVE_L)       # the label plates proud of both flanks
box(-0.110, 0.110, 0.075, 0.310, -0.083, -0.075, OLIVE_L)
box(-0.115, -0.085, 0.360, 0.450, -0.018, 0.018, DARK)        # the handle: two posts and the bar
box(0.085, 0.115, 0.360, 0.450, -0.018, 0.018, DARK)
box(-0.120, 0.120, 0.435, 0.460, -0.020, 0.020, DARK)
cyl((0.085, 0.330, 0.055), (0.115, 0.410, 0.060), 0.030, STEEL, sides=8)   # the filler cap, slanted on the corner
finish(["pck_olive", "pck_olive_light", "pck_dark", "pck_steel"], "PickupOilCan", os.path.join(OUT, "obj_216.glb"),
       0.35)

# ---- 217 car_mines (weapon_type 17): the anti-tank mine, brass cross on both faces, four bolts ---------------------
N = start(["pck_olive", "pck_brass", "pck_steel"])
OLIVE, BRASS, STEEL = N["pck_olive"], N["pck_brass"], N["pck_steel"]
lathe([(0.0, -0.085), (0.060, -0.085), (0.095, -0.055), (0.125, -0.042), (0.170, -0.042), (0.185, -0.024),
       (0.185, 0.024), (0.170, 0.042), (0.125, 0.042), (0.095, 0.055), (0.060, 0.085), (0.0, 0.085)],
      OLIVE, sides=12, smooth=False)


def _mine_cross():
    for s in (1.0, -1.0):
        z0, z1 = (0.070, 0.090) if s > 0 else (-0.090, -0.070)
        bar(-0.105, 0.0, 0.105, 0.0, 0.036, z0, z1, BRASS, chamfer=0.004)
        bar(0.0, -0.105, 0.0, 0.105, 0.036, z0, z1, BRASS, chamfer=0.004)
_mine_cross()
for bx in (-0.125, 0.125):
    for by in (-0.125, 0.125):
        cyl((bx, by, -0.066), (bx, by, 0.066), 0.016, STEEL, sides=6)      # the four bolts through the rim
finish(["pck_olive", "pck_brass", "pck_steel"], "PickupCarMines", os.path.join(OUT, "obj_217.glb"), 0.35)

# ---- 175 briefcase (code_obj1 10..14, 16 x 16 px, five turning frames): the mission briefcase ---------------------
# An animated_2 object (CodeObjectTemplate(175, 5, 2, ...) in Source/ObjectDefinitions.cpp), not one of the
# HandlePickupCollision pickups: a mission item. Its sprite is a red leather case on the teal disc the art paints
# round it; the model is the case itself — the octagonal body, a lighter panel proud of both faces, a strap round
# the middle, two brass latches on the top edge and the dark handle behind them.
N = start(["pck_brief", "pck_brief_light", "pck_brass", "pck_dark"])
BRIEF, BRIEF_L, BRASS, DARK = N["pck_brief"], N["pck_brief_light"], N["pck_brass"], N["pck_dark"]
slab(-0.092, 0.092, 0.000, 0.132, -0.030, 0.030, BRIEF, chamfer=0.010)                    # the case (octagon in x/y)
for s in (-1.0, 1.0):                                                                      # the lighter panels
    box(-0.070, 0.070, 0.020, 0.112, s * 0.030, s * 0.035, BRIEF_L)
box(-0.094, 0.094, 0.060, 0.074, -0.034, 0.034, BRIEF_L)                                   # the strap round the case
for sx in (-0.046, 0.046):
    for s in (-1.0, 1.0):
        box(sx - 0.011, sx + 0.011, 0.106, 0.132, s * 0.030, s * 0.038, BRASS)             # the two brass latches
box(-0.040, -0.026, 0.132, 0.166, -0.010, 0.010, DARK)                                     # the handle: posts and bar
box(0.026, 0.040, 0.132, 0.166, -0.010, 0.010, DARK)
box(-0.042, 0.042, 0.162, 0.178, -0.010, 0.010, DARK)
finish(["pck_brief", "pck_brief_light", "pck_brass", "pck_dark"], "PickupBriefcase",
       os.path.join(OUT, "obj_175.glb"), 0.25)

# ---- 266 secret_token_266 (code_obj1 9, 37 x 17 px, one frame): the GTA2 logo plaque -----------------------------
# HandlePickupCollision's secret token (Ped.cpp: model == objects::secret_token_266): a static object placed in the
# map, its sprite the GTA2 logo (37 x 17 px = 0.578 x 0.266 cells, the art fills the box). Authored in the sprite
# box's own cells (anchor = True): a dark-bevelled silver plaque with "GTA" in black and the red "2", the relief on
# both faces. Letters are pixel ranges of the sprite (stroke(c0, r0, c1, r1)).
N = start(["pck_ico_grey", "pck_ico_grey_light", "pck_ico_dark", "pck_ico_red"])
GREY, GREY_L, DARK, RED = N["pck_ico_grey"], N["pck_ico_grey_light"], N["pck_ico_dark"], N["pck_ico_red"]


def _lx(c):
    # A pixel column of the 37 px logo -> cell x (centred). Mirrored: the sprite is seen from its front, the model
    # from the other side of the card (an in-game shot of the authored way round read GTA2 backwards), so column 0
    # of the art sits at +x.
    return (18.5 - c) / 64.0


def _ly(r):
    return (17.0 - r) / 64.0        # a pixel row from the top -> cell y above the box's bottom edge


slab(_lx(36.5), _lx(0.5), _ly(16.4), _ly(0.6), -0.030, 0.030, GREY, chamfer=0.062)       # the beveled plaque


_STROKE_K = [0]


def _logo():
    slab(_lx(34.0), _lx(3.0), _ly(13.6), _ly(1.6), 0.018, 0.036, GREY_L, chamfer=0.050)   # the silver face

    def stroke(c0, r0, c1, r1, material):
        # Each stroke sits a hair lower than the last: overlapping strokes of a letter (G's bowl, the 2's bend)
        # would otherwise share their drawn face's plane and z-fight.
        box(_lx(c0), _lx(c1), _ly(r1), _ly(r0), 0.030, 0.044 - _STROKE_K[0] * 0.0004, material)
        _STROKE_K[0] += 1

    stroke(4.6, 5.0, 10.4, 6.4, DARK)      # G: top, left, bottom, lower right, middle
    stroke(4.6, 5.0, 6.1, 11.0, DARK)
    stroke(4.6, 9.6, 10.4, 11.0, DARK)
    stroke(8.8, 7.4, 10.4, 11.0, DARK)
    stroke(7.2, 7.4, 10.4, 8.8, DARK)
    stroke(11.8, 5.0, 17.2, 6.4, DARK)     # T: top bar, stem
    stroke(13.8, 5.0, 15.3, 11.0, DARK)
    stroke(17.8, 5.0, 23.4, 6.4, DARK)     # A: top, two legs, the bar
    stroke(17.8, 5.0, 19.3, 11.0, DARK)
    stroke(21.9, 5.0, 23.4, 11.0, DARK)
    stroke(18.2, 7.6, 23.0, 9.0, DARK)
    stroke(25.6, 5.0, 31.0,6.4, RED)       # the red 2: top, upper right, the bend, lower left, foot
    stroke(29.4, 5.0, 31.0, 9.0, RED)
    stroke(27.0, 7.7, 31.0, 9.1, RED)
    stroke(25.6, 7.6, 27.2, 11.0, RED)
    stroke(25.6, 9.6, 31.0, 11.0, RED)


emblem(_logo, turn=True)
finish(["pck_ico_grey", "pck_ico_grey_light", "pck_ico_dark", "pck_ico_red"], "PickupSecretToken",
       os.path.join(OUT, "obj_266.glb"), 0.58, anchor=True)

# ---- 286 kill_frenzy_icon: the lime skull coin (code_obj1 286..293, 30 x 30 px, eight turning frames) -------------
# A medal-shaped coin like the powerup pickups (0.47 across, 8 frames = the same spin): a light green skull on a
# lime coin (the sprite's skull cream #ffffa3, the coin #8dcb35).
N = start(["pck_ico_green", "pck_ico_green_light", "pck_ico_dark"])
GREEN, GREEN_L, DARK = N["pck_ico_green"], N["pck_ico_green_light"], N["pck_ico_dark"]
medal_base(GREEN)


def _emb():
    prism_xy([(0.0, 0.128), (0.062, 0.112), (0.100, 0.060), (0.104, 0.000), (0.082, -0.030), (0.066, -0.040),
              (0.060, -0.068), (0.044, -0.098), (-0.044, -0.098), (-0.060, -0.068), (-0.066, -0.040),
              (-0.082, -0.030), (-0.104, 0.000), (-0.100, 0.060), (-0.062, 0.112)],
             EMB_Z0, EMB_Z1, GREEN_L)                                                # the skull silhouette
    for sx in (-1.0, 1.0):
        box(sx * 0.046 - 0.026, sx * 0.046 + 0.026, 0.000, 0.040, EMB_Z1 - 0.010, EMB_Z1 + 0.005, DARK)  # eyes
    prism_xy([(0.0, -0.056), (0.022, -0.024), (-0.022, -0.024)], EMB_Z1 - 0.010, EMB_Z1 + 0.004, DARK)   # nose
    for tx in (-0.032, 0.0, 0.032):                                                  # the tooth gaps
        box(tx - 0.007, tx + 0.007, -0.096, -0.060, EMB_Z1 - 0.010, EMB_Z1 + 0.004, DARK)


emblem(_emb, turn=True)
finish(["pck_ico_green", "pck_ico_green_light", "pck_ico_dark"], "PickupKillFrenzy",
       os.path.join(OUT, "obj_286.glb"), 0.47)

# ---- 287..293 the gang badges (one frame each, 12..22 px of art inside their box) ---------------------------------
# Attached above a gang mission's target car (Car::AttachGangIcon, objects 287..293) or placed on the map: each is
# a small badge. The art sits at its own height inside the 1-cell sprite box (a 64 px tall box, the art 15..18 px),
# so the models are authored in the box's cells (anchor = True) to land where the 2D sprite drew them.
# 287 loonies: yellow smiley disc, green rim, dark eyes, cyan grin.
N = start(["pck_ico_yellow", "pck_ico_green", "pck_ico_dark", "pck_ico_cyan", "pck_ico_white"])
YELLOW, GREEN, DARK, CYAN, WHITE = (N["pck_ico_yellow"], N["pck_ico_green"], N["pck_ico_dark"], N["pck_ico_cyan"],
                                   N["pck_ico_white"])
LON_CY, LON_R = 0.3438, 0.140
lathe([(0.0, -0.016), (0.55 * LON_R, -0.014), (0.86 * LON_R, -0.010), (LON_R, 0.0), (0.86 * LON_R, 0.010),
       (0.55 * LON_R, 0.014), (0.0, 0.016)], YELLOW, sides=14, cx=0.0, cy=LON_CY)
for zc in (0.010, -0.010):
    torus_xy(LON_R - 0.014, 0.010, GREEN, cx=0.0, cy=LON_CY, z=zc, seg=14, sides=5)


def _emb():
    for sx in (-1.0, 1.0):
        box(sx * 0.050 - 0.022, sx * 0.050 + 0.022, LON_CY + 0.018, LON_CY + 0.042, 0.010, 0.022, DARK)
    box(-0.080, 0.080, LON_CY - 0.080, LON_CY - 0.032, 0.008, 0.020, CYAN)
    box(-0.070, 0.070, LON_CY - 0.031, LON_CY - 0.018, 0.010, 0.026, WHITE)


emblem(_emb, turn=True)
finish(["pck_ico_yellow", "pck_ico_green", "pck_ico_dark", "pck_ico_cyan", "pck_ico_white"], "PickupGangLoonies",
       os.path.join(OUT, "obj_287.glb"), 0.28, anchor=True)

# 288 yakuza: blue plate, pale frame, the white glyph (a stem with four cross bars).
N = start(["pck_ico_blue", "pck_ico_blue_pale", "pck_ico_white"])
BLUE, PALE, WHITE = N["pck_ico_blue"], N["pck_ico_blue_pale"], N["pck_ico_white"]
slab(-0.125, 0.141, 0.484, 0.734, -0.018, 0.018, BLUE, chamfer=0.022)


def _emb():
    slab(-0.111, 0.127, 0.498, 0.720, 0.010, 0.022, PALE, chamfer=0.018)
    bar(0.008, 0.516, 0.008, 0.706, 0.026, 0.018, 0.032, WHITE)
    for k, yy in enumerate((0.690, 0.644, 0.598, 0.552)):
        bar(-0.064, yy, 0.064, yy, 0.026, 0.018, 0.0315 - k * 0.0005, WHITE)      # each a hair under the last


emblem(_emb, turn=True)
finish(["pck_ico_blue", "pck_ico_blue_pale", "pck_ico_white"], "PickupGangYakuza",
       os.path.join(OUT, "obj_288.glb"), 0.27, anchor=True)

# 289 zaibatsu: slate plate, the big yellow Z.
N = start(["pck_ico_slate", "pck_ico_yellow"])
SLATE, YELLOW = N["pck_ico_slate"], N["pck_ico_yellow"]
slab(-0.125, 0.125, 0.484, 0.750, -0.018, 0.018, SLATE, chamfer=0.020)


def _emb():
    bar(-0.086, 0.708, 0.086, 0.708, 0.034, 0.012, 0.0300, YELLOW)
    bar(-0.086, 0.526, 0.086, 0.526, 0.034, 0.012, 0.0294, YELLOW)
    bar(0.072, 0.696, -0.072, 0.538, 0.044, 0.012, 0.0288, YELLOW)


emblem(_emb, turn=True)
finish(["pck_ico_slate", "pck_ico_yellow"], "PickupGangZaibatsu", os.path.join(OUT, "obj_289.glb"), 0.27,
       anchor=True)

# 290 redneck: the battle flag — dark frame, red field, the blue cross with pale stars.
N = start(["pck_ico_dark", "pck_ico_red", "pck_ico_blue", "pck_ico_white"])
DARK, RED, BLUE, WHITE = N["pck_ico_dark"], N["pck_ico_red"], N["pck_ico_blue"], N["pck_ico_white"]
slab(-0.172, 0.172, 0.266, 0.500, -0.016, 0.016, DARK, chamfer=0.014)


def _emb():
    slab(-0.153, 0.153, 0.283, 0.483, 0.008, 0.020, RED, chamfer=0.010)
    bar(-0.140, 0.292, 0.140, 0.474, 0.032, 0.014, 0.0260, BLUE)
    bar(-0.140, 0.474, 0.140, 0.292, 0.032, 0.014, 0.0254, BLUE)
    for sx, sy in ((-0.068, 0.430), (0.0, 0.383), (0.068, 0.336)):
        box(sx - 0.007, sx + 0.007, sy - 0.007, sy + 0.007, 0.022, 0.030, WHITE)


emblem(_emb, turn=True)
finish(["pck_ico_dark", "pck_ico_red", "pck_ico_blue", "pck_ico_white"], "PickupGangRedneck",
       os.path.join(OUT, "obj_290.glb"), 0.34, anchor=True)

# 291 scientists: the yellow shield, three dark bars and the chevron.
N = start(["pck_ico_yellow", "pck_ico_dark"])
YELLOW, DARK = N["pck_ico_yellow"], N["pck_ico_dark"]
prism_xy([(-0.105, 0.618), (-0.060, 0.625), (0.060, 0.625), (0.105, 0.618), (0.105, 0.462), (0.0, 0.362),
          (-0.105, 0.462)], -0.016, 0.016, YELLOW)


def _emb():
    for k, yy in enumerate((0.586, 0.553, 0.520)):
        bar(-0.088, yy, 0.088, yy, 0.016, 0.012, 0.0240 - k * 0.0005, DARK)
    bar(-0.082, 0.480, 0.0, 0.408, 0.016, 0.012, 0.0222, DARK)
    bar(0.082, 0.480, 0.0, 0.408, 0.016, 0.012, 0.0216, DARK)


emblem(_emb, turn=True)
finish(["pck_ico_yellow", "pck_ico_dark"], "PickupGangScientists", os.path.join(OUT, "obj_291.glb"), 0.27,
       anchor=True)

# 292 krishna: the tall amber column — light rails at the sides, five light lozenges down the middle.
N = start(["pck_ico_amber", "pck_ico_amber_light"])
AMBER, AMBER_L = N["pck_ico_amber"], N["pck_ico_amber_light"]
slab(-0.141, 0.141, 0.531, 1.359, -0.016, 0.016, AMBER, chamfer=0.032)


def _emb():
    for sx in (-1.0, 1.0):
        bar(sx * 0.106, 0.556, sx * 0.106, 1.334, 0.020, 0.010, 0.022, AMBER_L)
    for k in range(5):
        yy = 0.630 + k * 0.155
        prism_xy([(0.0, yy + 0.056), (0.062, yy), (0.0, yy - 0.056), (-0.062, yy)], 0.010, 0.024, AMBER_L)
        box(-0.030, 0.030, yy + 0.068, yy + 0.082, 0.010, 0.022, AMBER_L)


emblem(_emb, turn=True)
finish(["pck_ico_amber", "pck_ico_amber_light"], "PickupGangKrishna", os.path.join(OUT, "obj_292.glb"), 0.83,
       anchor=True)

# 293 russian mafia: the red star on a dark backing star.
N = start(["pck_ico_red", "pck_ico_red_light", "pck_ico_dark"])
RED, RED_L, DARK = N["pck_ico_red"], N["pck_ico_red_light"], N["pck_ico_dark"]
STAR = []
for _i in range(10):
    _a = math.pi * 0.5 + _i * math.pi / 5.0
    _r = 0.164 if (_i % 2) == 0 else 0.068
    STAR.append((_r * math.cos(_a) * 0.90, 0.430 + _r * math.sin(_a)))
prism_xy([(x * 1.05, 0.430 + (y - 0.430) * 1.05) for x, y in STAR], -0.012, 0.012, DARK)
prism_xy(STAR, -0.021, 0.021, RED)
prism_xy([(x * 0.52, 0.430 + (y - 0.430) * 0.52) for x, y in STAR], 0.018, 0.028, RED_L)
prism_xy([(x * 0.52, 0.430 + (y - 0.430) * 0.52) for x, y in STAR], -0.028, -0.018, RED_L)
finish(["pck_ico_red", "pck_ico_red_light", "pck_ico_dark"], "PickupGangRussian", os.path.join(OUT, "obj_293.glb"),
       0.28, anchor=True)

print("@@SUMMARY@@" + json.dumps({"total_tris": sum(t[1] for t in TOTALS), "max_tris": max(t[1] for t in TOTALS),
                                   "models": [{"file": f, "tris": t, "materials": m, "used": u}
                                              for f, t, m, u in TOTALS]}))
