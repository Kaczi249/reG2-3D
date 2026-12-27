import bpy
import bmesh
import math
from mathutils import Vector, Matrix

# ==============================================================================
# KONFIGURACJA SKRYPTU
# ==============================================================================
COLLECTION_NAME = "GTA2_TruckCab"
STUDIO_COLLECTION_NAME = "GTA2_TruckCab_Studio"
CREATE_STUDIO_SETUP = True   # Ustaw False, jeśli nie chcesz podłogi, świateł i kamery


# ==============================================================================
# NARZĘDZIA POMOCNICZE SCENY I SHADERÓW (KOMPATYBILNE Z BLENDER 3.x ORAZ 4.x+)
# ==============================================================================
def reset_collection(name):
    if name in bpy.data.collections:
        col = bpy.data.collections[name]
        for sub in list(col.children):
            reset_collection(sub.name)
        for obj in list(col.objects):
            data = obj.data
            bpy.data.objects.remove(obj, do_unlink=True)
            if data:
                if isinstance(data, bpy.types.Mesh) and data.users == 0:
                    bpy.data.meshes.remove(data)
                elif isinstance(data, bpy.types.Light) and data.users == 0:
                    bpy.data.lights.remove(data)
                elif isinstance(data, bpy.types.Camera) and data.users == 0:
                    bpy.data.cameras.remove(data)
    else:
        col = bpy.data.collections.new(name)
        bpy.context.scene.collection.children.link(col)
    return col


def set_bsdf(bsdf, **kwargs):
    aliases = {
        "Base Color": ["Base Color"],
        "Metallic": ["Metallic"],
        "Roughness": ["Roughness"],
        "IOR": ["IOR"],
        "Alpha": ["Alpha"],
        "Specular": ["Specular IOR Level", "Specular"],
        "Transmission": ["Transmission Weight", "Transmission"],
        "Coat": ["Coat Weight", "Clearcoat"],
        "Coat Roughness": ["Coat Roughness", "Clearcoat Roughness"],
        "Emission": ["Emission Color", "Emission"],
        "Emission Strength": ["Emission Strength"],
    }
    for key, val in kwargs.items():
        for sock_name in aliases.get(key, [key]):
            if sock_name in bsdf.inputs:
                bsdf.inputs[sock_name].default_value = val
                break


def build_materials():
    mats = {}

    def new_mat(name):
        if name in bpy.data.materials:
            bpy.data.materials.remove(bpy.data.materials[name], do_unlink=True)
        m = bpy.data.materials.new(name=name)
        m.use_nodes = True
        nodes = m.node_tree.nodes
        links = m.node_tree.links
        nodes.clear()
        out = nodes.new("ShaderNodeOutputMaterial")
        out.location = (600, 0)
        bsdf = nodes.new("ShaderNodeBsdfPrincipled")
        bsdf.location = (260, 0)
        links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
        return m, nodes, links, bsdf

    # 1. Lakier GTA 2 Orange-Rust (z proceduralnym zużyciem i zabrudzeniami)
    m, nodes, links, bsdf = new_mat("GTA2_OrangePaint")
    set_bsdf(bsdf, Metallic=0.08, Coat=0.25, **{"Coat Roughness": 0.32})
    tc = nodes.new("ShaderNodeTexCoord")
    tc.location = (-800, 0)
    noise_big = nodes.new("ShaderNodeTexNoise")
    noise_big.location = (-550, 140)
    noise_big.inputs["Scale"].default_value = 3.2
    noise_big.inputs["Detail"].default_value = 8.0
    noise_big.inputs["Roughness"].default_value = 0.65
    links.new(tc.outputs["Object"], noise_big.inputs["Vector"])

    ramp_col = nodes.new("ShaderNodeValToRGB")
    ramp_col.location = (-220, 180)
    ramp_col.color_ramp.elements[0].position = 0.28
    ramp_col.color_ramp.elements[0].color = (0.34, 0.11, 0.04, 1.0)   # Ciemny rdzawy brąz
    ramp_col.color_ramp.elements[1].position = 0.74
    ramp_col.color_ramp.elements[1].color = (0.82, 0.33, 0.12, 1.0)   # Jasny wypłowiały pomarańcz GTA 2
    mid = ramp_col.color_ramp.elements.new(0.50)
    mid.color = (0.65, 0.23, 0.08, 1.0)                               # Bazowy pomarańcz Truck Cab
    links.new(noise_big.outputs["Fac"], ramp_col.inputs["Fac"])
    links.new(ramp_col.outputs["Color"], bsdf.inputs["Base Color"])

    ramp_rough = nodes.new("ShaderNodeValToRGB")
    ramp_rough.location = (-220, -60)
    ramp_rough.color_ramp.elements[0].position = 0.3
    ramp_rough.color_ramp.elements[0].color = (0.58, 0.58, 0.58, 1.0)
    ramp_rough.color_ramp.elements[1].position = 0.75
    ramp_rough.color_ramp.elements[1].color = (0.34, 0.34, 0.34, 1.0)
    links.new(noise_big.outputs["Fac"], ramp_rough.inputs["Fac"])
    links.new(ramp_rough.outputs["Color"], bsdf.inputs["Roughness"])

    bump = nodes.new("ShaderNodeBump")
    bump.location = (40, -200)
    bump.inputs["Strength"].default_value = 0.04
    links.new(noise_big.outputs["Fac"], bump.inputs["Height"])
    links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    mats["paint"] = m

    # 2. Ciemna stal ramy i podwozia
    m, nodes, links, bsdf = new_mat("GTA2_ChassisSteel")
    set_bsdf(bsdf, Metallic=0.72)
    tc = nodes.new("ShaderNodeTexCoord")
    noise = nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 6.5
    noise.inputs["Detail"].default_value = 10.0
    links.new(tc.outputs["Object"], noise.inputs["Vector"])
    ramp = nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.32
    ramp.color_ramp.elements[0].color = (0.07, 0.075, 0.08, 1.0)
    ramp.color_ramp.elements[1].position = 0.72
    ramp.color_ramp.elements[1].color = (0.18, 0.14, 0.11, 1.0)
    links.new(noise.outputs["Fac"], ramp.inputs["Fac"])
    links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])
    ramp_r = nodes.new("ShaderNodeValToRGB")
    ramp_r.color_ramp.elements[0].color = (0.45, 0.45, 0.45, 1.0)
    ramp_r.color_ramp.elements[1].color = (0.78, 0.78, 0.78, 1.0)
    links.new(noise.outputs["Fac"], ramp_r.inputs["Fac"])
    links.new(ramp_r.outputs["Color"], bsdf.inputs["Roughness"])
    mats["chassis"] = m

    # 3. Surowa stal zderzaka i felg
    m, nodes, links, bsdf = new_mat("GTA2_BumperSteel")
    set_bsdf(bsdf, **{"Base Color": (0.36, 0.38, 0.40, 1.0)}, Metallic=0.86, Roughness=0.38)
    tc = nodes.new("ShaderNodeTexCoord")
    noise = nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 10.0
    noise.inputs["Detail"].default_value = 8.0
    links.new(tc.outputs["Object"], noise.inputs["Vector"])
    ramp = nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.35
    ramp.color_ramp.elements[0].color = (0.22, 0.21, 0.20, 1.0)
    ramp.color_ramp.elements[1].position = 0.70
    ramp.color_ramp.elements[1].color = (0.48, 0.50, 0.52, 1.0)
    links.new(noise.outputs["Fac"], ramp.inputs["Fac"])
    links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])
    mats["steel"] = m

    # 4. Chrom (grill, kominy, trąbki, lusterka)
    m, nodes, links, bsdf = new_mat("GTA2_Chrome")
    set_bsdf(bsdf, **{"Base Color": (0.83, 0.85, 0.88, 1.0)}, Metallic=1.0, Roughness=0.13)
    mats["chrome"] = m

    # 5. Szczotkowane aluminium (baki paliwa, stopnie, pomost)
    m, nodes, links, bsdf = new_mat("GTA2_BrushedAluminum")
    set_bsdf(bsdf, **{"Base Color": (0.58, 0.60, 0.62, 1.0)}, Metallic=0.92, Roughness=0.32)
    mats["aluminum"] = m

    # 6. Perforowana osłona tłumika
    m, nodes, links, bsdf = new_mat("GTA2_PerforatedMuffler")
    set_bsdf(bsdf, Metallic=0.88, Roughness=0.40)
    tc = nodes.new("ShaderNodeTexCoord")
    noise = nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 95.0
    noise.inputs["Detail"].default_value = 2.0
    links.new(tc.outputs["Object"], noise.inputs["Vector"])
    ramp = nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.38
    ramp.color_ramp.elements[0].color = (0.03, 0.03, 0.03, 1.0)
    ramp.color_ramp.elements[1].position = 0.46
    ramp.color_ramp.elements[1].color = (0.34, 0.31, 0.29, 1.0)
    links.new(noise.outputs["Fac"], ramp.inputs["Fac"])
    links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])
    bump = nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.35
    links.new(ramp.outputs["Color"], bump.inputs["Height"])
    links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    mats["muffler"] = m

    # 7. Guma opon
    m, nodes, links, bsdf = new_mat("GTA2_TireRubber")
    set_bsdf(bsdf, **{"Base Color": (0.055, 0.058, 0.062, 1.0)}, Metallic=0.0, Roughness=0.82)
    mats["tire"] = m

    # 8. Czarne uszczelki, chlapacze i detale
    m, nodes, links, bsdf = new_mat("GTA2_BlackRubber")
    set_bsdf(bsdf, **{"Base Color": (0.035, 0.036, 0.038, 1.0)}, Metallic=0.05, Roughness=0.62)
    mats["rubber"] = m

    # 9. Przyciemniane szkło kabiny
    m, nodes, links, bsdf = new_mat("GTA2_CabGlass")
    set_bsdf(
        bsdf,
        **{"Base Color": (0.05, 0.07, 0.08, 1.0)},
        Metallic=0.15,
        Roughness=0.05,
        IOR=1.50,
        Transmission=0.65,
        Alpha=0.78,
    )
    if hasattr(m, "blend_method"):
        m.blend_method = "BLEND"
    mats["glass"] = m

    # 10. Wnętrze kabiny (fotele, deska, chłodnica)
    m, nodes, links, bsdf = new_mat("GTA2_InteriorDark")
    set_bsdf(bsdf, **{"Base Color": (0.08, 0.08, 0.085, 1.0)}, Metallic=0.1, Roughness=0.72)
    mats["interior"] = m

    # 11. Światła: reflektory, obrysówki, tylne
    m, nodes, links, bsdf = new_mat("GTA2_Headlight")
    set_bsdf(
        bsdf,
        **{"Base Color": (0.95, 0.92, 0.85, 1.0)},
        Roughness=0.08,
        Emission=(1.0, 0.92, 0.76, 1.0),
        **{"Emission Strength": 2.4},
    )
    mats["headlight"] = m

    m, nodes, links, bsdf = new_mat("GTA2_AmberLight")
    set_bsdf(
        bsdf,
        **{"Base Color": (0.95, 0.42, 0.02, 1.0)},
        Roughness=0.14,
        Emission=(1.0, 0.42, 0.02, 1.0),
        **{"Emission Strength": 2.0},
    )
    mats["amber"] = m

    m, nodes, links, bsdf = new_mat("GTA2_RedLight")
    set_bsdf(
        bsdf,
        **{"Base Color": (0.80, 0.04, 0.04, 1.0)},
        Roughness=0.14,
        Emission=(0.95, 0.05, 0.03, 1.0),
        **{"Emission Strength": 2.0},
    )
    mats["red_light"] = m

    # 12. Przewody pneumatyczne (czerwony i niebieski)
    m, nodes, links, bsdf = new_mat("GTA2_AirHoseRed")
    set_bsdf(bsdf, **{"Base Color": (0.65, 0.08, 0.08, 1.0)}, Roughness=0.42)
    mats["hose_red"] = m

    m, nodes, links, bsdf = new_mat("GTA2_AirHoseBlue")
    set_bsdf(bsdf, **{"Base Color": (0.08, 0.25, 0.68, 1.0)}, Roughness=0.42)
    mats["hose_blue"] = m

    return mats


# ==============================================================================
# SILNIK GEOMETRII BMESH
# ==============================================================================
def finish_bmesh_object(bm, name, collection, mat=None, parent=None, location=(0.0, 0.0, 0.0),
                        smooth=True, bevel_width=0.0, bevel_segs=2, angle_deg=34.0):
    bmesh.ops.remove_doubles(bm, verts=list(bm.verts), dist=1e-5)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))

    me = bpy.data.meshes.new(name + "_Mesh")
    bm.to_mesh(me)
    bm.free()

    for poly in me.polygons:
        poly.use_smooth = smooth

    if smooth and hasattr(me, "use_auto_smooth"):
        me.use_auto_smooth = True
        me.auto_smooth_angle = math.radians(angle_deg)

    obj = bpy.data.objects.new(name, me)
    obj.location = location
    collection.objects.link(obj)

    if parent is not None:
        obj.parent = parent

    if mat is not None:
        me.materials.append(mat)

    if bevel_width > 0.0:
        bev = obj.modifiers.new(name="Bevel", type="BEVEL")
        bev.width = bevel_width
        bev.segments = bevel_segs
        bev.limit_method = "ANGLE"
        bev.angle_limit = math.radians(angle_deg)
        bev.miter_outer = "MITER_ARC"
        wn = obj.modifiers.new(name="WeightedNormal", type="WEIGHTED_NORMAL")
        wn.keep_sharp = True

    return obj


def rounded_rect_2d(cx, cy, w, h, r, segs=3):
    hw, hh = w * 0.5, h * 0.5
    r = max(0.0, min(r, hw * 0.92, hh * 0.92))
    if r <= 1e-6:
        return [(cx + hw, cy + hh), (cx - hw, cy + hh), (cx - hw, cy - hh), (cx + hw, cy - hh)]
    pts = []
    corners = [
        (cx + hw - r, cy + hh - r, 0.0, math.pi * 0.5),
        (cx - hw + r, cy + hh - r, math.pi * 0.5, math.pi),
        (cx - hw + r, cy - hh + r, math.pi, math.pi * 1.5),
        (cx + hw - r, cy - hh + r, math.pi * 1.5, math.pi * 2.0),
    ]
    for ox, oy, a0, a1 in corners:
        for i in range(segs + 1):
            a = a0 + (a1 - a0) * (i / segs)
            pts.append((ox + math.cos(a) * r, oy + math.sin(a) * r))
    return pts


def add_loft(bm, section_rings, closed_loop=True, cap_start=True, cap_end=True, mat_index=0):
    if len(section_rings) < 2:
        return
    k = len(section_rings[0])
    bm_rings = [[bm.verts.new(co) for co in ring] for ring in section_rings]
    new_faces = []

    limit = k if closed_loop else k - 1
    for i in range(len(bm_rings) - 1):
        r0, r1 = bm_rings[i], bm_rings[i + 1]
        for j in range(limit):
            jn = (j + 1) % k
            try:
                f = bm.faces.new((r0[j], r0[jn], r1[jn], r1[j]))
                f.material_index = mat_index
                new_faces.append(f)
            except ValueError:
                pass

    if closed_loop and k >= 3:
        caps = []
        if cap_start:
            try:
                f0 = bm.faces.new(list(reversed(bm_rings[0])))
                f0.material_index = mat_index
                caps.append(f0)
            except ValueError:
                pass
        if cap_end:
            try:
                f1 = bm.faces.new(bm_rings[-1])
                f1.material_index = mat_index
                caps.append(f1)
            except ValueError:
                pass
        if caps:
            res = bmesh.ops.triangulate(bm, faces=caps)
            for tf in res.get("faces", []):
                tf.material_index = mat_index


def add_rounded_box(bm, center, size, axis="Y", corner_r=0.02, bevel_end=0.01, segs=3, mat_index=0):
    cx, cy, cz = center
    sx, sy, sz = size
    if axis == "Y":
        half_len = sy * 0.5
        be = min(bevel_end, half_len * 0.35, sx * 0.2, sz * 0.2)
        prof_main = rounded_rect_2d(0.0, 0.0, sx, sz, corner_r, segs)
        rings = []
        if be > 1e-4:
            prof_cap = rounded_rect_2d(0.0, 0.0, sx - 2 * be, sz - 2 * be, max(0.0, corner_r - be), segs)
            rings.append([(cx + u, cy - half_len, cz + v) for u, v in prof_cap])
            rings.append([(cx + u, cy - half_len + be, cz + v) for u, v in prof_main])
            rings.append([(cx + u, cy + half_len - be, cz + v) for u, v in prof_main])
            rings.append([(cx + u, cy + half_len, cz + v) for u, v in prof_cap])
        else:
            rings.append([(cx + u, cy - half_len, cz + v) for u, v in prof_main])
            rings.append([(cx + u, cy + half_len, cz + v) for u, v in prof_main])
        add_loft(bm, rings, True, True, True, mat_index)
    elif axis == "X":
        half_len = sx * 0.5
        be = min(bevel_end, half_len * 0.35, sy * 0.2, sz * 0.2)
        prof_main = rounded_rect_2d(0.0, 0.0, sy, sz, corner_r, segs)
        rings = []
        if be > 1e-4:
            prof_cap = rounded_rect_2d(0.0, 0.0, sy - 2 * be, sz - 2 * be, max(0.0, corner_r - be), segs)
            rings.append([(cx - half_len, cy + u, cz + v) for u, v in prof_cap])
            rings.append([(cx - half_len + be, cy + u, cz + v) for u, v in prof_main])
            rings.append([(cx + half_len - be, cy + u, cz + v) for u, v in prof_main])
            rings.append([(cx + half_len, cy + u, cz + v) for u, v in prof_cap])
        else:
            rings.append([(cx - half_len, cy + u, cz + v) for u, v in prof_main])
            rings.append([(cx + half_len, cy + u, cz + v) for u, v in prof_main])
        add_loft(bm, rings, True, True, True, mat_index)
    else:  # Z
        half_len = sz * 0.5
        be = min(bevel_end, half_len * 0.35, sx * 0.2, sy * 0.2)
        prof_main = rounded_rect_2d(0.0, 0.0, sx, sy, corner_r, segs)
        rings = []
        if be > 1e-4:
            prof_cap = rounded_rect_2d(0.0, 0.0, sx - 2 * be, sy - 2 * be, max(0.0, corner_r - be), segs)
            rings.append([(cx + u, cy + v, cz - half_len) for u, v in prof_cap])
            rings.append([(cx + u, cy + v, cz - half_len + be) for u, v in prof_main])
            rings.append([(cx + u, cy + v, cz + half_len - be) for u, v in prof_main])
            rings.append([(cx + u, cy + v, cz + half_len) for u, v in prof_cap])
        else:
            rings.append([(cx + u, cy + v, cz - half_len) for u, v in prof_main])
            rings.append([(cx + u, cy + v, cz + half_len) for u, v in prof_main])
        add_loft(bm, rings, True, True, True, mat_index)


def add_cylinder(bm, p0, p1, r0, r1=None, segs=20, cap_start=True, cap_end=True, mat_index=0):
    if r1 is None:
        r1 = r0
    v0, v1 = Vector(p0), Vector(p1)
    axis = v1 - v0
    if axis.length < 1e-6:
        return
    t = axis.normalized()
    ref = Vector((0, 0, 1)) if abs(t.z) < 0.92 else Vector((1, 0, 0))
    n = t.cross(ref).normalized()
    b = t.cross(n).normalized()

    ring0, ring1 = [], []
    for i in range(segs):
        a = (2.0 * math.pi * i) / segs
        dir_vec = n * math.cos(a) + b * math.sin(a)
        ring0.append(tuple(v0 + dir_vec * r0))
        ring1.append(tuple(v1 + dir_vec * r1))
    add_loft(bm, [ring0, ring1], True, cap_start, cap_end, mat_index)


def add_tube(bm, points, radii, segs=16, cap_start=True, cap_end=True, hollow_wall=0.0, mat_index=0):
    pts = [Vector(p) for p in points]
    m = len(pts)
    if m < 2:
        return
    if isinstance(radii, (int, float)):
        r_list = [float(radii)] * m
    else:
        r_list = list(radii)

    t_prev = (pts[1] - pts[0]).normalized()
    ref = Vector((0, 0, 1)) if abs(t_prev.z) < 0.92 else Vector((1, 0, 0))
    n = t_prev.cross(ref).normalized()
    b = t_prev.cross(n).normalized()

    frames = []
    for i in range(m):
        if i == 0:
            ti = (pts[1] - pts[0]).normalized()
        elif i == m - 1:
            ti = (pts[-1] - pts[-2]).normalized()
        else:
            d1 = (pts[i] - pts[i - 1]).normalized()
            d2 = (pts[i + 1] - pts[i]).normalized()
            ti = (d1 + d2).normalized() if (d1 + d2).length > 1e-5 else d2

        rot_axis = t_prev.cross(ti)
        if rot_axis.length > 1e-6:
            ang = math.acos(max(-1.0, min(1.0, t_prev.dot(ti))))
            rot = Matrix.Rotation(ang, 3, rot_axis.normalized())
            n = (rot @ n).normalized()
        b = ti.cross(n).normalized()
        n = b.cross(ti).normalized()
        t_prev = ti
        frames.append((pts[i], n.copy(), b.copy(), ti.copy()))

    outer_rings = []
    for i, (origin, ni, bi, _) in enumerate(frames):
        r = r_list[i]
        ring = []
        for j in range(segs):
            a = (2.0 * math.pi * j) / segs
            ring.append(tuple(origin + (ni * math.cos(a) + bi * math.sin(a)) * r))
        outer_rings.append(ring)

    if hollow_wall > 0.0:
        all_rings = list(outer_rings)
        depth_steps = min(m - 1, max(2, m // 2))
        for k_idx in range(m - 1, m - 1 - depth_steps, -1):
            origin, ni, bi, ti = frames[k_idx]
            r_in = max(0.004, r_list[k_idx] - hollow_wall)
            shift = -ti * 0.002 if k_idx == m - 1 else Vector((0, 0, 0))
            ring = []
            for j in range(segs):
                a = (2.0 * math.pi * j) / segs
                ring.append(tuple(origin + shift + (ni * math.cos(a) + bi * math.sin(a)) * r_in))
            all_rings.append(ring)
        add_loft(bm, all_rings, True, cap_start, True, mat_index)
    else:
        add_loft(bm, outer_rings, True, cap_start, cap_end, mat_index)


# ==============================================================================
# KOMPONENTY POJAZDU: GTA 2 TRUCK CAB (PROPORCJE 1.55 : 1)
# ==============================================================================
def build_chassis_and_drivetrain(col, mats, root):
    # 1. Rama nośna z ceowników stalowych (C-Channel) + poprzeczki
    bm = bmesh.new()
    rail_x = 0.43
    y_front, y_rear = -1.84, 1.88
    z_bot, z_top = 0.62, 0.84
    flange_w, thick = 0.085, 0.022

    for side in (-1, 1):
        xo = side * rail_x
        xi = side * (rail_x - flange_w)
        xw = side * (rail_x - thick)
        c_prof = [
            (xo, z_bot),
            (xo, z_top),
            (xi, z_top),
            (xi, z_top - thick),
            (xw, z_top - thick),
            (xw, z_bot + thick),
            (xi, z_bot + thick),
            (xi, z_bot),
        ]
        if side == -1:
            c_prof = list(reversed(c_prof))
        ring_f = [(x, y_front, z) for x, z in c_prof]
        ring_r = [(x, y_rear, z) for x, z in c_prof]
        add_loft(bm, [ring_f, ring_r], True, True, True)

        # Śruby nitowe wzdłuż ramy
        for yb in [y_front + 0.18 * k for k in range(20)]:
            add_cylinder(bm, (xo, yb, 0.78), (xo + side * 0.012, yb, 0.78), 0.012, 0.010, segs=6)
            add_cylinder(bm, (xo, yb, 0.68), (xo + side * 0.012, yb, 0.68), 0.012, 0.010, segs=6)

    # Poprzeczki ramy
    for yc in (-1.70, -1.08, -0.25, 0.55, 1.24, 1.82):
        add_rounded_box(bm, (0.0, yc, 0.73), (0.80, 0.11, 0.17), axis="X", corner_r=0.015, bevel_end=0.005)

    # Blok silnika / skrzyni biegów widoczny pod kabiną
    add_rounded_box(bm, (0.0, -1.15, 0.72), (0.56, 0.72, 0.42), axis="Y", corner_r=0.04, bevel_end=0.02)
    add_rounded_box(bm, (0.0, -0.55, 0.66), (0.38, 0.52, 0.30), axis="Y", corner_r=0.05, bevel_end=0.02)

    # Wał napędowy z przegubami
    add_cylinder(bm, (0.0, -0.30, 0.62), (0.0, 1.06, 0.52), 0.048, 0.048, segs=16)
    add_cylinder(bm, (0.0, -0.28, 0.62), (0.0, -0.18, 0.61), 0.072, 0.072, segs=16)
    add_cylinder(bm, (0.0, 0.96, 0.53), (0.0, 1.06, 0.52), 0.072, 0.072, segs=16)

    # Przednia oś skrętna (Y = -1.08) + resory piórowe
    y_fa = -1.08
    add_rounded_box(bm, (0.0, y_fa, 0.48), (1.84, 0.09, 0.10), axis="X", corner_r=0.015, bevel_end=0.01)
    add_cylinder(bm, (-0.86, y_fa + 0.14, 0.46), (0.86, y_fa + 0.14, 0.46), 0.022, 0.022, segs=12)  # Drążek kierowniczy
    for side in (-1, 1):
        xs = side * 0.43
        # Pióra resorów przednich
        for k in range(4):
            span = 0.46 - k * 0.07
            z_leaf = 0.54 + k * 0.018
            pts = [
                (xs, y_fa - span, z_leaf + 0.05 * (1.0 - k * 0.18)),
                (xs, y_fa, z_leaf),
                (xs, y_fa + span, z_leaf + 0.05 * (1.0 - k * 0.18)),
            ]
            add_tube(bm, pts, 0.022, segs=8)
        # Bębny hamulcowe przednie
        add_cylinder(bm, (side * 0.86, y_fa, 0.50), (side * 1.02, y_fa, 0.50), 0.23, 0.23, segs=24)

    # Tylny most napędowy (Y = +1.24) z dyferencjałem i resorami
    y_ra = 1.24
    add_cylinder(bm, (-0.98, y_ra, 0.50), (0.98, y_ra, 0.50), 0.085, 0.085, segs=20)
    # Gruszka dyferencjału
    add_cylinder(bm, (0.0, y_ra - 0.22, 0.50), (0.0, y_ra + 0.16, 0.50), 0.14, 0.21, segs=24)
    add_cylinder(bm, (0.0, y_ra + 0.16, 0.50), (0.0, y_ra + 0.23, 0.50), 0.21, 0.12, segs=24)
    for side in (-1, 1):
        xs = side * 0.45
        for k in range(5):
            span = 0.50 - k * 0.065
            z_leaf = 0.58 + k * 0.018
            pts = [
                (xs, y_ra - span, z_leaf + 0.04 * (1.0 - k * 0.15)),
                (xs, y_ra, z_leaf),
                (xs, y_ra + span, z_leaf + 0.04 * (1.0 - k * 0.15)),
            ]
            add_tube(bm, pts, 0.026, segs=8)
        # Amortyzatory tylne
        add_cylinder(bm, (side * 0.36, y_ra - 0.16, 0.50), (side * 0.36, y_ra - 0.06, 0.78), 0.032, 0.038, segs=12)

    finish_bmesh_object(bm, "TruckCab_Chassis_Drivetrain", col, mats["chassis"], root, bevel_width=0.004)


def build_single_wheel_mesh(is_front=True, side=1):
    """Buduje kompletne koło (przednie pojedyncze lub tylne bliźniacze) z osią obrotu w (0, 0, 0)."""
    bm = bmesh.new()
    # Indeksy materiałów: 0 = tire, 1 = steel (felga), 2 = chassis (piasta)
    r_outer = 0.50
    r_rim = 0.285
    radial_segs = 36

    tire_offsets = [0.0] if is_front else [-0.165, 0.165]
    for x_off in tire_offsets:
        cx = side * x_off
        w_half = 0.142
        # Profil opony w przekroju (x_local, r) obracany wokół osi X
        profile = [
            (cx - w_half * 0.78, r_rim - 0.01),
            (cx - w_half * 0.96, r_rim + 0.05),
            (cx - w_half * 1.03, 0.395),
            (cx - w_half * 0.92, 0.468),
            (cx - w_half * 0.74, r_outer - 0.012),
            (cx + w_half * 0.74, r_outer - 0.012),
            (cx + w_half * 0.92, 0.468),
            (cx + w_half * 1.03, 0.395),
            (cx + w_half * 0.96, r_rim + 0.05),
            (cx + w_half * 0.78, r_rim - 0.01),
        ]
        rings = []
        for i in range(radial_segs):
            ang = (2.0 * math.pi * i) / radial_segs
            ca, sa = math.cos(ang), math.sin(ang)
            rings.append([(px, r * ca, r * sa) for px, r in profile])
        rings.append(rings[0])
        add_loft(bm, rings, closed_loop=True, cap_start=False, cap_end=False, mat_index=0)

        # Klocki bieżnika 3D na obwodzie opony
        for i in range(radial_segs):
            ang = (2.0 * math.pi * i) / radial_segs
            ca, sa = math.cos(ang), math.sin(ang)
            da = (2.0 * math.pi / radial_segs) * 0.34
            ca1, sa1 = math.cos(ang - da), math.sin(ang - da)
            ca2, sa2 = math.cos(ang + da), math.sin(ang + da)
            for s_lug in (-1, 1):
                x0 = cx + s_lug * 0.018
                x1 = cx + s_lug * (w_half * 0.76)
                if x0 > x1:
                    x0, x1 = x1, x0
                rb, rt = r_outer - 0.016, r_outer + 0.004
                r_in = [
                    (x0, rb * ca1, rb * sa1),
                    (x1, rb * ca1, rb * sa1),
                    (x1, rb * ca2, rb * sa2),
                    (x0, rb * ca2, rb * sa2),
                ]
                r_out = [
                    (x0 + 0.006, rt * ca1, rt * sa1),
                    (x1 - 0.006, rt * ca1, rt * sa1),
                    (x1 - 0.006, rt * ca2, rt * sa2),
                    (x0 + 0.006, rt * ca2, rt * sa2),
                ]
                add_loft(bm, [r_in, r_out], True, False, True, mat_index=0)

    # Felga stalowa + śruby + piasta
    if is_front:
        # Wypukła felga przednia osi skrętnej
        rim_prof = [
            (-side * 0.11, r_rim + 0.008),
            (side * 0.11, r_rim + 0.008),
            (side * 0.115, r_rim - 0.025),
            (side * 0.06, r_rim - 0.045),
            (side * 0.125, 0.185),
            (side * 0.125, 0.105),
            (side * 0.08, 0.095),
            (-side * 0.08, 0.095),
        ]
        if side == -1:
            rim_prof = list(reversed(rim_prof))
        rings = []
        for i in range(radial_segs):
            ang = (2.0 * math.pi * i) / radial_segs
            ca, sa = math.cos(ang), math.sin(ang)
            rings.append([(px, r * ca, r * sa) for px, r in rim_prof])
        rings.append(rings[0])
        add_loft(bm, rings, True, False, False, mat_index=1)

        # Kołpak smarowniczy piasty + 10 nakrętek kół + ciemne wnęki otworów wentylacyjnych
        add_cylinder(bm, (0.0, 0.0, 0.0), (side * 0.155, 0.0, 0.0), 0.102, 0.086, segs=20, mat_index=2)
        add_cylinder(bm, (side * 0.155, 0.0, 0.0), (side * 0.172, 0.0, 0.0), 0.062, 0.052, segs=16, mat_index=1)
        for k in range(10):
            a = (2.0 * math.pi * k) / 10.0
            ly, lz = 0.145 * math.cos(a), 0.145 * math.sin(a)
            add_cylinder(bm, (side * 0.12, ly, lz), (side * 0.144, ly, lz), 0.015, 0.013, segs=6, mat_index=1)
        for k in range(5):
            a = (2.0 * math.pi * k) / 5.0 + 0.31
            hy, hz = 0.215 * math.cos(a), 0.215 * math.sin(a)
            add_cylinder(bm, (side * 0.095, hy, hz), (side * 0.118, hy, hz), 0.028, 0.026, segs=12, mat_index=2)
    else:
        # Wklęsła felga bliźniacza osi napędowej + wystająca piasta planetarna
        rim_prof = [
            (-side * 0.28, r_rim + 0.008),
            (side * 0.28, r_rim + 0.008),
            (side * 0.285, r_rim - 0.028),
            (side * 0.06, 0.215),
            (side * 0.05, 0.115),
            (-side * 0.08, 0.115),
        ]
        if side == -1:
            rim_prof = list(reversed(rim_prof))
        rings = []
        for i in range(radial_segs):
            ang = (2.0 * math.pi * i) / radial_segs
            ca, sa = math.cos(ang), math.sin(ang)
            rings.append([(px, r * ca, r * sa) for px, r in rim_prof])
        rings.append(rings[0])
        add_loft(bm, rings, True, False, False, mat_index=1)

        # Ciężka piasta napędowa ze śrubami
        add_cylinder(bm, (0.0, 0.0, 0.0), (side * 0.245, 0.0, 0.0), 0.125, 0.112, segs=20, mat_index=2)
        for k in range(10):
            a = (2.0 * math.pi * k) / 10.0
            ly, lz = 0.155 * math.cos(a), 0.155 * math.sin(a)
            add_cylinder(bm, (side * 0.05, ly, lz), (side * 0.082, ly, lz), 0.016, 0.014, segs=6, mat_index=1)
            by, bz = 0.082 * math.cos(a), 0.082 * math.sin(a)
            add_cylinder(bm, (side * 0.245, by, bz), (side * 0.258, by, bz), 0.011, 0.010, segs=6, mat_index=1)

    return bm


def build_all_wheels(col, mats, root):
    configs = [
        ("Wheel_FL", True, -1, (-1.06, -1.08, 0.50)),
        ("Wheel_FR", True,  1, ( 1.06, -1.08, 0.50)),
        ("Wheel_RL_Dual", False, -1, (-0.93, 1.24, 0.50)),
        ("Wheel_RR_Dual", False,  1, ( 0.93, 1.24, 0.50)),
    ]
    for w_name, is_front, side, loc in configs:
        bm = build_single_wheel_mesh(is_front=is_front, side=side)
        obj = finish_bmesh_object(bm, w_name, col, None, root, location=loc, smooth=True, bevel_width=0.0)
        obj.data.materials.append(mats["tire"])
        obj.data.materials.append(mats["steel"])
        obj.data.materials.append(mats["chassis"])


def build_front_bumper_hood_and_fenders(col, mats, root):
    # ------------------------------------------------------------------
    # 1. Przedni masywny zderzak stalowy (Y = -1.94 do -1.73)
    # ------------------------------------------------------------------
    bm_bmp = bmesh.new()
    # Główna belka zderzaka z lekkim podcięciem narożników
    bmp_sections = []
    x_stations = [-1.24, -1.16, -0.50, 0.50, 1.16, 1.24]
    y_offsets = [0.06, 0.0, 0.0, 0.0, 0.0, 0.06]
    for xs, yo in zip(x_stations, y_offsets):
        y_f = -1.94 + yo
        y_b = -1.73
        ring = [
            (xs, y_b, 0.35),
            (xs, y_f + 0.025, 0.35),
            (xs, y_f, 0.38),
            (xs, y_f, 0.63),
            (xs, y_f + 0.025, 0.66),
            (xs, y_b, 0.66),
            (xs, y_b, 0.61),
            (xs, y_b - 0.04, 0.61),
            (xs, y_b - 0.04, 0.40),
            (xs, y_b, 0.40),
        ]
        bmp_sections.append(ring)
    add_loft(bm_bmp, bmp_sections, True, True, True, mat_index=0)

    # Dwa ciemne prostokątne wloty powietrza w zderzaku + śruby mocujące
    for side in (-1, 1):
        add_rounded_box(bm_bmp, (side * 0.21, -1.925, 0.505), (0.28, 0.06, 0.13), axis="Y",
                        corner_r=0.015, bevel_end=0.005, mat_index=1)
        for xb in (side * 0.58, side * 0.98):
            for zb in (0.43, 0.58):
                add_cylinder(bm_bmp, (xb, -1.94, zb), (xb, -1.954, zb), 0.014, 0.012, segs=6, mat_index=0)

    obj_bmp = finish_bmesh_object(bm_bmp, "TruckCab_Bumper_Front", col, None, root, bevel_width=0.006)
    obj_bmp.data.materials.append(mats["steel"])
    obj_bmp.data.materials.append(mats["chassis"])

    # ------------------------------------------------------------------
    # 2. Krótka ścięta maska Snub-Nose / Bulldog (Y = -1.73 do -1.22 = 0.51 m!)
    # ------------------------------------------------------------------
    bm_hood = bmesh.new()
    hood_rings = []
    n_steps = 10
    for i in range(n_steps + 1):
        t = i / n_steps
        y = -1.73 + t * 0.51
        hw = 0.51 + (0.93 - 0.51) * (t ** 0.88)      # Poszerza się ku podszybiu jak w spricie
        z_top = 1.53 + (1.68 - 1.53) * (t ** 0.78)
        z_side_bot = 0.68 + (1.10 - 0.68) * (t ** 1.15)
        r_sh = 0.13
        ridge_h = 0.026 * (1.0 - 0.25 * t)

        pts = []
        # Lewy bok od dołu do góry
        pts.append((-hw, y, z_side_bot))
        pts.append((-hw, y, z_top - r_sh))
        # Lewy zaokrąglony bark maski
        for k in range(5):
            a = math.pi - (math.pi * 0.46) * (k / 4.0)
            px = (-hw + r_sh) + math.cos(a) * r_sh
            pz = (z_top - r_sh) + math.sin(a) * r_sh
            pts.append((px, y, pz))
        # Centralny grzbiet maski (charakterystyczna jasna kreska na masce w spricie GTA 2)
        pts.append((-0.055, y, z_top + 0.008))
        pts.append((-0.032, y, z_top + ridge_h))
        pts.append(( 0.032, y, z_top + ridge_h))
        pts.append(( 0.055, y, z_top + 0.008))
        # Prawy zaokrąglony bark maski
        for k in range(5):
            a = (math.pi * 0.54) - (math.pi * 0.46) * (k / 4.0)
            px = (hw - r_sh) + math.cos(a) * r_sh
            pz = (z_top - r_sh) + math.sin(a) * r_sh
            pts.append((px, y, pz))
        pts.append((hw, y, z_top - r_sh))
        pts.append((hw, y, z_side_bot))
        hood_rings.append(pts)

    add_loft(bm_hood, hood_rings, True, True, True, mat_index=0)

    # Boczne skrzela wentylacyjne na masce (4 na stronę)
    for side in (-1, 1):
        for k in range(4):
            yl = -1.56 + k * 0.068
            t_loc = (yl - (-1.73)) / 0.51
            xl = side * (0.51 + (0.93 - 0.51) * (t_loc ** 0.88))
            add_rounded_box(bm_hood, (xl, yl, 1.33), (0.035, 0.034, 0.14), axis="X",
                            corner_r=0.008, bevel_end=0.004, mat_index=1)

    obj_hood = finish_bmesh_object(bm_hood, "TruckCab_SnubHood", col, None, root, bevel_width=0.005)
    obj_hood.data.materials.append(mats["paint"])
    obj_hood.data.materials.append(mats["chassis"])

    # ------------------------------------------------------------------
    # 3. Chromowany 4-sekcyjny Grill + Chłodnica
    # ------------------------------------------------------------------
    bm_gr = bmesh.new()
    # Tylna ciemna płyta chłodnicy
    add_rounded_box(bm_gr, (0.0, -1.732, 1.09), (0.86, 0.04, 0.76), axis="Y",
                    corner_r=0.04, bevel_end=0.005, mat_index=1)
    # Zewnętrzna chromowana rama grilla
    outer_pts = rounded_rect_2d(0.0, 1.09, 0.92, 0.82, 0.065, segs=4)
    inner_pts = rounded_rect_2d(0.0, 1.09, 0.78, 0.68, 0.035, segs=4)
    n_g = len(outer_pts)
    for i in range(n_g):
        ni = (i + 1) % n_g
        uo0, vo0 = outer_pts[i]
        uo1, vo1 = outer_pts[ni]
        ui0, vi0 = inner_pts[i]
        ui1, vi1 = inner_pts[ni]
        quad_b = [(uo0, -1.725, vo0), (uo1, -1.725, vo1), (ui1, -1.725, vi1), (ui0, -1.725, vi0)]
        quad_f = [(uo0, -1.768, vo0), (uo1, -1.768, vo1), (ui1, -1.768, vi1), (ui0, -1.768, vi0)]
        add_loft(bm_gr, [quad_b, quad_f], True, True, True, mat_index=0)

    # Centralna pionowa i pozioma listwa dzieląca (styl Bulldog / Kenworth)
    add_rounded_box(bm_gr, (0.0, -1.752, 1.09), (0.055, 0.045, 0.72), axis="Y", corner_r=0.01, mat_index=0)
    add_rounded_box(bm_gr, (0.0, -1.748, 1.08), (0.80, 0.036, 0.045), axis="Y", corner_r=0.008, mat_index=0)
    # Emblemat na szczycie grilla
    add_rounded_box(bm_gr, (0.0, -1.772, 1.455), (0.075, 0.025, 0.085), axis="Y", corner_r=0.012, mat_index=0)
    # Poziome żebra grilla
    for k in range(13):
        zg = 0.79 + k * 0.049
        if abs(zg - 1.08) < 0.025:
            continue
        add_rounded_box(bm_gr, (0.0, -1.742, zg), (0.77, 0.022, 0.016), axis="Y", corner_r=0.003, mat_index=0)

    obj_gr = finish_bmesh_object(bm_gr, "TruckCab_Grille", col, None, root, bevel_width=0.003)
    obj_gr.data.materials.append(mats["chrome"])
    obj_gr.data.materials.append(mats["interior"])

    # ------------------------------------------------------------------
    # 4. Szerokie przednie błotniki z podwójnymi reflektorami i kierunkowskazami
    # ------------------------------------------------------------------
    bm_fend = bmesh.new()
    y_fa, z_fa = -1.08, 0.50
    r_in, r_out = 0.565, 0.645

    for side in (-1, 1):
        # Profil łuku nadkola w płaszczyźnie (Y, Z)
        arch_in = [(-1.72, 0.67)]
        arch_out = [(-1.72, 1.08), (-1.48, 1.12)]
        for k in range(13):
            ang = math.radians(162.0 - (146.0 * k / 12.0))  # Od przodu (-Y) przez górę (+Z) do tyłu (+Y)
            yy_in = y_fa - math.cos(ang) * r_in
            zz_in = z_fa + math.sin(ang) * r_in
            arch_in.append((yy_in, max(0.55, zz_in)))

            yy_out = y_fa - math.cos(ang) * r_out
            zz_out = min(1.14, z_fa + math.sin(ang) * r_out)
            arch_out.append((yy_out, max(0.56, zz_out)))

        poly_yz = arch_in + list(reversed(arch_out))
        x_i = side * 0.48
        x_o = side * 1.225
        if side == -1:
            poly_yz = list(reversed(poly_yz))
        ring_i = [(x_i, y, z) for y, z in poly_yz]
        ring_o = [(x_o, y, z) for y, z in poly_yz]
        add_loft(bm_fend, [ring_i, ring_o], True, True, True, mat_index=0)

        # Wewnętrzna czarna ścianka nadkola osłaniająca komorę silnika
        liner_ring_a = [(side * 0.50, y, z) for y, z in arch_in] + [(side * 0.50, -1.08, 0.55)]
        liner_ring_b = [(side * 0.53, y, z) for y, z in arch_in] + [(side * 0.53, -1.08, 0.55)]
        if side == -1:
            liner_ring_a = list(reversed(liner_ring_a))
            liner_ring_b = list(reversed(liner_ring_b))
        add_loft(bm_fend, [liner_ring_a, liner_ring_b], True, True, True, mat_index=4)

        # Zewnętrzny rant poszerzający nadkole (Fender Flare)
        flare_pts = []
        for k in range(15):
            ang = math.radians(168.0 - (154.0 * k / 14.0))
            yy = y_fa - math.cos(ang) * (r_in + 0.03)
            zz = max(0.56, z_fa + math.sin(ang) * (r_in + 0.03))
            flare_pts.append((side * 1.225, yy, zz))
        add_tube(bm_fend, flare_pts, 0.026, segs=10, mat_index=0)

        # Chromowana oprawa podwójnych reflektorów na froncie błotnika
        cx_pod = side * 0.88
        add_rounded_box(bm_fend, (cx_pod, -1.725, 0.865), (0.48, 0.055, 0.22), axis="Y",
                        corner_r=0.04, bevel_end=0.008, mat_index=1)
        add_rounded_box(bm_fend, (cx_pod, -1.742, 0.865), (0.43, 0.03, 0.175), axis="Y",
                        corner_r=0.03, bevel_end=0.004, mat_index=4)
        for dx in (-0.11, 0.11):
            lx = cx_pod + dx
            # Chromowany pierścień reflektora + klosz świecący
            add_cylinder(bm_fend, (lx, -1.73, 0.865), (lx, -1.762, 0.865), 0.078, 0.074, segs=20, mat_index=1)
            add_cylinder(bm_fend, (lx, -1.758, 0.865), (lx, -1.772, 0.865), 0.064, 0.048, segs=20, mat_index=2)

        # Boczny pomarańczowy kierunkowskaz na błotniku
        add_rounded_box(bm_fend, (side * 1.228, -1.54, 0.90), (0.028, 0.085, 0.058), axis="X",
                        corner_r=0.01, mat_index=1)
        add_rounded_box(bm_fend, (side * 1.236, -1.54, 0.90), (0.022, 0.068, 0.042), axis="X",
                        corner_r=0.008, mat_index=3)

    obj_fend = finish_bmesh_object(bm_fend, "TruckCab_FrontFenders_Lights", col, None, root, bevel_width=0.004)
    obj_fend.data.materials.append(mats["paint"])
    obj_fend.data.materials.append(mats["chrome"])
    obj_fend.data.materials.append(mats["headlight"])
    obj_fend.data.materials.append(mats["amber"])
    obj_fend.data.materials.append(mats["rubber"])


def build_cab_and_interior(col, mats, root):
    # Mat indices: 0 = paint, 1 = rubber (uszczelki), 2 = glass, 3 = interior, 4 = chrome, 5 = amber
    bm = bmesh.new()

    # ------------------------------------------------------------------
    # 1. Dolna bryła kabiny (Z = 0.84 do 1.68) z podcięciem nad przednim nadkolem
    # ------------------------------------------------------------------
    y_stations = [-1.22, -1.16, -0.64, -0.52, 0.18, 0.24]
    z_bottoms  = [ 1.11,  1.11,  1.11,  0.84, 0.84, 0.84]
    x_widths   = [ 1.92,  2.08,  2.08,  2.08, 2.08, 1.96]

    lower_rings = []
    for ys, zb, xw in zip(y_stations, z_bottoms, x_widths):
        hw = xw * 0.5
        zt = 1.685
        r_c = 0.045
        ring = [
            (-hw + r_c, ys, zb),
            ( hw - r_c, ys, zb),
            ( hw, ys, zb + r_c),
            ( hw, ys, zt),
            (-hw, ys, zt),
            (-hw, ys, zb + r_c),
        ]
        lower_rings.append(ring)
    add_loft(bm, lower_rings, True, True, True, mat_index=0)

    # Pionowe przetłoczenia na tylnej ścianie kabiny (Y = +0.24)
    for xr in (-0.58, 0.0, 0.58):
        add_rounded_box(bm, (xr, 0.244, 1.26), (0.075, 0.024, 0.66), axis="Y", corner_r=0.015, mat_index=0)

    # Szczeliny drzwi, klamki kasetowe i pionowe chromowane poręcze za drzwiami
    for side in (-1, 1):
        xd = side * 1.042
        # Dolna i boczne linie podziału drzwi
        add_rounded_box(bm, (xd, -0.62, 0.90), (0.012, 0.82, 0.012), axis="X", corner_r=0.002, mat_index=1)
        add_rounded_box(bm, (xd, -0.21, 1.28), (0.012, 0.012, 0.76), axis="X", corner_r=0.002, mat_index=1)
        # Wnęka i chromowana klamka drzwi
        add_rounded_box(bm, (xd, -0.32, 1.44), (0.018, 0.13, 0.065), axis="X", corner_r=0.012, mat_index=1)
        add_rounded_box(bm, (xd + side * 0.014, -0.32, 1.45), (0.022, 0.105, 0.026), axis="X", corner_r=0.006, mat_index=4)
        # Poręcz wejściowa za drzwiami
        grab_pts = [
            (side * 1.03, -0.11, 1.12),
            (side * 1.075, -0.11, 1.15),
            (side * 1.075, -0.11, 1.66),
            (side * 1.03, -0.11, 1.69),
        ]
        add_tube(bm, grab_pts, 0.014, segs=10, mat_index=4)

    # ------------------------------------------------------------------
    # 2. Górna część kabiny (Słupki, dzielona szyba przednia, okna boczne i tylne)
    # ------------------------------------------------------------------
    def cab_pt(ux, uy, uz):
        """Mapuje znormalizowane współrzędne [-1..1, 0..1, 0..1] na pochyloną bryłę kabiny."""
        z = 1.68 + uz * (2.34 - 1.68)
        y_front = -1.22 + uz * (-1.04 - (-1.22))
        y_back = 0.24 - uz * 0.01
        y = y_front + uy * (y_back - y_front)
        hw = 1.04 - uz * (1.04 - 0.97)
        x = ux * hw
        return Vector((x, y, z))

    def add_cab_quad_prism(ux0, ux1, uy0, uy1, uz0, uz1, mat_idx=0):
        b0 = [cab_pt(ux0, uy0, uz0), cab_pt(ux1, uy0, uz0), cab_pt(ux1, uy1, uz0), cab_pt(ux0, uy1, uz0)]
        b1 = [cab_pt(ux0, uy0, uz1), cab_pt(ux1, uy0, uz1), cab_pt(ux1, uy1, uz1), cab_pt(ux0, uy1, uz1)]
        add_loft(bm, [[tuple(p) for p in b0], [tuple(p) for p in b1]], True, True, True, mat_index=mat_idx)

    # Dolne i górne obramowanie okien dookoła kabiny
    add_cab_quad_prism(-1.0,  1.0, 0.0,  0.08, 0.0,  0.10, 0)   # Podszybie przednie
    add_cab_quad_prism(-1.0,  1.0, 0.0,  0.08, 0.90, 1.00, 0)   # Nadszybie przednie
    add_cab_quad_prism(-1.0,  1.0, 0.92, 1.00, 0.0,  0.14, 0)   # Dolna belka tylnego okna
    add_cab_quad_prism(-1.0,  1.0, 0.92, 1.00, 0.84, 1.00, 0)   # Górna belka tylnego okna

    # Centralny słupek dzielonej szyby przedniej + słupki A, B, C
    add_cab_quad_prism(-0.042, 0.042, 0.0, 0.07, 0.08, 0.92, 0)
    for s in (-1, 1):
        ux_out, ux_in = (s * 1.0, s * 0.90) if s > 0 else (-1.0, -0.90)
        if ux_out > ux_in:
            ux_in, ux_out = ux_in, ux_out
        else:
            ux_in, ux_out = ux_out, ux_in
        # Słupek A
        add_cab_quad_prism(ux_in, ux_out, 0.0, 0.09, 0.0, 1.0, 0)
        # Dolna i górna ramka drzwi
        add_cab_quad_prism(ux_in, ux_out, 0.08, 0.70, 0.0, 0.09, 0)
        add_cab_quad_prism(ux_in, ux_out, 0.08, 0.70, 0.88, 1.0, 0)
        # Słupek trójkątnego wywietrznika drzwi (vent window bar)
        add_cab_quad_prism(ux_in, ux_out, 0.22, 0.25, 0.08, 0.90, 1)
        # Szeroki tylny słupek C z przetłoczeniem (jak w renderze 3/4)
        add_cab_quad_prism(ux_in, ux_out, 0.68, 1.00, 0.0, 1.0, 0)
        # Przetłoczenie boczne na słupku C
        ux_stamp_i = s * 0.985
        ux_stamp_o = s * 1.008
        lo, hi = min(ux_stamp_i, ux_stamp_o), max(ux_stamp_i, ux_stamp_o)
        add_cab_quad_prism(lo, hi, 0.77, 0.90, 0.24, 0.72, 0)
        # Boki tylnej ściany wokół tylnej szyby
        tx0, tx1 = min(s * 0.48, s * 1.0), max(s * 0.48, s * 1.0)
        add_cab_quad_prism(tx0, tx1, 0.92, 1.00, 0.12, 0.86, 0)

    # Czarne gumowe uszczelki + Szyby (dzielona przednia, boczne, tylna)
    # Przednia lewa i prawa szyba
    for s in (-1, 1):
        xa, xb = (-0.90, -0.04) if s < 0 else (0.04, 0.90)
        add_cab_quad_prism(xa, xb, 0.012, 0.030, 0.09, 0.91, 1)          # Uszczelka zewnętrzna
        add_cab_quad_prism(xa + 0.025, xb - 0.025, 0.022, 0.038, 0.115, 0.885, 2)  # Tafla szkła

        # Szyby boczne (trójkątna uchylna + główna opuszczana)
        sx0, sx1 = min(s * 0.94, s * 0.975), max(s * 0.94, s * 0.975)
        add_cab_quad_prism(sx0, sx1, 0.09, 0.22, 0.09, 0.88, 2)
        add_cab_quad_prism(sx0, sx1, 0.25, 0.68, 0.09, 0.88, 2)

    # Tylna szyba z uszczelką
    add_cab_quad_prism(-0.48, 0.48, 0.945, 0.985, 0.14, 0.84, 1)
    add_cab_quad_prism(-0.45, 0.45, 0.955, 0.975, 0.17, 0.81, 2)

    # Dwie wycieraczki przedniej szyby
    for s in (-1, 1):
        wx = s * 0.46 - 0.12
        p_base = cab_pt(wx / 1.04, 0.0, 0.06) + Vector((0, -0.025, 0))
        p_tip = cab_pt((wx + 0.24) / 1.00, 0.0, 0.42) + Vector((0, -0.022, 0))
        add_cylinder(bm, p_base + Vector((0, 0.03, 0)), p_base - Vector((0, 0.015, 0)), 0.018, 0.014, segs=10, mat_index=1)
        add_tube(bm, [p_base, p_tip], 0.007, segs=8, mat_index=1)
        b_dir = (cab_pt((wx + 0.24) / 1.00, 0.0, 0.68) - cab_pt((wx + 0.24) / 1.00, 0.0, 0.16)).normalized()
        add_tube(bm, [p_tip - b_dir * 0.18, p_tip + b_dir * 0.18], 0.009, segs=6, mat_index=1)

    # ------------------------------------------------------------------
    # 3. Wypukły dach kabiny z rynienką + wywietrzniki sprite'a + światła + trąbki
    # ------------------------------------------------------------------
    roof_rings = []
    ny_r, nx_r = 10, 12
    for iy in range(ny_r + 1):
        ty = iy / ny_r
        yr = -1.06 + ty * (0.25 - (-1.06))
        arch_y = math.sin(ty * math.pi) * 0.035
        ring = []
        # Górny profil dachu od lewej do prawej
        for ix in range(nx_r + 1):
            tx = -1.0 + 2.0 * (ix / nx_r)
            xr = tx * 0.985
            arch_x = (1.0 - tx * tx) * 0.055
            zr = 2.34 + arch_x + arch_y
            ring.append((xr, yr, zr))
        # Dolny brzeg dachu (rynienka ociekowa) od prawej do lewej
        ring.append(( 0.995, yr, 2.332))
        ring.append((-0.995, yr, 2.332))
        roof_rings.append(ring)
    add_loft(bm, roof_rings, True, True, True, mat_index=0)

    # Dwa niskoprofilowe prostokątne luki dachowe widoczne z góry na oryginalnym spricie GTA 2!
    for side in (-1, 1):
        add_rounded_box(bm, (side * 0.40, -0.44, 2.415), (0.34, 0.42, 0.032), axis="Y",
                        corner_r=0.03, bevel_end=0.008, mat_index=0)

    # Trzy pomarańczowe światła obrysowe (Torpedo Cab Marker Lights) na środku dachu
    for xm in (-0.22, 0.0, 0.22):
        zm = 2.405 - abs(xm) * 0.02
        add_cylinder(bm, (xm, -0.78, zm), (xm, -0.95, zm), 0.016, 0.028, segs=14, mat_index=4)
        add_cylinder(bm, (xm, -0.95, zm), (xm, -0.985, zm), 0.026, 0.010, segs=14, mat_index=5)

    # Dwie chromowane trąbki pneumatyczne (Air Horns) po bokach dachu
    for side in (-1, 1):
        xh = side * 0.64
        zh = 2.435
        horn_pts = [
            (xh, -0.48, zh),
            (xh, -0.53, zh),
            (xh, -0.68, zh),
            (xh, -0.84, zh + 0.006),
            (xh, -0.96, zh + 0.012),
        ]
        horn_r = [0.044, 0.020, 0.024, 0.042, 0.068]
        add_tube(bm, horn_pts, horn_r, segs=18, cap_start=True, hollow_wall=0.007, mat_index=4)
        # Wsporniki trąbek do dachu
        add_cylinder(bm, (xh, -0.51, zh - 0.06), (xh, -0.51, zh), 0.016, 0.014, segs=10, mat_index=4)
        add_cylinder(bm, (xh, -0.86, zh - 0.06), (xh, -0.86, zh + 0.005), 0.012, 0.010, segs=10, mat_index=4)

    # ------------------------------------------------------------------
    # 4. Wnętrze kabiny (deska rozdzielcza, kierownica, lewarek, dwa fotele)
    # ------------------------------------------------------------------
    # Ciemna podłoga i tylna tapicerka wewnątrz
    add_rounded_box(bm, (0.0, -0.48, 1.16), (1.88, 1.34, 0.08), axis="Y", corner_r=0.02, mat_index=3)
    add_rounded_box(bm, (0.0, -1.04, 1.52), (1.84, 0.28, 0.34), axis="X", corner_r=0.04, mat_index=3)
    # Kolumna kierownicy i koło kierownicy (po lewej stronie X = -0.48)
    add_cylinder(bm, (-0.48, -1.00, 1.48), (-0.48, -0.76, 1.69), 0.026, 0.022, segs=12, mat_index=3)
    sw_center = Vector((-0.48, -0.76, 1.69))
    sw_n = Vector((0.0, 0.72, 0.69)).normalized()
    sw_u = Vector((1.0, 0.0, 0.0))
    sw_v = sw_n.cross(sw_u).normalized()
    sw_pts = []
    for k in range(25):
        a = (2.0 * math.pi * k) / 24.0
        sw_pts.append(sw_center + (sw_u * math.cos(a) + sw_v * math.sin(a)) * 0.21)
    add_tube(bm, sw_pts, 0.016, segs=10, cap_start=False, cap_end=False, mat_index=1)
    # Fotele kierowcy i pasażera
    for side in (-1, 1):
        xs = side * 0.48
        add_rounded_box(bm, (xs, -0.34, 1.34), (0.46, 0.46, 0.12), axis="Y", corner_r=0.03, mat_index=3)
        add_rounded_box(bm, (xs, -0.14, 1.66), (0.44, 0.11, 0.56), axis="Y", corner_r=0.04, mat_index=3)

    obj_cab = finish_bmesh_object(bm, "TruckCab_MainBody_And_Interior", col, None, root, bevel_width=0.004)
    obj_cab.data.materials.append(mats["paint"])
    obj_cab.data.materials.append(mats["rubber"])
    obj_cab.data.materials.append(mats["glass"])
    obj_cab.data.materials.append(mats["interior"])
    obj_cab.data.materials.append(mats["chrome"])
    obj_cab.data.materials.append(mats["amber"])


def build_west_coast_mirrors(col, mats, root):
    bm = bmesh.new()
    # Mat indices: 0 = chrome, 1 = rubber, 2 = mirror reflective (chrome)
    for side in (-1, 1):
        x_door = side * 1.00
        x_out = side * 1.22
        # Górne i dolne ramię rurowe C-Loop
        top_loop = [
            (x_door, -0.92, 2.20),
            (x_out,  -0.91, 2.20),
            (x_out,  -0.91, 1.68),
            (x_door, -0.84, 1.66),
        ]
        add_tube(bm, top_loop, 0.011, segs=10, mat_index=0)
        # Ukośny zastrzał stabilizujący
        brace = [(x_door, -0.68, 1.70), (x_out, -0.91, 1.72)]
        add_tube(bm, brace, 0.009, segs=8, mat_index=0)

        # Prostokątna obudowa głównego lustra + tafla lustrzana od tyłu (+Y)
        add_rounded_box(bm, (x_out, -0.91, 1.97), (0.095, 0.036, 0.38), axis="Y",
                        corner_r=0.015, bevel_end=0.006, mat_index=0)
        add_rounded_box(bm, (x_out, -0.890, 1.97), (0.082, 0.010, 0.35), axis="Y",
                        corner_r=0.010, mat_index=1)
        add_rounded_box(bm, (x_out, -0.885, 1.97), (0.074, 0.008, 0.335), axis="Y",
                        corner_r=0.008, mat_index=0)

        # Dolne okrągłe lusterko martwego pola (Convex Spotter Mirror)
        add_cylinder(bm, (x_out, -0.92, 1.72), (x_out, -0.89, 1.72), 0.058, 0.062, segs=18, mat_index=0)
        add_cylinder(bm, (x_out, -0.89, 1.72), (x_out, -0.882, 1.72), 0.056, 0.048, segs=18, mat_index=1)

    obj_mir = finish_bmesh_object(bm, "TruckCab_Mirrors", col, None, root, bevel_width=0.0)
    obj_mir.data.materials.append(mats["chrome"])
    obj_mir.data.materials.append(mats["rubber"])


def build_tanks_steps_exhausts_and_catwalk(col, mats, root):
    # ------------------------------------------------------------------
    # 1. Cylindryczne baki paliwa + stopnie wejściowe + pomost roboczy
    # ------------------------------------------------------------------
    bm_eq = bmesh.new()
    # Mat indices: 0 = aluminum, 1 = chassis/straps, 2 = chrome
    for side in (-1, 1):
        # Skrzynka akumulatorów / dwupoziomowe stopnie pod drzwiami (Y = -0.46 do -0.12)
        add_rounded_box(bm_eq, (side * 0.84, -0.29, 0.68), (0.44, 0.32, 0.28), axis="Y",
                        corner_r=0.02, bevel_end=0.01, mat_index=1)
        # Dolny i górny ryflowany stopień aluminiowy
        add_rounded_box(bm_eq, (side * 0.96, -0.29, 0.52), (0.28, 0.34, 0.035), axis="Y",
                        corner_r=0.008, mat_index=0)
        add_rounded_box(bm_eq, (side * 0.92, -0.29, 0.78), (0.26, 0.34, 0.035), axis="Y",
                        corner_r=0.008, mat_index=0)

        # Cylindryczny aluminiowy bak paliwa (Y = -0.06 do +0.62, R = 0.265 m)
        xt, zt = side * 0.85, 0.67
        tank_pts = [
            (xt, -0.08, zt),
            (xt, -0.03, zt),
            (xt,  0.57, zt),
            (xt,  0.62, zt),
        ]
        tank_r = [0.215, 0.265, 0.265, 0.215]
        add_tube(bm_eq, tank_pts, tank_r, segs=28, cap_start=True, cap_end=True, mat_index=0)

        # Dwie stalowe obejmy mocujące bak do ramy
        for ys in (0.11, 0.43):
            add_cylinder(bm_eq, (xt, ys - 0.022, zt), (xt, ys + 0.022, zt), 0.273, 0.273, segs=28, mat_index=1)
            add_rounded_box(bm_eq, (side * 0.62, ys, zt), (0.36, 0.05, 0.48), axis="Y", corner_r=0.01, mat_index=1)

        # Wlew paliwa i chromowany korek na górze baku
        cap_dir = Vector((side * 0.12, 0.0, 0.18)).normalized()
        p_neck0 = Vector((xt, 0.27, zt)) + cap_dir * 0.23
        p_neck1 = p_neck0 + cap_dir * 0.055
        add_cylinder(bm_eq, p_neck0, p_neck1, 0.038, 0.038, segs=16, mat_index=0)
        add_cylinder(bm_eq, p_neck1, p_neck1 + cap_dir * 0.022, 0.046, 0.044, segs=16, mat_index=2)

    # Aluminiowy pomost roboczy (Catwalk) za kabiną (Y = +0.26 do +0.80)
    add_rounded_box(bm_eq, (0.0, 0.53, 0.855), (0.94, 0.52, 0.032), axis="Y", corner_r=0.01, mat_index=0)
    for k in range(8):
        yr = 0.31 + k * 0.062
        add_rounded_box(bm_eq, (0.0, yr, 0.874), (0.88, 0.016, 0.010), axis="X", corner_r=0.002, mat_index=0)

    obj_eq = finish_bmesh_object(bm_eq, "TruckCab_FuelTanks_Steps_Catwalk", col, None, root, bevel_width=0.003)
    obj_eq.data.materials.append(mats["aluminum"])
    obj_eq.data.materials.append(mats["chassis"])
    obj_eq.data.materials.append(mats["chrome"])

    # ------------------------------------------------------------------
    # 2. Podwójne pionowe kominy wydechowe z perforowanymi osłonami (Y = +0.35)
    # ------------------------------------------------------------------
    bm_ex = bmesh.new()
    # Mat indices: 0 = chrome, 1 = perforated muffler, 2 = chassis
    for side in (-1, 1):
        xe = side * 0.96
        ye = 0.35
        # Dolna rura doprowadzająca spaliny spod ramy
        lower_pipe = [
            (side * 0.38, 0.05, 0.56),
            (side * 0.68, 0.22, 0.56),
            (xe - side * 0.06, ye, 0.60),
            (xe, ye, 0.72),
            (xe, ye, 0.94),
        ]
        add_tube(bm_ex, lower_pipe, 0.052, segs=16, mat_index=2)

        # Perforowana osłona termiczna tłumika (Z = 0.92 do 2.16)
        add_cylinder(bm_ex, (xe, ye, 0.92), (xe, ye, 2.16), 0.092, 0.092, segs=24, mat_index=1)
        # Chromowane obejmy na krańcach osłony + wspornik do tylnej ściany kabiny
        for zc in (0.95, 2.13):
            add_cylinder(bm_ex, (xe, ye, zc - 0.018), (xe, ye, zc + 0.018), 0.098, 0.098, segs=24, mat_index=0)
        add_rounded_box(bm_ex, (xe - side * 0.04, 0.29, 1.98), (0.12, 0.12, 0.04), axis="Y", corner_r=0.008, mat_index=0)

        # Górna chromowana rura wydechowa z wygiętą końcówką (Turnout Stack Tip)
        upper_stack = [
            (xe, ye, 2.14),
            (xe, ye, 2.54),
            (xe + side * 0.015, ye + 0.025, 2.66),
            (xe + side * 0.055, ye + 0.085, 2.75),
            (xe + side * 0.105, ye + 0.155, 2.81),
        ]
        add_tube(bm_ex, upper_stack, 0.060, segs=20, cap_start=False, hollow_wall=0.008, mat_index=0)

    obj_ex = finish_bmesh_object(bm_ex, "TruckCab_ExhaustStacks", col, None, root, bevel_width=0.0)
    obj_ex.data.materials.append(mats["chrome"])
    obj_ex.data.materials.append(mats["muffler"])
    obj_ex.data.materials.append(mats["chassis"])

    # ------------------------------------------------------------------
    # 3. Spiralne przewody pneumatyczne naczepy (czerwony i niebieski) za kabiną
    # ------------------------------------------------------------------
    bm_air = bmesh.new()
    # Mat indices: 0 = chrome, 1 = hose_red, 2 = hose_blue
    # Pionowy maszt podtrzymujący przewody (Pogo Stick)
    add_cylinder(bm_air, (-0.18, 0.30, 0.86), (-0.18, 0.30, 1.56), 0.014, 0.010, segs=10, mat_index=0)

    for idx, (xh, mat_i) in enumerate([(-0.24, 1), (-0.12, 2)]):
        # Gniazdo na tylnej ścianie kabiny
        add_cylinder(bm_air, (xh, 0.24, 1.38), (xh, 0.28, 1.38), 0.024, 0.020, segs=12, mat_index=0)
        coil_pts = [(xh, 0.28, 1.38)]
        turns = 8
        steps = turns * 14
        for s in range(steps + 1):
            u = s / steps
            ang = u * turns * 2.0 * math.pi
            sag = math.sin(u * math.pi) * 0.22
            px = xh + math.cos(ang) * 0.036
            py = 0.33 + u * 0.26 + math.sin(ang) * 0.036
            pz = 1.36 - u * 0.44 - sag
            coil_pts.append((px, py, pz))
        add_tube(bm_air, coil_pts, 0.009, segs=8, mat_index=mat_i)

    obj_air = finish_bmesh_object(bm_air, "TruckCab_AirBrakeLines", col, None, root, bevel_width=0.0)
    obj_air.data.materials.append(mats["chrome"])
    obj_air.data.materials.append(mats["hose_red"])
    obj_air.data.materials.append(mats["hose_blue"])


def build_fifth_wheel_coupler(col, mats, root):
    """Buduje szczegółowe siodło ciągnika (Fifth-Wheel) z osią obrotu na sworzniach w (0, 1.22, 1.02)."""
    # 1. Płyta podkładowa i kozły montażowe na ramie
    bm_base = bmesh.new()
    add_rounded_box(bm_base, (0.0, 1.22, 0.865), (0.94, 0.82, 0.042), axis="Y", corner_r=0.015)
    for k in range(7):
        yc = 0.88 + k * 0.11
        add_rounded_box(bm_base, (0.0, yc, 0.892), (0.90, 0.035, 0.022), axis="X", corner_r=0.006)
    for side in (-1, 1):
        # Kozły łożyskujące siodło
        add_rounded_box(bm_base, (side * 0.33, 1.22, 0.96), (0.11, 0.26, 0.14), axis="Y", corner_r=0.02)
        add_cylinder(bm_base, (side * 0.24, 1.22, 0.99), (side * 0.42, 1.22, 0.99), 0.032, 0.032, segs=14)
    finish_bmesh_object(bm_base, "TruckCab_FifthWheel_Mount", col, mats["chassis"], root, bevel_width=0.003)

    # 2. Podkowa siodła (Horseshoe Skid Plate) z wycięciem V na sworzeń królewski i dźwignią
    bm_fw = bmesh.new()
    # Zarys 2D podkowy w lokalnym układzie (0, 0, 0)
    outline_xy = []
    # Przedni półokrągły nos siodła (13 punktów od lewej do prawej)
    for k in range(13):
        a = math.pi - (math.pi * k / 12.0)
        outline_xy.append((-math.cos(a) * 0.45, -0.05 - math.sin(a) * 0.36))
    # Prawa krawędź i prawe tylne ramię (horn)
    outline_xy.extend([
        ( 0.44,  0.16),
        ( 0.38,  0.44),
        ( 0.22,  0.44),
        ( 0.075, 0.13),
    ])
    # Centralne gniazdo sworznia królewskiego (Kingpin Slot)
    for k in range(7):
        a = -math.pi * (k / 6.0)
        outline_xy.append((math.cos(a) * 0.075, 0.04 + math.sin(a) * 0.075))
    # Lewe ramię zamykające obrys
    outline_xy.extend([
        (-0.075, 0.13),
        (-0.22,  0.44),
        (-0.38,  0.44),
        (-0.44,  0.16),
    ])

    tilt_rad = math.radians(4.5)  # Naturalny przechył siodła ku tyłowi (+Y)
    ct, st = math.cos(tilt_rad), math.sin(tilt_rad)

    def xform_fw(x, y, z):
        # Opadanie tylnych wideł ułatwiające najazd naczepy
        horn_drop = -0.055 * (max(0.0, (y - 0.14) / 0.30) ** 1.4)
        zl = z + horn_drop
        yr = y * ct - zl * st
        zr = y * st + zl * ct
        return (x, yr, zr)

    ring_bot = [xform_fw(x, y, 0.00) for x, y in outline_xy]
    ring_mid = [xform_fw(x * 1.01, y * 1.01, 0.035) for x, y in outline_xy]
    ring_top = [xform_fw(x, y, 0.062) for x, y in outline_xy]
    add_loft(bm_fw, [ring_bot, ring_mid, ring_top], True, True, True, mat_index=0)

    # Szczęka blokująca sworzeń wewnątrz gniazda + boczna dźwignia zwalniająca
    add_rounded_box(bm_fw, (0.0, 0.05, 0.025), (0.13, 0.045, 0.035), axis="X", corner_r=0.006, mat_index=1)
    pull_rod = [(-0.10, -0.02, 0.015), (-0.64, -0.02, 0.015), (-0.68, -0.07, 0.015), (-0.60, -0.07, 0.015)]
    add_tube(bm_fw, pull_rod, 0.011, segs=10, mat_index=1)

    obj_fw = finish_bmesh_object(
        bm_fw, "TruckCab_FifthWheel_Plate", col, None, root,
        location=(0.0, 1.22, 1.02), bevel_width=0.004
    )
    obj_fw.data.materials.append(mats["steel"])
    obj_fw.data.materials.append(mats["chassis"])


def build_rear_fenders_lights_and_mudflaps(col, mats, root):
    bm = bmesh.new()
    # Mat indices: 0 = chassis/dark steel, 1 = rubber (chlapacze), 2 = red_light,
    #              3 = amber, 4 = headlight (cofania), 5 = chrome

    # 1. Żebrowane łukowe błotniki nad tylnymi kołami bliźniaczymi (Y = +0.66 do +1.82)
    y_ra, z_ra = 1.24, 0.50
    r_in, r_out = 0.565, 0.610
    for side in (-1, 1):
        arch_in, arch_out = [], []
        for k in range(17):
            ang = math.radians(170.0 - (160.0 * k / 16.0))
            yi = y_ra - math.cos(ang) * r_in
            zi = max(0.48, z_ra + math.sin(ang) * r_in)
            yo = y_ra - math.cos(ang) * r_out
            zo = max(0.48, z_ra + math.sin(ang) * r_out)
            arch_in.append((yi, zi))
            arch_out.append((yo, zo))

        poly_yz = arch_in + list(reversed(arch_out))
        if side == -1:
            poly_yz = list(reversed(poly_yz))
        x_i, x_o = side * 0.58, side * 1.245
        add_loft(bm, [[(x_i, y, z) for y, z in poly_yz], [(x_o, y, z) for y, z in poly_yz]], True, True, True, mat_index=0)

        # Podłużne żebra usztywniające na tylnym błotniku
        for xr_off in (0.72, 0.91, 1.10):
            rib_pts = []
            for k in range(17):
                ang = math.radians(168.0 - (156.0 * k / 16.0))
                yr = y_ra - math.cos(ang) * (r_out + 0.008)
                zr = max(0.50, z_ra + math.sin(ang) * (r_out + 0.008))
                rib_pts.append((side * xr_off, yr, zr))
            add_tube(bm, rib_pts, 0.014, segs=8, mat_index=0)

        # Rurowe wsporniki mocujące błotniki do ramy
        for yb in (0.74, 1.74):
            add_cylinder(bm, (side * 0.43, yb, 0.72), (side * 1.20, yb, 0.72), 0.022, 0.020, segs=12, mat_index=0)

    # 2. Tylna belka świateł, zaczep holowniczy i chlapacze (Y = +1.84 do +1.94)
    add_rounded_box(bm, (0.0, 1.86, 0.66), (2.42, 0.10, 0.16), axis="X", corner_r=0.02, bevel_end=0.01, mat_index=0)
    # Centralny zaczep / hak holowniczy + tablica rejestracyjna
    add_rounded_box(bm, (0.0, 1.91, 0.66), (0.16, 0.09, 0.12), axis="Y", corner_r=0.02, mat_index=0)
    add_cylinder(bm, (0.0, 1.92, 0.62), (0.0, 1.92, 0.71), 0.022, 0.022, segs=12, mat_index=5)
    add_rounded_box(bm, (-0.28, 1.915, 0.66), (0.24, 0.016, 0.12), axis="Y", corner_r=0.008, mat_index=5)

    for side in (-1, 1):
        # Kaseta tylnych lamp zespolonych (kierunkowskaz + stop + cofania)
        cx_l = side * 0.92
        add_rounded_box(bm, (cx_l, 1.895, 0.66), (0.52, 0.045, 0.13), axis="Y", corner_r=0.015, mat_index=1)
        # Kierunkowskaz (zewnętrzny)
        add_rounded_box(bm, (cx_l + side * 0.16, 1.912, 0.66), (0.12, 0.025, 0.075), axis="Y", corner_r=0.008, mat_index=3)
        # Światło stop / pozycyjne (środkowe)
        add_rounded_box(bm, (cx_l, 1.912, 0.66), (0.14, 0.025, 0.075), axis="Y", corner_r=0.008, mat_index=2)
        # Światło cofania (wewnętrzne)
        add_rounded_box(bm, (cx_l - side * 0.15, 1.912, 0.66), (0.10, 0.025, 0.075), axis="Y", corner_r=0.008, mat_index=4)

        # Gumowy chlapacz za bliźniakami + dolny chromowany obciążnik (Y = +1.91)
        add_rounded_box(bm, (cx_l, 1.905, 0.36), (0.62, 0.018, 0.48), axis="Y", corner_r=0.006, mat_index=1)
        add_rounded_box(bm, (cx_l, 1.916, 0.155), (0.56, 0.022, 0.065), axis="Y", corner_r=0.006, mat_index=5)

    obj_rear = finish_bmesh_object(bm, "TruckCab_RearFenders_Lights_Mudflaps", col, None, root, bevel_width=0.003)
    obj_rear.data.materials.append(mats["chassis"])
    obj_rear.data.materials.append(mats["rubber"])
    obj_rear.data.materials.append(mats["red_light"])
    obj_rear.data.materials.append(mats["amber"])
    obj_rear.data.materials.append(mats["headlight"])
    obj_rear.data.materials.append(mats["chrome"])


# ==============================================================================
# OPCJONALNE STUDIO: PODŁOGA BETONOWA, OŚWIETLENIE 3-PUNKTOWE I KAMERA
# ==============================================================================
def build_studio_environment():
    scol = reset_collection(STUDIO_COLLECTION_NAME)

    # Ciemna podłoga studyjna na poziomie Z = 0.0
    bm_fl = bmesh.new()
    v0 = bm_fl.verts.new((-14.0, -14.0, 0.0))
    v1 = bm_fl.verts.new(( 14.0, -14.0, 0.0))
    v2 = bm_fl.verts.new(( 14.0,  14.0, 0.0))
    v3 = bm_fl.verts.new((-14.0,  14.0, 0.0))
    bm_fl.faces.new((v0, v1, v2, v3))

    mat_fl = bpy.data.materials.get("GTA2_StudioFloor")
    if mat_fl:
        bpy.data.materials.remove(mat_fl, do_unlink=True)
    mat_fl = bpy.data.materials.new("GTA2_StudioFloor")
    mat_fl.use_nodes = True
    bsdf = mat_fl.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        set_bsdf(bsdf, **{"Base Color": (0.09, 0.095, 0.10, 1.0)}, Metallic=0.05, Roughness=0.58)
    finish_bmesh_object(bm_fl, "Studio_Floor", scol, mat_fl, smooth=False)

    def aim_at(obj, target):
        direction = Vector(target) - obj.location
        obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()

    # 3-punktowe oświetlenie Area
    lights_cfg = [
        ("Studio_KeyLight",  (-4.8, -5.2, 4.6), (0.0, -0.2, 1.2), 750.0, 4.5, (1.0, 0.96, 0.90)),
        ("Studio_FillLight", ( 5.5, -3.8, 3.2), (0.0,  0.0, 1.1), 360.0, 5.5, (0.86, 0.92, 1.0)),
        ("Studio_RimLight",  ( 2.8,  5.8, 4.4), (0.0,  0.4, 1.4), 620.0, 4.0, (0.95, 0.97, 1.0)),
    ]
    for l_name, loc, tgt, energy, size, color in lights_cfg:
        ldata = bpy.data.lights.new(name=l_name, type="AREA")
        ldata.energy = energy
        ldata.size = size
        ldata.color = color
        lobj = bpy.data.objects.new(name=l_name, object_data=ldata)
        lobj.location = loc
        scol.objects.link(lobj)
        aim_at(lobj, tgt)

    # Kamera ustawiona w klasycznym kadrze 3/4 przód
    cam_data = bpy.data.cameras.new("Studio_Camera_3_4")
    cam_data.lens = 58.0
    cam_obj = bpy.data.objects.new("Studio_Camera_3_4", cam_data)
    cam_obj.location = (-4.85, -5.45, 2.95)
    scol.objects.link(cam_obj)
    aim_at(cam_obj, (-0.05, -0.05, 1.18))
    bpy.context.scene.camera = cam_obj


# ==============================================================================
# GŁÓWNA FUNKCJA BUDUJĄCA
# ==============================================================================
def generate_gta2_truck_cab():
    col = reset_collection(COLLECTION_NAME)
    mats = build_materials()

    # Główny kontroler pojazdu (Empty) w punkcie (0, 0, 0)
    root = bpy.data.objects.new("GTA2_TruckCab_Root", None)
    root.empty_display_type = "ARROWS"
    root.empty_display_size = 1.0
    col.objects.link(root)

    build_chassis_and_drivetrain(col, mats, root)
    build_all_wheels(col, mats, root)
    build_front_bumper_hood_and_fenders(col, mats, root)
    build_cab_and_interior(col, mats, root)
    build_west_coast_mirrors(col, mats, root)
    build_tanks_steps_exhausts_and_catwalk(col, mats, root)
    build_fifth_wheel_coupler(col, mats, root)
    build_rear_fenders_lights_and_mudflaps(col, mats, root)

    if CREATE_STUDIO_SETUP:
        build_studio_environment()

    bpy.context.view_layer.update()
    print("GTA 2 Truck Cab (1:1 Sprite Proportions) wygenerowany pomyślnie!")


if __name__ == "__main__":
    generate_gta2_truck_cab()
