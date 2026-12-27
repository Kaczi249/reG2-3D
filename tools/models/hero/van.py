import bpy
import bmesh
import math
from mathutils import Vector
from mathutils.bvhtree import BVHTree

# ==============================================================================
# KONFIGURACJA MODELU (GTA2 Retro Utility Van)
# ==============================================================================
CONFIG = {
    "setup_studio": True,         # Dodaje podłogę studyjną, światła Area i kamerę
    "subsurf_levels": 2,          # Poziom wygładzania karoserii (2 = gładka blacha)
    "wheel_segments": 48,         # Gęstość siatki kół i kołpaków
    "dual_sliding_rail": True,    # Prowadnica drzwi bocznych po obu stronach (jak na arkuszu)
}


# ==============================================================================
# NARZĘDZIA POMOCNICZE I KOMPATYBILNOŚĆ BLENDER 3.6 / 4.x+
# ==============================================================================
def set_bsdf(bsdf, names, value):
    for name in names:
        if name in bsdf.inputs:
            bsdf.inputs[name].default_value = value
            return


def clear_previous_van():
    if bpy.context.active_object and bpy.context.active_object.mode != 'OBJECT':
        bpy.ops.object.mode_set(mode='OBJECT')

    # Usuń domyślny Cube przy pierwszym uruchomieniu, jeśli jest nietknięty
    if "Cube" in bpy.data.objects and len(bpy.data.objects) <= 3:
        cube = bpy.data.objects["Cube"]
        if cube.type == 'MESH' and len(cube.data.vertices) == 8:
            bpy.data.objects.remove(cube, do_unlink=True)

    def remove_collection_tree(col):
        for child in list(col.children):
            remove_collection_tree(child)
        for obj in list(col.objects):
            bpy.data.objects.remove(obj, do_unlink=True)
        bpy.data.collections.remove(col)

    if "GTA2_Van" in bpy.data.collections:
        remove_collection_tree(bpy.data.collections["GTA2_Van"])

    for block_collection in (bpy.data.meshes, bpy.data.materials, bpy.data.lights, bpy.data.cameras):
        for block in list(block_collection):
            if block.name.startswith("GTA2_"):
                block_collection.remove(block)


def make_subcollection(parent, name):
    col = bpy.data.collections.new(name)
    parent.children.link(col)
    return col


def create_mesh_obj(name, bm, collection, materials=None, smooth=True, auto_recalc=True):
    if auto_recalc and len(bm.faces) > 0:
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()

    for poly in mesh.polygons:
        poly.use_smooth = smooth

    obj = bpy.data.objects.new(name, mesh)
    collection.objects.link(obj)

    if materials:
        if not isinstance(materials, (list, tuple)):
            materials = [materials]
        for mat in materials:
            obj.data.materials.append(mat)
    return obj


def add_edge_split(obj, angle_deg=36.0):
    mod = obj.modifiers.new("EdgeSplit", 'EDGE_SPLIT')
    mod.split_angle = math.radians(angle_deg)
    return mod


def add_bevel(obj, width=0.004, segments=2, angle_deg=32.0):
    mod = obj.modifiers.new("Bevel", 'BEVEL')
    mod.width = width
    mod.segments = segments
    mod.limit_method = 'ANGLE'
    mod.angle_limit = math.radians(angle_deg)
    return mod


def surface_basis(normal):
    n = normal.normalized()
    up_ref = Vector((0.0, 0.0, 1.0)) if abs(n.z) < 0.92 else Vector((0.0, -1.0, 0.0))
    v = (up_ref - n * up_ref.dot(n)).normalized()
    u = v.cross(n).normalized()
    return u, v, n


def add_oriented_box(bm, center, half_size, u, v, n, mat_index=0):
    hx, hy, hz = half_size
    c = Vector(center)
    signs = [
        (-1, -1, -1), (1, -1, -1), (1, 1, -1), (-1, 1, -1),
        (-1, -1,  1), (1, -1,  1), (1, 1,  1), (-1, 1,  1),
    ]
    verts = [bm.verts.new(c + u * (sx * hx) + v * (sy * hy) + n * (sz * hz)) for sx, sy, sz in signs]
    quads = [
        (0, 3, 2, 1), (4, 5, 6, 7),
        (0, 1, 5, 4), (1, 2, 6, 5),
        (2, 3, 7, 6), (3, 0, 4, 7),
    ]
    for q in quads:
        f = bm.faces.new((verts[q[0]], verts[q[1]], verts[q[2]], verts[q[3]]))
        f.material_index = mat_index
    return verts


def add_axis_box(bm, min_pt, max_pt, mat_index=0):
    c = (Vector(min_pt) + Vector(max_pt)) * 0.5
    hs = (Vector(max_pt) - Vector(min_pt)) * 0.5
    return add_oriented_box(bm, c, hs, Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1)), mat_index)


def round_poly_2d(corners, radius=0.04, segs=4):
    pts = []
    cnt = len(corners)
    for i in range(cnt):
        p_prev = Vector(corners[(i - 1) % cnt])
        p_curr = Vector(corners[i])
        p_next = Vector(corners[(i + 1) % cnt])
        d1 = p_prev - p_curr
        d2 = p_next - p_curr
        r = min(radius, d1.length * 0.42, d2.length * 0.42)
        a = p_curr + d1.normalized() * r
        b = p_curr + d2.normalized() * r
        for s in range(segs + 1):
            t = s / segs
            pt = ((1.0 - t) ** 2) * a + 2.0 * (1.0 - t) * t * p_curr + (t ** 2) * b
            pts.append((pt.x, pt.y))
    return pts


def sweep_profile_to_bm(bm, path_pts, profile_2d, normal_hint, closed_path=False,
                        closed_section=True, cap_ends=True, mat_index=0, scale_fn=None):
    pts = [Vector(p) for p in path_pts]
    n_pts = len(pts)
    nh = Vector(normal_hint).normalized()
    rings = []

    for i in range(n_pts):
        if closed_path:
            t_prev = (pts[i] - pts[(i - 1) % n_pts]).normalized()
            t_next = (pts[(i + 1) % n_pts] - pts[i]).normalized()
            tangent = (t_prev + t_next).normalized()
            miter = 1.0 / max(0.55, math.sqrt(max(0.05, (1.0 + t_prev.dot(t_next)) * 0.5)))
        elif i == 0:
            tangent = (pts[1] - pts[0]).normalized()
            miter = 1.0
        elif i == n_pts - 1:
            tangent = (pts[-1] - pts[-2]).normalized()
            miter = 1.0
        else:
            t_prev = (pts[i] - pts[i - 1]).normalized()
            t_next = (pts[i + 1] - pts[i]).normalized()
            tangent = (t_prev + t_next).normalized()
            miter = 1.0 / max(0.55, math.sqrt(max(0.05, (1.0 + t_prev.dot(t_next)) * 0.5)))

        proj = nh - tangent * nh.dot(tangent)
        if proj.length < 1e-5:
            fallback = Vector((1, 0, 0)) if abs(tangent.x) < 0.9 else Vector((0, 1, 0))
            proj = fallback - tangent * fallback.dot(tangent)
        n_vec = proj.normalized()
        b_vec = tangent.cross(n_vec).normalized()

        sc = scale_fn(i / max(1, n_pts - 1)) if scale_fn else 1.0
        ring = []
        for u_off, v_off in profile_2d:
            co = pts[i] + n_vec * (u_off * sc) + b_vec * (v_off * sc * miter)
            ring.append(bm.verts.new(co))
        rings.append(ring)

    sec_len = len(profile_2d)
    ring_pairs = n_pts if closed_path else n_pts - 1
    sec_pairs = sec_len if closed_section else sec_len - 1

    for i in range(ring_pairs):
        r1 = rings[i]
        r2 = rings[(i + 1) % n_pts]
        for j in range(sec_pairs):
            jn = (j + 1) % sec_len
            f = bm.faces.new((r1[j], r1[jn], r2[jn], r2[j]))
            f.material_index = mat_index

    if not closed_path and closed_section and cap_ends and sec_len >= 3:
        f_start = bm.faces.new(rings[0][::-1])
        f_end = bm.faces.new(rings[-1])
        f_start.material_index = mat_index
        f_end.material_index = mat_index


def create_revolved_mesh(name, profile, segments, collection, materials):
    """
    profile: lista (x_offset, radius, mat_index). Zakłada r=0 na początku i końcu.
    Oś obrotu: X.
    """
    bm = bmesh.new()
    v_start = bm.verts.new((profile[0][0], 0.0, 0.0))
    rings = []
    for x_off, rad, _ in profile[1:-1]:
        ring = []
        for s in range(segments):
            ang = (2.0 * math.pi * s) / segments
            ring.append(bm.verts.new((x_off, rad * math.cos(ang), rad * math.sin(ang))))
        rings.append(ring)
    v_end = bm.verts.new((profile[-1][0], 0.0, 0.0))

    # Stożek początkowy
    for s in range(segments):
        sn = (s + 1) % segments
        f = bm.faces.new((v_start, rings[0][s], rings[0][sn]))
        f.material_index = profile[1][2]

    # Pasy czworokątów
    for k in range(len(rings) - 1):
        r1, r2 = rings[k], rings[k + 1]
        mat_idx = profile[k + 2][2]
        for s in range(segments):
            sn = (s + 1) % segments
            f = bm.faces.new((r1[s], r2[s], r2[sn], r1[sn]))
            f.material_index = mat_idx

    # Stożek końcowy
    for s in range(segments):
        sn = (s + 1) % segments
        f = bm.faces.new((rings[-1][sn], rings[-1][s], v_end))
        f.material_index = profile[-1][2]

    obj = create_mesh_obj(name, bm, collection, materials=materials, smooth=True)
    add_edge_split(obj, 38.0)
    return obj


# ==============================================================================
# MATERIAŁY PBR
# ==============================================================================
def build_materials():
    def make_mat(name, base_color, metallic=0.0, roughness=0.4, coat=0.0,
                 coat_rough=0.08, transmission=0.0, ior=1.45, emission=None, em_strength=0.0):
        mat = bpy.data.materials.new(name)
        mat.use_nodes = True
        bsdf = mat.node_tree.nodes.get("Principled BSDF")
        if not bsdf:
            bsdf = mat.node_tree.nodes.new("ShaderNodeBsdfPrincipled")

        set_bsdf(bsdf, ["Base Color"], base_color)
        set_bsdf(bsdf, ["Metallic"], metallic)
        set_bsdf(bsdf, ["Roughness"], roughness)
        set_bsdf(bsdf, ["IOR"], ior)
        if coat > 0.0:
            set_bsdf(bsdf, ["Coat Weight", "Clearcoat"], coat)
            set_bsdf(bsdf, ["Coat Roughness", "Clearcoat Roughness"], coat_rough)
        if transmission > 0.0:
            set_bsdf(bsdf, ["Transmission Weight", "Transmission"], transmission)
        if emission is not None and em_strength > 0.0:
            set_bsdf(bsdf, ["Emission Color", "Emission"], emission)
            set_bsdf(bsdf, ["Emission Strength"], em_strength)
        return mat

    mats = {
        # Metaliczny jadeitowy/ciemnozielony lakier z GTA2 + lakier bezbarwny
        "body": make_mat("GTA2_Body_Paint", (0.062, 0.215, 0.170, 1.0),
                         metallic=0.42, roughness=0.23, coat=1.0, coat_rough=0.05),
        "chrome": make_mat("GTA2_Chrome", (0.88, 0.90, 0.92, 1.0),
                           metallic=1.0, roughness=0.06),
        "steel_rim": make_mat("GTA2_Steel_Rim", (0.23, 0.25, 0.26, 1.0),
                              metallic=0.85, roughness=0.30),
        "rubber": make_mat("GTA2_Rubber_Seal", (0.015, 0.016, 0.017, 1.0),
                           metallic=0.0, roughness=0.72),
        "tire": make_mat("GTA2_Tire_Rubber", (0.020, 0.020, 0.022, 1.0),
                         metallic=0.0, roughness=0.66),
        "dark_trim": make_mat("GTA2_Dark_Trim", (0.012, 0.013, 0.014, 1.0),
                              metallic=0.15, roughness=0.45),
        "chassis": make_mat("GTA2_Chassis", (0.018, 0.018, 0.020, 1.0),
                            metallic=0.25, roughness=0.65),
        "interior": make_mat("GTA2_Interior_Vinyl", (0.032, 0.036, 0.035, 1.0),
                             metallic=0.05, roughness=0.58),
        "glass_tinted": make_mat("GTA2_Glass_Tinted", (0.025, 0.045, 0.042, 1.0),
                                 metallic=0.0, roughness=0.03, transmission=0.70, ior=1.52),
        "glass_clear": make_mat("GTA2_Glass_Clear", (0.88, 0.93, 0.95, 1.0),
                                metallic=0.0, roughness=0.03, transmission=0.92, ior=1.50),
        "headlight_bulb": make_mat("GTA2_Headlight_Glow", (1.0, 0.96, 0.86, 1.0),
                                   metallic=0.2, roughness=0.15,
                                   emission=(1.0, 0.95, 0.82, 1.0), em_strength=2.2),
        "amber": make_mat("GTA2_Light_Amber", (0.80, 0.22, 0.01, 1.0),
                          metallic=0.0, roughness=0.14, transmission=0.45,
                          emission=(0.95, 0.30, 0.02, 1.0), em_strength=0.6),
        "red_light": make_mat("GTA2_Light_Red", (0.62, 0.015, 0.015, 1.0),
                              metallic=0.0, roughness=0.14, transmission=0.40,
                              emission=(0.85, 0.02, 0.02, 1.0), em_strength=0.5),
        "reverse_light": make_mat("GTA2_Light_Reverse", (0.85, 0.88, 0.90, 1.0),
                                  metallic=0.1, roughness=0.20, transmission=0.50),
        "mirror": make_mat("GTA2_Mirror_Glass", (0.92, 0.95, 0.96, 1.0),
                           metallic=1.0, roughness=0.01),
    }
    return mats


# ==============================================================================
# GŁÓWNA BRYŁA KAROSERII (LOFT PRZEKROJÓW POPRZECZNYCH)
# ==============================================================================
def build_body_hull(col_body, mats):
    """
    Orientacja: Przód = -Y, Tył = +Y, Prawo (strona pasażera LHD) = -X, Lewo = +X, Góra = +Z.
    Wymiary bryły: długość ~4.12 m (ze zderzakami), szerokość ~1.92 m, wysokość ~1.95 m.
    """
    # (y_low, y_belt, y_top, zb, zm, zt, zc, wb, wm, wt)
    stations = [
        (-1.95, -1.99, -1.94, 0.37, 0.74, 0.99, 1.04, 0.74, 0.82, 0.75),  # 0: Pas przedni
        (-1.90, -1.95, -1.89, 0.35, 0.84, 1.08, 1.13, 0.81, 0.90, 0.81),  # 1: Narożnik nosa
        (-1.74, -1.76, -1.73, 0.34, 0.95, 1.13, 1.18, 0.84, 0.93, 0.84),  # 2: Krótka maska
        (-1.53, -1.53, -1.52, 0.34, 1.04, 1.16, 1.20, 0.85, 0.94, 0.85),  # 3: Podszybie
        (-1.42, -1.41, -1.40, 0.34, 1.07, 1.42, 1.45, 0.85, 0.94, 0.85),  # 4: Dolny słupek A
        (-1.30, -1.29, -1.28, 0.34, 1.08, 1.68, 1.72, 0.85, 0.94, 0.84),  # 5: Górny słupek A
        (-1.18, -1.18, -1.17, 0.34, 1.08, 1.86, 1.92, 0.85, 0.94, 0.835), # 6: Krawędź dachu przód
        (-0.92, -0.92, -0.92, 0.34, 1.08, 1.88, 1.95, 0.85, 0.94, 0.835), # 7: Dach nad kabiną
        (-0.42, -0.42, -0.42, 0.34, 1.08, 1.88, 1.95, 0.85, 0.94, 0.835), # 8: Słupek B
        ( 0.58,  0.58,  0.58, 0.34, 1.08, 1.88, 1.95, 0.85, 0.945, 0.835),# 9: Środek paki
        ( 0.86,  0.86,  0.86, 0.34, 1.08, 1.88, 1.95, 0.875, 0.96, 0.835),# 10: Poszerzenie tyłu
        ( 1.14,  1.14,  1.14, 0.34, 1.08, 1.88, 1.95, 0.88, 0.965, 0.835),# 11: Tylna oś
        ( 1.48,  1.48,  1.48, 0.34, 1.08, 1.88, 1.95, 0.87, 0.955, 0.835),# 12: Za tylną osią
        ( 1.80,  1.80,  1.76, 0.34, 1.08, 1.88, 1.94, 0.85, 0.94, 0.83),  # 13: Tylny słupek
        ( 1.93,  1.94,  1.84, 0.35, 1.07, 1.85, 1.90, 0.81, 0.89, 0.78),  # 14: Zaokrąglenie tyłu
        ( 1.97,  1.98,  1.87, 0.36, 1.06, 1.80, 1.84, 0.75, 0.81, 0.72),  # 15: Ściana tylnych drzwi
    ]

    def lerp(a, b, t):
        return a + (b - a) * t

    bm = bmesh.new()
    rings = []

    for y_low, y_belt, y_top, zb, zm, zt, zc, wb, wm, wt in stations:
        right_half = [
            (0.0,                        y_low,                        zb),
            (wb * 0.72,                  y_low,                        zb),
            (wb,                         y_low,                        zb + 0.05),
            (lerp(wb, wm, 0.65),         lerp(y_low, y_belt, 0.50),    lerp(zb, zm, 0.50)),
            (wm,                         y_belt,                       zm - 0.032),
            (wm,                         y_belt,                       zm + 0.032),
            (lerp(wm, wt, 0.55),         lerp(y_belt, y_top, 0.55),    lerp(zm, zt, 0.55)),
            (wt + 0.015,                 lerp(y_belt, y_top, 0.92),    zt - 0.032),
            (wt,                         y_top,                        zt),
            (wt * 0.55,                  y_top,                        lerp(zt, zc, 0.75)),
            (0.0,                        y_top,                        zc),
        ]
        left_half = [(-x, y, z) for (x, y, z) in reversed(right_half[1:-1])]
        full_coords = right_half + left_half  # 20 punktów w pętli
        rings.append([bm.verts.new(co) for co in full_coords])

    ring_len = len(rings[0])  # 20
    for i in range(len(rings) - 1):
        r1, r2 = rings[i], rings[i + 1]
        for j in range(ring_len):
            jn = (j + 1) % ring_len
            bm.faces.new((r1[j], r1[jn], r2[jn], r2[j]))

    # Domknięcie przodu i tyłu poziomymi pasami czworokątów (czysta topologia pod Subsurf)
    def cap_ring(r, invert=False):
        tris_and_quads = [(r[0], r[1], r[19])]
        for k in range(1, 9):
            tris_and_quads.append((r[k], r[k + 1], r[20 - (k + 1)], r[20 - k]))
        tris_and_quads.append((r[9], r[10], r[11]))
        for verts in tris_and_quads:
            bm.faces.new(verts[::-1] if invert else verts)

    cap_ring(rings[0], invert=True)
    cap_ring(rings[-1], invert=False)

    body_obj = create_mesh_obj(
        "GTA2_Van_Body", bm, col_body,
        materials=[mats["body"], mats["dark_trim"]], smooth=True
    )

    sub = body_obj.modifiers.new("Subsurf", 'SUBSURF')
    sub.levels = CONFIG["subsurf_levels"]
    sub.render_levels = CONFIG["subsurf_levels"]

    # Zbuduj drzewo BVH gładkiej powierzchni karoserii PRZED wycięciami Boolean,
    # aby wszystkie listwy, uszczelki, żebra i lampy przylegały co do ułamka milimetra.
    bpy.context.view_layer.update()
    depsgraph = bpy.context.evaluated_depsgraph_get()
    eval_body = body_obj.evaluated_get(depsgraph)
    temp_mesh = eval_body.to_mesh()
    bm_eval = bmesh.new()
    bm_eval.from_mesh(temp_mesh)
    bmesh.ops.triangulate(bm_eval, faces=bm_eval.faces)
    bm_eval.normal_update()
    hull_bvh = BVHTree.FromBMesh(bm_eval)
    eval_body.to_mesh_clear()

    return body_obj, hull_bvh, bm_eval


def snap_hull(hull_bvh, pt, offset=0.0):
    loc, norm, _, _ = hull_bvh.find_nearest(Vector(pt))
    if loc is None:
        return Vector(pt), Vector((0, 0, 1))
    return loc + norm * offset, norm


# ==============================================================================
# DEFINICJE KONTURÓW OKIEN (WSPÓLNE DLA WYCIĘĆ BOOLEAN, USZCZELEK I SZYB)
# ==============================================================================
def get_window_definitions():
    # 1. Dzielona przednia szyba (lewa i prawa połówka ze środkowym słupkiem ~6.8 cm)
    ws_norm = Vector((0.0, -0.90, 0.436)).normalized()
    ws_right_2d = round_poly_2d([
        (0.034, 0.0), (0.740, 0.012), (0.700, 0.705), (0.034, 0.705)
    ], radius=0.045, segs=4)

    def map_ws_pt(u_x, v_s, side_sign):
        y = -1.515 + (v_s / 0.705) * 0.305 + (abs(u_x) / 0.74) * 0.016
        z = 1.180 + (v_s / 0.705) * 0.635
        return Vector((u_x * side_sign, y, z))

    # 2. Szyby boczne kabiny (trapez ze skośnym słupkiem A)
    side_2d = round_poly_2d([
        (-1.385, 1.185), (-0.500, 1.185), (-0.500, 1.770), (-1.135, 1.770)
    ], radius=0.038, segs=4)

    # 3. Tylne podwójne szyby w drzwiach 50/50
    rear_2d = round_poly_2d([
        (0.068, 1.210), (0.625, 1.210), (0.605, 1.725), (0.068, 1.725)
    ], radius=0.042, segs=4)

    return ws_norm, ws_right_2d, map_ws_pt, side_2d, rear_2d


# ==============================================================================
# WYCIĘCIA BOOLEAN (WNĘTRZE KABINY, 6 OKIEN, 4 NADKOLA, GRILL I REFLEKTORY)
# ==============================================================================
def apply_body_booleans(body_obj, col_body, mats):
    ws_norm, ws_2d, map_ws_pt, side_2d, rear_2d = get_window_definitions()
    bm = bmesh.new()

    def extrude_loop_prism(pts_3d, extrude_vec, mat_index=0):
        v_front = [bm.verts.new(p) for p in pts_3d]
        v_back = [bm.verts.new(p + extrude_vec) for p in pts_3d]
        n = len(pts_3d)
        f1 = bm.faces.new(v_front)
        f2 = bm.faces.new(v_back[::-1])
        f1.material_index = mat_index
        f2.material_index = mat_index
        for i in range(n):
            inext = (i + 1) % n
            fq = bm.faces.new((v_front[i], v_back[i], v_back[inext], v_front[inext]))
            fq.material_index = mat_index

    # 1. Wewnętrzna komora górnej kabiny / paki (mat_index=1 -> ciemne wnętrze ścian)
    add_axis_box(bm, (-0.75, -1.27, 1.04), (0.75, 1.73, 1.80), mat_index=1)

    # 2. Przebicia dzielonej przedniej szyby (mat_index=0 -> zielone słupki i ramki)
    for side in (-1.0, 1.0):
        loop = [map_ws_pt(ux, vs, side) - ws_norm * 0.26 for ux, vs in ws_2d]
        if side < 0:
            loop.reverse()
        extrude_loop_prism(loop, ws_norm * 0.45, mat_index=0)

    # 3. Przebicia bocznych szyb kabiny
    for side in (-1.0, 1.0):
        x_in = 0.58 * side
        dx = 0.48 * side
        loop = [Vector((x_in, y, z)) for y, z in side_2d]
        if side < 0:
            loop.reverse()
        extrude_loop_prism(loop, Vector((dx, 0.0, 0.0)), mat_index=0)

    # 4. Przebicia tylnych szyb w drzwiach dwuskrzydłowych
    rear_norm = Vector((0.0, 0.985, 0.17)).normalized()
    for side in (-1.0, 1.0):
        loop = []
        for ux, z in rear_2d:
            y_base = 1.955 - ((z - 1.21) / 0.515) * 0.068
            loop.append(Vector((ux * side, y_base, z)) - rear_norm * 0.28)
        if side < 0:
            loop.reverse()
        extrude_loop_prism(loop, rear_norm * 0.46, mat_index=0)

    # 5. Wnęki 4 nadkoli (przód Y=-1.20, tył Y=+1.14)
    arch_r = 0.395
    arch_segs = 22
    for y_axle in (-1.20, 1.14):
        arch_yz = [(y_axle - arch_r, 0.22)]
        for s in range(arch_segs + 1):
            ang = math.pi - (math.pi * s) / arch_segs
            arch_yz.append((y_axle + arch_r * math.cos(ang), 0.355 + arch_r * math.sin(ang)))
        arch_yz.append((y_axle + arch_r, 0.22))

        for side in (-1.0, 1.0):
            x_in = 0.61 * side
            dx = 0.46 * side
            loop = [Vector((x_in, y, z)) for y, z in arch_yz]
            if side < 0:
                loop.reverse()
            extrude_loop_prism(loop, Vector((dx, 0.0, 0.0)), mat_index=1)

    # 6. Wnęka przedniego grilla oraz wnęki reflektorów
    grille_2d = round_poly_2d([
        (-0.465, 0.585), (0.465, 0.585), (0.435, 0.785), (-0.435, 0.785)
    ], radius=0.032, segs=3)
    grille_loop = [Vector((x, -1.91, z)) for x, z in grille_2d]
    extrude_loop_prism(grille_loop, Vector((0.0, -0.18, 0.0)), mat_index=1)

    for side in (-1.0, 1.0):
        hl_loop = []
        for s in range(24):
            ang = (2.0 * math.pi * s) / 24
            hl_loop.append(Vector((0.635 * side + 0.125 * math.cos(ang), -1.89, 0.815 + 0.125 * math.sin(ang))))
        extrude_loop_prism(hl_loop, Vector((0.0, -0.18, 0.0)), mat_index=1)

    cutter_obj = create_mesh_obj(
        "GTA2_Body_Boolean_Cutters", bm, col_body,
        materials=[mats["body"], mats["dark_trim"]], smooth=False
    )
    cutter_obj.hide_viewport = True
    cutter_obj.hide_render = True
    cutter_obj.display_type = 'WIRE'

    bool_mod = body_obj.modifiers.new("BodyCutouts", 'BOOLEAN')
    bool_mod.operation = 'DIFFERENCE'
    bool_mod.object = cutter_obj
    if hasattr(bool_mod, "solver"):
        bool_mod.solver = 'EXACT'
    if hasattr(bool_mod, "use_self"):
        bool_mod.use_self = True

    add_edge_split(body_obj, 34.0)


# ==============================================================================
# DACH (6 ŻEBEREK + RYNIENKA) ORAZ LINIE PODZIAŁU BLACH I MASKI
# ==============================================================================
def build_roof_and_panel_lines(hull_bvh, col_body, col_trim, mats):
    # 1. 6 podłużnych przetłoczeń dachu + centralne przetłoczenie maski
    bm_ribs = bmesh.new()
    rib_profile = [(-0.006, -0.028), (0.015, -0.018), (0.018, 0.0), (0.015, 0.018), (-0.006, 0.028)]
    rib_xs = [-0.55, -0.33, -0.11, 0.11, 0.33, 0.55]

    for rx in rib_xs:
        pts = []
        steps = 26
        for i in range(steps):
            y = -0.88 + (2.58 * i) / (steps - 1)
            loc, _ = snap_hull(hull_bvh, (rx, y, 2.20), offset=0.0)
            pts.append(loc)
        sweep_profile_to_bm(
            bm_ribs, pts, rib_profile, Vector((0, 0, 1)),
            scale_fn=lambda t: math.sin(math.pi * min(1.0, max(0.05, t))) ** 0.45
        )

    # Centralny grzbiet na krótkiej masce
    hood_pts = [snap_hull(hull_bvh, (0.0, -1.93 + 0.39 * (i / 14), 1.40))[0] for i in range(15)]
    hood_prof = [(-0.005, -0.016), (0.009, -0.007), (0.012, 0.0), (0.009, 0.007), (-0.005, 0.016)]
    sweep_profile_to_bm(
        bm_ribs, hood_pts, hood_prof, Vector((0, -0.25, 0.97)),
        scale_fn=lambda t: 0.55 + 0.45 * math.sin(math.pi * t)
    )

    ribs_obj = create_mesh_obj("GTA2_Roof_Ribs_And_Hood_Crease", bm_ribs, col_body, mats["body"])
    add_edge_split(ribs_obj, 40.0)

    # 2. Rynienka dachowa (drip rail) biegnąca wokół krawędzi dachu
    bm_gutter = bmesh.new()
    gutter_raw = []
    # Lewa strona (+X): od przodu do tyłu
    for i in range(22):
        y = -1.18 + (2.98 * i) / 21
        gutter_raw.append((0.84, y, 1.88))
    # Łuk tylny dachu
    for i in range(1, 12):
        x = 0.78 - (1.56 * i) / 12
        gutter_raw.append((x, 1.87, 1.85))
    # Prawa strona (-X): od tyłu do przodu
    for i in range(22):
        y = 1.80 - (2.98 * i) / 21
        gutter_raw.append((-0.84, y, 1.88))

    gutter_pts = [snap_hull(hull_bvh, p, offset=0.0)[0] for p in gutter_raw]
    gutter_prof = [(-0.008, -0.010), (0.018, -0.010), (0.022, 0.008), (0.010, 0.012), (-0.008, 0.008)]
    sweep_profile_to_bm(bm_gutter, gutter_pts, gutter_prof, Vector((0, 0, 1)), closed_path=False)
    gutter_obj = create_mesh_obj("GTA2_Roof_Rain_Gutter", bm_gutter, col_body, mats["body"])
    add_edge_split(gutter_obj, 38.0)

    # 3. Delikatne szczeliny podziału blach (drzwi kabiny, drzwi przesuwne, tylne 50/50, maska)
    bm_seams = bmesh.new()
    seam_prof = [(-0.004, -0.0032), (0.0022, -0.0024), (0.0022, 0.0024), (-0.004, 0.0032)]

    def add_surface_seam(query_pts, norm_hint):
        snapped = [snap_hull(hull_bvh, p, offset=0.0)[0] for p in query_pts]
        sweep_profile_to_bm(bm_seams, snapped, seam_prof, norm_hint, closed_path=False)

    for side in (-1.0, 1.0):
        nh = Vector((side, 0, 0))
        # Tylna i dolna krawędź drzwi przednich + przednia krawędź nad nadkolem
        cab_door_pts = (
            [(1.1 * side, -1.14 - 0.28 * (i / 8), 1.84 - 0.68 * (i / 8)) for i in range(9)] +
            [(1.1 * side, -1.46, 1.12 - 0.30 * (i / 5)) for i in range(6)] +
            [(1.1 * side, -0.82 + 0.40 * (i / 6), 0.38) for i in range(7)] +
            [(1.1 * side, -0.42, 0.38 + 1.47 * (i / 14)) for i in range(1, 15)]
        )
        # Podzielone na ciągłe odcinki (omijając wycięcie nadkola)
        add_surface_seam(cab_door_pts[:15], nh)
        add_surface_seam(cab_door_pts[15:], nh)

        # Pionowa szczelina drzwi przesuwnych paki (Y = +0.58)
        cargo_seam = [(1.1 * side, 0.58, 0.38 + 1.47 * (i / 16)) for i in range(17)]
        add_surface_seam(cargo_seam, nh)

    # Pionowa szczelina tylnych drzwi dwuskrzydłowych 50/50 (X = 0) + obrys zewnętrzny
    rear_center_seam = [(0.0, 2.20, 0.40 + 1.42 * (i / 18)) for i in range(19)]
    add_surface_seam(rear_center_seam, Vector((0, 1, 0)))
    for side in (-1.0, 1.0):
        rear_outer = [(0.70 * side, 2.20, 0.40 + 1.38 * (i / 16)) for i in range(17)]
        add_surface_seam(rear_outer, Vector((0, 1, 0)))

    # Obrys pokrywy krótkiej maski
    hood_seam = (
        [(-0.68, -1.54 - 0.35 * (i / 8), 1.35) for i in range(9)] +
        [(-0.68 + 1.36 * (i / 14), -1.91, 1.25) for i in range(1, 15)] +
        [(0.68, -1.89 + 0.35 * (i / 8), 1.35) for i in range(1, 9)]
    )
    add_surface_seam(hood_seam, Vector((0, -0.35, 0.94)))

    create_mesh_obj("GTA2_Panel_Shutlines", bm_seams, col_trim, mats["dark_trim"], smooth=False)


# ==============================================================================
# DZIELONA PRZEDNIA SZYBA, SZYBY BOCZNE Z FLETRÓWKĄ, TYLNE SZYBY I WYCIERACZKI
# ==============================================================================
def build_windows_and_wipers(hull_bvh, col_glass, col_trim, mats):
    ws_norm, ws_2d, map_ws_pt, side_2d, rear_2d = get_window_definitions()

    bm_gaskets = bmesh.new()
    bm_glass = bmesh.new()
    gasket_prof = [(-0.022, -0.015), (0.008, -0.015), (0.011, 0.0), (0.008, 0.014), (-0.022, 0.014)]

    def add_window_assembly(query_loop, norm_hint, glass_inset=-0.010):
        snapped_loop = [snap_hull(hull_bvh, p, offset=0.0)[0] for p in query_loop]
        sweep_profile_to_bm(
            bm_gaskets, snapped_loop, gasket_prof, norm_hint, closed_path=True
        )
        # Wypukła/dopasowana tafla szkła wewnątrz uszczelki
        center_q = sum(snapped_loop, Vector((0, 0, 0))) / len(snapped_loop)
        c_loc, _ = snap_hull(hull_bvh, center_q, offset=glass_inset)
        v_center = bm_glass.verts.new(c_loc)
        ring_v = []
        for p in query_loop:
            gl_loc, _ = snap_hull(hull_bvh, p, offset=glass_inset)
            ring_v.append(bm_glass.verts.new(gl_loc))
        n = len(ring_v)
        for i in range(n):
            bm_glass.faces.new((v_center, ring_v[i], ring_v[(i + 1) % n]))

    # 1. Dzielona przednia szyba (lewa i prawa tafla)
    for side in (-1.0, 1.0):
        q_loop = [map_ws_pt(ux, vs, side) + ws_norm * 0.08 for ux, vs in ws_2d]
        if side < 0:
            q_loop.reverse()
        add_window_assembly(q_loop, ws_norm)

    # 2. Boczne szyby kabiny + chromowany pionowy słupek trójkątnej fletrówki
    bm_vent_bars = bmesh.new()
    for side in (-1.0, 1.0):
        nh = Vector((side, 0.0, 0.14)).normalized()
        q_loop = [Vector((1.15 * side, y, z)) for y, z in side_2d]
        if side < 0:
            q_loop.reverse()
        add_window_assembly(q_loop, nh)

        # Pionowa chromowana ramka fletrówki (Y = -1.135)
        bar_bot, n_bot = snap_hull(hull_bvh, (1.15 * side, -1.135, 1.19), offset=-0.006)
        bar_top, _ = snap_hull(hull_bvh, (1.15 * side, -1.135, 1.765), offset=-0.006)
        mid = (bar_bot + bar_top) * 0.5
        v_dir = (bar_top - bar_bot).normalized()
        n_dir = (n_bot - v_dir * n_bot.dot(v_dir)).normalized()
        u_dir = v_dir.cross(n_dir).normalized()
        add_oriented_box(
            bm_vent_bars, mid,
            (0.010, (bar_top - bar_bot).length * 0.5, 0.012),
            u_dir, v_dir, n_dir, mat_index=0
        )
        # Czarna uszczelka wzdłuż słupka fletrówki
        add_oriented_box(
            bm_gaskets, mid,
            (0.015, (bar_top - bar_bot).length * 0.5, 0.009),
            u_dir, v_dir, n_dir, mat_index=0
        )

    # 3. Tylne szyby drzwi 50/50
    rear_nh = Vector((0.0, 0.985, 0.17)).normalized()
    for side in (-1.0, 1.0):
        q_loop = [Vector((ux * side, 2.20, z)) for ux, z in rear_2d]
        if side < 0:
            q_loop.reverse()
        add_window_assembly(q_loop, rear_nh)

    # Nadaj taflom szkła realną grubość 4 mm
    bmesh.ops.solidify(bm_glass, geom=bm_glass.faces[:], thickness=0.004)

    gasket_obj = create_mesh_obj("GTA2_Window_Rubber_Gaskets", bm_gaskets, col_glass, mats["rubber"])
    add_edge_split(gasket_obj, 38.0)

    glass_obj = create_mesh_obj("GTA2_Windows_Tinted_Glass", bm_glass, col_glass, mats["glass_tinted"])
    add_edge_split(glass_obj, 35.0)

    vent_obj = create_mesh_obj("GTA2_Vent_Window_Dividers", bm_vent_bars, col_trim, mats["chrome"])
    add_bevel(vent_obj, 0.002, 2)

    # 4. Dwie wycieraczki u podstawy dzielonej przedniej szyby
    bm_wipers = bmesh.new()
    for pivot_x in (-0.54, 0.16):
        p_loc, p_norm = snap_hull(hull_bvh, (pivot_x, -1.535, 1.175), offset=0.008)
        u, v, n = surface_basis(p_norm)
        # Trzpień obrotowy (chrom mat_index=0)
        add_oriented_box(bm_wipers, p_loc + n * 0.008, (0.016, 0.016, 0.014), u, v, n, mat_index=0)
        # Ramię wycieraczki skierowane w prawo (+u) i lekko w górę (+v)
        arm_dir = (u * 0.94 + v * 0.34).normalized()
        perp_dir = n.cross(arm_dir).normalized()
        arm_center = p_loc + arm_dir * 0.16 + n * 0.018
        add_oriented_box(bm_wipers, arm_center, (0.16, 0.006, 0.005), arm_dir, perp_dir, n, mat_index=0)
        # Pióro wycieraczki z czarną gumą (mat_index=1)
        blade_dir = (u * 0.985 + v * 0.17).normalized()
        blade_perp = n.cross(blade_dir).normalized()
        blade_center = p_loc + arm_dir * 0.25 + n * 0.015
        add_oriented_box(bm_wipers, blade_center, (0.20, 0.008, 0.005), blade_dir, blade_perp, n, mat_index=0)
        add_oriented_box(bm_wipers, blade_center - n * 0.007, (0.205, 0.004, 0.006), blade_dir, blade_perp, n, mat_index=1)

    wiper_obj = create_mesh_obj(
        "GTA2_Windshield_Wipers", bm_wipers, col_trim,
        materials=[mats["chrome"], mats["rubber"]]
    )
    add_bevel(wiper_obj, 0.0015, 2)


# ==============================================================================
# PAS PRZEDNI (GRILL 4-SLOTOWY, OKRĄGŁE REFLEKTORY, MIGACZE, ZDERZAK)
# ==============================================================================
def build_front_fascia(hull_bvh, col_trim, mats):
    front_nh = Vector((0.0, -1.0, 0.0))

    # 1. Chromowana ramka grilla + 4 ciemne wloty + listwa z emblematem
    bm_grille = bmesh.new()
    outer_g = round_poly_2d([
        (-0.475, 0.580), (0.475, 0.580), (0.442, 0.792), (-0.442, 0.792)
    ], radius=0.036, segs=4)
    grille_path = [Vector((x, -1.975, z)) for x, z in outer_g]
    frame_prof = [(-0.045, -0.018), (0.022, -0.018), (0.030, 0.0), (0.022, 0.016), (-0.045, 0.016)]
    sweep_profile_to_bm(bm_grille, grille_path, frame_prof, front_nh, closed_path=True, mat_index=0)

    # Ciemna płyta głębi wnęki grilla (mat_index=1)
    add_axis_box(bm_grille, (-0.455, -1.945, 0.590), (0.455, -1.915, 0.782), mat_index=1)

    # 3 pionowe przegrody dzielące wnękę na dokładnie 4 sloty + pozioma siatka w głębi
    for divider_x in (-0.225, 0.0, 0.225):
        add_axis_box(bm_grille, (divider_x - 0.017, -1.992, 0.592), (divider_x + 0.017, -1.940, 0.780), mat_index=0)
    for bar_z in (0.640, 0.686, 0.732):
        add_axis_box(bm_grille, (-0.445, -1.958, bar_z - 0.004), (0.445, -1.942, bar_z + 0.004), mat_index=1)

    # Skrzydlaty chromowany emblemat nad grillem
    emb_loc, emb_n = snap_hull(hull_bvh, (0.0, -2.10, 0.855), offset=0.006)
    u, v, n = surface_basis(emb_n)
    add_oriented_box(bm_grille, emb_loc, (0.036, 0.018, 0.010), u, v, n, mat_index=0)
    for side in (-1.0, 1.0):
        wing_dir = (u * side * 0.98 + v * 0.16).normalized()
        wing_v = n.cross(wing_dir).normalized() * side
        add_oriented_box(bm_grille, emb_loc + u * (0.11 * side) + v * 0.010, (0.095, 0.007, 0.008), wing_dir, wing_v, n, mat_index=0)

    grille_obj = create_mesh_obj(
        "GTA2_Front_Grille_4Slot", bm_grille, col_trim,
        materials=[mats["chrome"], mats["dark_trim"]]
    )
    add_edge_split(grille_obj, 36.0)

    # 2. Okrągłe reflektory w chromowanych oprawach + szklane klosze + kierunkowskazy poniżej
    for idx, side in enumerate((-1.0, 1.0)):
        hx, hz = 0.635 * side, 0.815
        # Rewolucyjny reflektor w osi Y (obrócony z osi X o -90° wokół Z)
        # mat 0: chrom (oprawa + odbłyśnik), mat 1: żarówka glow, mat 2: czyste szkło klosza
        hl_prof = [
            (0.038, 0.000, 2),  # szczyt wypukłego szklanego klosza
            (0.032, 0.055, 2),
            (0.018, 0.102, 2),
            (0.008, 0.112, 0),  # wewnętrzny pierścień chromowany
            (0.024, 0.120, 0),  # rant oprawy reflektora
            (0.020, 0.136, 0),  # zewnętrzna obwódka chromowana
            (-0.045, 0.140, 0), # korpus osadzony w nadwoziu
            (-0.055, 0.105, 0), # dno odbłyśnika
            (-0.022, 0.032, 1), # świecąca bańka żarówki
            (-0.015, 0.000, 1),
        ]
        hl_obj = create_revolved_mesh(
            f"GTA2_Headlight_{'R' if side < 0 else 'L'}",
            hl_prof, 36, col_trim,
            materials=[mats["chrome"], mats["headlight_bulb"], mats["glass_clear"]]
        )
        hl_obj.rotation_euler = (0.0, 0.0, -math.pi * 0.5)
        hl_obj.location = (hx, -1.972, hz)

    # Prostokątne pomarańczowe światła pozycyjne / kierunkowskazy pod reflektorami
    bm_turn = bmesh.new()
    for side in (-1.0, 1.0):
        t_loc, t_n = snap_hull(hull_bvh, (0.635 * side, -2.10, 0.615), offset=0.005)
        u, v, n = surface_basis(t_n)
        add_oriented_box(bm_turn, t_loc, (0.072, 0.030, 0.012), u, v, n, mat_index=0)
        add_oriented_box(bm_turn, t_loc + n * 0.008, (0.060, 0.021, 0.010), u, v, n, mat_index=1)

    turn_obj = create_mesh_obj(
        "GTA2_Front_Turn_Signals", bm_turn, col_trim,
        materials=[mats["chrome"], mats["amber"]]
    )
    add_bevel(turn_obj, 0.003, 2)

    # 3. Przedni chromowany zderzak z uchwytami montażowymi
    bm_fbump = bmesh.new()
    fb_path = [
        (-0.95, -1.80, 0.435),
        (-0.92, -1.95, 0.435),
        (-0.80, -2.04, 0.435),
        (-0.42, -2.065, 0.435),
        ( 0.00, -2.072, 0.435),
        ( 0.42, -2.065, 0.435),
        ( 0.80, -2.04, 0.435),
        ( 0.92, -1.95, 0.435),
        ( 0.95, -1.80, 0.435),
    ]
    # Profil C-kształtnego tłoczonego zderzaka (normal_hint = +Z, więc u = Z, v = na zewnątrz)
    bump_prof = [
        ( 0.062, -0.045),
        ( 0.065,  0.005),
        ( 0.042,  0.025),
        ( 0.000,  0.030),
        (-0.042,  0.025),
        (-0.065,  0.005),
        (-0.062, -0.045),
        (-0.046, -0.045),
        (-0.048,  0.002),
        ( 0.000,  0.012),
        ( 0.048,  0.002),
        ( 0.046, -0.045),
    ]
    sweep_profile_to_bm(bm_fbump, fb_path, bump_prof, Vector((0, 0, 1)), mat_index=0)

    # Ramka tablicy rejestracyjnej i wsporniki ramy
    add_axis_box(bm_fbump, (-0.17, -2.108, 0.390), (0.17, -2.085, 0.480), mat_index=1)
    for bx in (-0.52, 0.52):
        add_axis_box(bm_fbump, (bx - 0.03, -2.05, 0.38), (bx + 0.03, -1.82, 0.44), mat_index=1)

    fbump_obj = create_mesh_obj(
        "GTA2_Front_Chrome_Bumper", bm_fbump, col_trim,
        materials=[mats["chrome"], mats["dark_trim"]]
    )
    add_edge_split(fbump_obj, 36.0)


# ==============================================================================
# DETALE BOCZNE (NADKOLA, PROGI, SKRZELA, PROWADNICA, KLAMKI, LUSTERKA)
# ==============================================================================
def build_side_details(hull_bvh, col_body, col_trim, mats):
    # 1. Tłoczone ranty nadkoli (w kolorze nadwozia) + czarne wewnętrzne nadkola
    bm_flares = bmesh.new()
    bm_liners = bmesh.new()
    flare_prof = [(-0.035, -0.022), (0.022, -0.020), (0.028, 0.002), (0.016, 0.022), (-0.035, 0.018)]
    arch_r = 0.402

    for y_axle in (-1.20, 1.14):
        for side in (-1.0, 1.0):
            nh = Vector((side, 0, 0))
            pts = []
            for s in range(21):
                ang = math.pi - (math.pi * s) / 20
                y = y_axle + arch_r * math.cos(ang)
                z = 0.355 + arch_r * math.sin(ang)
                x_base = (0.915 if y_axle < 0 else 0.940) * side
                pts.append(Vector((x_base, y, max(0.34, z))))
            if side < 0:
                pts.reverse()
            sweep_profile_to_bm(bm_flares, pts, flare_prof, nh, mat_index=0)

            # Wewnętrzna osłona wnęki koła (czarny łuk + ściana grodziowa)
            liner_prof = [(-0.29, -0.012), (0.005, -0.012), (0.005, 0.012), (-0.29, 0.012)]
            sweep_profile_to_bm(bm_liners, pts, liner_prof, nh, mat_index=0)

    flare_obj = create_mesh_obj("GTA2_Fender_Arch_Flares", bm_flares, col_body, mats["body"])
    add_edge_split(flare_obj, 38.0)
    create_mesh_obj("GTA2_Inner_Wheelhouse_Liners", bm_liners, col_trim, mats["chassis"])

    # 2. Ciemna listwa progowa / stopień boczny (między przednią a tylną osią)
    bm_sills = bmesh.new()
    for side in (-1.0, 1.0):
        add_axis_box(bm_sills, (0.835 * side, -0.78, 0.315), (0.885 * side, 0.72, 0.352), mat_index=0)
    create_mesh_obj("GTA2_Rocker_Sill_Trim", bm_sills, col_trim, mats["dark_trim"], smooth=False)

    # 3. Skrzela wentylacyjne błotnika (7 pionowych szczelin), obrysówki, klamki i prowadnica
    bm_side_hw = bmesh.new()
    # Materiały: 0 = chrome, 1 = dark_trim, 2 = amber, 3 = red_light

    for side in (-1.0, 1.0):
        # 7 pionowych skrzeli chłodzących za reflektorem
        for k in range(7):
            ly = -1.55 + k * 0.021
            loc, nrm = snap_hull(hull_bvh, (1.15 * side, ly, 0.945), offset=0.001)
            u, v, n = surface_basis(nrm)
            add_oriented_box(bm_side_hw, loc, (0.005, 0.044, 0.004), u, v, n, mat_index=1)

        # Przednia pomarańczowa i tylna czerwona obrysówka
        f_mk, fn = snap_hull(hull_bvh, (1.15 * side, -1.73, 0.815), offset=0.004)
        u, v, n = surface_basis(fn)
        add_oriented_box(bm_side_hw, f_mk, (0.036, 0.016, 0.006), u, v, n, mat_index=0)
        add_oriented_box(bm_side_hw, f_mk + n * 0.004, (0.030, 0.011, 0.005), u, v, n, mat_index=2)

        r_mk, rn = snap_hull(hull_bvh, (1.15 * side, 1.74, 0.560), offset=0.004)
        u, v, n = surface_basis(rn)
        add_oriented_box(bm_side_hw, r_mk, (0.034, 0.015, 0.006), u, v, n, mat_index=0)
        add_oriented_box(bm_side_hw, r_mk + n * 0.004, (0.028, 0.010, 0.005), u, v, n, mat_index=3)

        # Chromowana klamka drzwi kabiny + bębenek zamka
        h_loc, hn = snap_hull(hull_bvh, (1.15 * side, -0.54, 1.005), offset=0.006)
        u, v, n = surface_basis(hn)
        add_oriented_box(bm_side_hw, h_loc - u * (0.055 * side), (0.018, 0.012, 0.012), u, v, n, mat_index=0)
        add_oriented_box(bm_side_hw, h_loc + u * (0.055 * side), (0.016, 0.012, 0.012), u, v, n, mat_index=0)
        add_oriented_box(bm_side_hw, h_loc + n * 0.014, (0.078, 0.011, 0.007), u, v, n, mat_index=0)
        # Bębenek zamka pod klamką
        add_oriented_box(bm_side_hw, h_loc - v * 0.048, (0.011, 0.011, 0.005), u, v, n, mat_index=0)

        # Wnękowa klamka drzwi przesuwnych paki + czarna pozioma prowadnica
        if CONFIG["dual_sliding_rail"] or side < 0:
            ch_loc, chn = snap_hull(hull_bvh, (1.15 * side, -0.27, 0.995), offset=0.003)
            u, v, n = surface_basis(chn)
            add_oriented_box(bm_side_hw, ch_loc, (0.042, 0.036, 0.006), u, v, n, mat_index=1)
            add_oriented_box(bm_side_hw, ch_loc + n * 0.005, (0.012, 0.024, 0.006), u, v, n, mat_index=0)

            rail_pts = [
                snap_hull(hull_bvh, (1.15 * side, 0.58 + 1.25 * (i / 18), 0.900), offset=0.0)[0]
                for i in range(19)
            ]
            rail_prof = [(-0.008, -0.015), (0.012, -0.015), (0.012, -0.007), (0.004, 0.0),
                         (0.012, 0.007), (0.012, 0.015), (-0.008, 0.015)]
            sweep_profile_to_bm(bm_side_hw, rail_pts, rail_prof, Vector((side, 0, 0)), mat_index=1)

    hw_obj = create_mesh_obj(
        "GTA2_Side_Handles_Markers_Rail", bm_side_hw, col_trim,
        materials=[mats["chrome"], mats["dark_trim"], mats["amber"], mats["red_light"]]
    )
    add_edge_split(hw_obj, 36.0)

    # 4. Klasyczne prostokątne chromowane lusterka boczne na cienkich ramionach
    bm_mirrors = bmesh.new()
    # mat 0 = chrome, mat 1 = mirror glass
    arm_prof = [
        (0.007 * math.cos(a), 0.007 * math.sin(a))
        for a in [(2.0 * math.pi * k) / 10 for k in range(10)]
    ]

    for side in (-1.0, 1.0):
        base_loc, bn = snap_hull(hull_bvh, (1.15 * side, -1.26, 1.18), offset=0.0)
        u, v, n = surface_basis(bn)
        add_oriented_box(bm_mirrors, base_loc + n * 0.006, (0.016, 0.032, 0.012), u, v, n, mat_index=0)

        p0 = base_loc + n * 0.005
        p1 = base_loc + Vector((0.085 * side, -0.01, 0.045))
        p2 = base_loc + Vector((0.145 * side, -0.01, 0.115))
        p3 = base_loc + Vector((0.155 * side, -0.01, 0.185))
        sweep_profile_to_bm(bm_mirrors, [p0, p1, p2, p3], arm_prof, Vector((0, -1, 0)), mat_index=0)

        # Prostokątna obudowa lusterka + tafla lustrzana skierowana ku tyłowi (+Y)
        head_c = p3 + Vector((0.0, 0.008, 0.035))
        m_u = Vector((1, 0, 0))
        m_v = Vector((0, 0, 1))
        m_n = Vector((0.16 * side, 0.985, 0.0)).normalized()
        m_u = m_v.cross(m_n).normalized()
        add_oriented_box(bm_mirrors, head_c, (0.062, 0.092, 0.014), m_u, m_v, m_n, mat_index=0)
        add_oriented_box(bm_mirrors, head_c + m_n * 0.009, (0.054, 0.084, 0.007), m_u, m_v, m_n, mat_index=1)

    mir_obj = create_mesh_obj(
        "GTA2_Chrome_Side_Mirrors", bm_mirrors, col_trim,
        materials=[mats["chrome"], mats["mirror"]]
    )
    add_bevel(mir_obj, 0.003, 2)


# ==============================================================================
# TYŁ POJAZDU (LAMPY, ODBLASKI, ZAWIASY, KLAMKA, ZDERZAK I PODWÓJNY WYDECH)
# ==============================================================================
def build_rear_details(hull_bvh, col_trim, mats):
    bm_rear = bmesh.new()
    # mat 0: chrome, mat 1: red_light, 2: amber, 3: reverse_light, 4: dark_trim

    # 1. Pionowe lampy tylne + małe okrągłe czerwone odblaski pod nimi
    for side in (-1.0, 1.0):
        tl_loc, tl_n = snap_hull(hull_bvh, (0.765 * side, 2.20, 0.790), offset=0.005)
        u, v, n = surface_basis(tl_n)
        # Chromowana oprawa lampy
        add_oriented_box(bm_rear, tl_loc, (0.046, 0.125, 0.014), u, v, n, mat_index=0)
        # Górny segment: czerwone światło stop/pozycja
        add_oriented_box(bm_rear, tl_loc + v * 0.062 + n * 0.009, (0.036, 0.048, 0.010), u, v, n, mat_index=1)
        # Środkowy segment: pomarańczowy kierunkowskaz
        add_oriented_box(bm_rear, tl_loc - v * 0.018 + n * 0.009, (0.036, 0.026, 0.010), u, v, n, mat_index=2)
        # Dolny segment: białe światło cofania
        add_oriented_box(bm_rear, tl_loc - v * 0.078 + n * 0.009, (0.036, 0.028, 0.010), u, v, n, mat_index=3)

        # Mały okrągły odblask pod lampą tylną
        rf_loc, rf_n = snap_hull(hull_bvh, (0.765 * side, 2.20, 0.560), offset=0.005)
        ru, rv, rn = surface_basis(rf_n)
        segs = 16
        c_front = bm_rear.verts.new(rf_loc + rn * 0.012)
        ring_chr = []
        ring_red = []
        for s in range(segs):
            ang = (2.0 * math.pi * s) / segs
            d = ru * math.cos(ang) + rv * math.sin(ang)
            ring_chr.append(bm_rear.verts.new(rf_loc + d * 0.024))
            ring_red.append(bm_rear.verts.new(rf_loc + d * 0.018 + rn * 0.010))
        for s in range(segs):
            sn = (s + 1) % segs
            f1 = bm_rear.faces.new((ring_chr[s], ring_chr[sn], ring_red[sn], ring_red[s]))
            f2 = bm_rear.faces.new((c_front, ring_red[s], ring_red[sn]))
            f1.material_index = 0
            f2.material_index = 1

        # Zewnętrzne zawiasy drzwi tylnych (górny i dolny)
        for hz in (0.64, 1.54):
            hg_loc, hg_n = snap_hull(hull_bvh, (0.695 * side, 2.20, hz), offset=0.008)
            hu, hv, hn = surface_basis(hg_n)
            add_oriented_box(bm_rear, hg_loc, (0.022, 0.028, 0.014), hu, hv, hn, mat_index=4)

    # Centralna chromowana klamka tylnych drzwi + daszek oświetlenia tablicy
    rh_loc, rh_n = snap_hull(hull_bvh, (0.055, 2.20, 1.015), offset=0.008)
    u, v, n = surface_basis(rh_n)
    add_oriented_box(bm_rear, rh_loc, (0.018, 0.022, 0.014), u, v, n, mat_index=0)
    add_oriented_box(bm_rear, rh_loc + u * 0.042 + n * 0.012, (0.052, 0.010, 0.008), u, v, n, mat_index=0)

    lp_loc, lp_n = snap_hull(hull_bvh, (0.0, 2.20, 0.610), offset=0.006)
    u, v, n = surface_basis(lp_n)
    add_oriented_box(bm_rear, lp_loc + v * 0.068, (0.085, 0.014, 0.018), u, v, n, mat_index=0)
    add_oriented_box(bm_rear, lp_loc, (0.165, 0.058, 0.005), u, v, n, mat_index=4)

    rear_hw_obj = create_mesh_obj(
        "GTA2_Rear_Taillights_And_Hardware", bm_rear, col_trim,
        materials=[mats["chrome"], mats["red_light"], mats["amber"], mats["reverse_light"], mats["dark_trim"]]
    )
    add_bevel(rear_hw_obj, 0.0025, 2)

    # 2. Tylny chromowany zderzak ze stopniem pod tablicę + dwie rury wydechowe
    bm_rbump = bmesh.new()
    rb_path = [
        ( 0.94, 1.80, 0.425),
        ( 0.91, 1.95, 0.425),
        ( 0.78, 2.04, 0.425),
        ( 0.28, 2.055, 0.425),
        ( 0.22, 2.045, 0.398),
        (-0.22, 2.045, 0.398),
        (-0.28, 2.055, 0.425),
        (-0.78, 2.04, 0.425),
        (-0.91, 1.95, 0.425),
        (-0.94, 1.80, 0.425),
    ]
    bump_prof = [
        ( 0.058, -0.042),
        ( 0.060,  0.006),
        ( 0.038,  0.026),
        ( 0.000,  0.030),
        (-0.038,  0.026),
        (-0.060,  0.006),
        (-0.058, -0.042),
        (-0.044, -0.042),
        (-0.046,  0.002),
        ( 0.000,  0.012),
        ( 0.046,  0.002),
        ( 0.044, -0.042),
    ]
    sweep_profile_to_bm(bm_rbump, rb_path, bump_prof, Vector((0, 0, 1)), mat_index=0)

    for bx in (-0.54, 0.54):
        add_axis_box(bm_rbump, (bx - 0.03, 1.82, 0.37), (bx + 0.03, 2.03, 0.43), mat_index=1)

    # Podwójny chromowany wydech pod tylnym zderzakiem
    pipe_segs = 18
    pipe_prof = (
        [(0.028 * math.cos(a), 0.028 * math.sin(a)) for a in [(2 * math.pi * k) / pipe_segs for k in range(pipe_segs)]]
    )
    for side in (-1.0, 1.0):
        ex_pts = [
            (0.56 * side, 1.62, 0.315),
            (0.60 * side, 1.88, 0.315),
            (0.63 * side, 2.04, 0.308),
        ]
        sweep_profile_to_bm(bm_rbump, ex_pts, pipe_prof, Vector((0, 0, 1)), mat_index=0)
        # Ciemne wnętrze końcówki wydechu
        add_axis_box(bm_rbump, (0.63 * side - 0.018, 2.01, 0.290), (0.63 * side + 0.018, 2.042, 0.326), mat_index=1)

    rbump_obj = create_mesh_obj(
        "GTA2_Rear_Bumper_And_Exhaust", bm_rbump, col_trim,
        materials=[mats["chrome"], mats["dark_trim"]]
    )
    add_edge_split(rbump_obj, 36.0)


# ==============================================================================
# WNĘTRZE KABINY (WIDOCZNE PRZEZ DZIELONĄ SZYBĘ I SZYBY BOCZNE)
# ==============================================================================
def build_interior(col_int, mats):
    bm = bmesh.new()
    # mat 0: interior vinyl, mat 1: dark_trim, mat 2: chrome

    # Podłoga kabiny/paki oraz centralna osłona silnika ("doghouse" między fotelami)
    add_axis_box(bm, (-0.74, -1.38, 1.00), (0.74, 1.72, 1.06), mat_index=1)
    add_axis_box(bm, (-0.20, -1.36, 1.05), (0.20, -0.78, 1.28), mat_index=0)

    # Deska rozdzielcza pod dzieloną szybą
    add_axis_box(bm, (-0.73, -1.48, 1.06), (0.73, -1.24, 1.21), mat_index=0)
    add_axis_box(bm, (0.24, -1.34, 1.18), (0.62, -1.21, 1.26), mat_index=1)

    # Dwa klasyczne fotele kubełkowe (kierowca po lewej LHD = +X, pasażer = -X)
    for sx in (-0.46, 0.46):
        # Siedzisko
        add_axis_box(bm, (sx - 0.21, -1.02, 1.06), (sx + 0.21, -0.60, 1.18), mat_index=0)
        # Lekko odchylone oparcie
        back_v = Vector((0.0, 0.16, 0.987)).normalized()
        back_n = Vector((0.0, -0.987, 0.16)).normalized()
        add_oriented_box(bm, (sx, -0.63, 1.38), (0.20, 0.23, 0.055), Vector((1, 0, 0)), back_v, back_n, mat_index=0)

    # Kolumna kierownicy i cienka klasyczna kierownica po stronie kierowcy (+X = 0.46)
    col_dir = Vector((0.0, 0.52, 0.854)).normalized()
    col_n = Vector((0.0, -0.854, 0.52)).normalized()
    col_u = col_dir.cross(col_n).normalized()
    sw_center = Vector((0.46, -1.06, 1.31))
    add_oriented_box(bm, Vector((0.46, -1.18, 1.19)), (0.024, 0.16, 0.024), col_u, col_dir, col_n, mat_index=1)

    # Obręcz kierownicy + 2 ramiona chromowane
    rim_pts = []
    for s in range(24):
        ang = (2.0 * math.pi * s) / 24
        rim_pts.append(sw_center + col_u * (0.175 * math.cos(ang)) + col_n * (0.175 * math.sin(ang)))
    rim_prof = [(0.011 * math.cos(a), 0.011 * math.sin(a)) for a in [(2 * math.pi * k) / 8 for k in range(8)]]
    sweep_profile_to_bm(bm, rim_pts, rim_prof, col_dir, closed_path=True, mat_index=1)
    add_oriented_box(bm, sw_center, (0.165, 0.012, 0.010), col_u, col_dir, col_n, mat_index=2)

    # Wewnętrzne lusterko wsteczne przy środkowym słupku dzielonej szyby
    add_axis_box(bm, (-0.09, -1.21, 1.71), (0.09, -1.18, 1.755), mat_index=1)

    int_obj = create_mesh_obj(
        "GTA2_Cab_Interior", bm, col_int,
        materials=[mats["interior"], mats["dark_trim"], mats["chrome"]]
    )
    add_bevel(int_obj, 0.006, 2)


# ==============================================================================
# KOŁA (OPONA Z BIEŻNIKIEM + STALOWA FELGA + CHROMOWANY KOŁPAK) I PODWOZIE
# ==============================================================================
def build_wheels_and_chassis(col_wheels, mats):
    # Profil koła prawego (+X na zewnątrz; środek osi w Z = 0.340 m -> opona stoi na Z = 0.000 m)
    # mat 0: tire, mat 1: steel_rim, mat 2: chrome, mat 3: chassis
    wheel_profile = [
        ( 0.118, 0.000, 2),  # szczyt kopuły chromowanego kołpaka dog-dish
        ( 0.115, 0.055, 2),
        ( 0.107, 0.094, 2),  # pierwszy stopień kołpaka
        ( 0.101, 0.101, 2),
        ( 0.104, 0.126, 2),  # drugi pierścień kołpaka
        ( 0.088, 0.135, 2),  # osadzenie kołpaka na feldze
        ( 0.070, 0.141, 1),  # wytłoczenie stalowej felgi
        ( 0.066, 0.174, 1),
        ( 0.087, 0.190, 1),
        ( 0.096, 0.206, 1),  # zewnętrzny rant felgi
        ( 0.091, 0.210, 0),  # stopka opony
        ( 0.106, 0.268, 0),  # wybrzuszenie ścianki bocznej opony
        ( 0.103, 0.314, 0),
        ( 0.087, 0.334, 0),  # zewnętrzny bark bieżnika
        ( 0.054, 0.340, 0),  # żebro bieżnika 1
        ( 0.048, 0.333, 0),  # rowek 1
        ( 0.040, 0.340, 0),  # żebro 2
        ( 0.006, 0.340, 0),
        ( 0.000, 0.333, 0),  # centralny rowek bieżnika
        (-0.006, 0.340, 0),  # żebro 3
        (-0.040, 0.340, 0),
        (-0.048, 0.333, 0),  # rowek 3
        (-0.054, 0.340, 0),  # żebro 4
        (-0.087, 0.334, 0),  # wewnętrzny bark bieżnika
        (-0.103, 0.285, 0),
        (-0.091, 0.208, 1),  # wewnętrzny rant felgi
        (-0.065, 0.182, 3),  # bęben hamulcowy
        (-0.065, 0.000, 3),
    ]

    wheel_positions = [
        ("FL", ( 0.815, -1.20, 0.340), False),
        ("FR", (-0.815, -1.20, 0.340), True),
        ("RL", ( 0.835,  1.14, 0.340), False),
        ("RR", (-0.835,  1.14, 0.340), True),
    ]

    base_wheel = create_revolved_mesh(
        "GTA2_Wheel_FL", wheel_profile, CONFIG["wheel_segments"], col_wheels,
        materials=[mats["tire"], mats["steel_rim"], mats["chrome"], mats["chassis"]]
    )
    base_wheel.location = wheel_positions[0][1]

    for suffix, pos, flip in wheel_positions[1:]:
        w_obj = bpy.data.objects.new(f"GTA2_Wheel_{suffix}", base_wheel.data)
        col_wheels.objects.link(w_obj)
        w_obj.location = pos
        if flip:
            w_obj.rotation_euler = (0.0, 0.0, math.pi)
        add_edge_split(w_obj, 38.0)

    # Rama podwozia, mosty napędowe, dyferencjał, tłumik i zbiornik paliwa
    bm_ch = bmesh.new()
    # Podłużnice ramy
    for rx in (-0.48, 0.48):
        add_axis_box(bm_ch, (rx - 0.045, -1.85, 0.29), (rx + 0.045, 1.88, 0.36), mat_index=0)
    # Poprzeczki ramy
    for cy in (-1.65, -0.70, 0.25, 1.65):
        add_axis_box(bm_ch, (-0.52, cy - 0.04, 0.30), (0.52, cy + 0.04, 0.35), mat_index=0)
    # Przednia belka zawieszenia i tylny most z dyferencjałem
    add_axis_box(bm_ch, (-0.76, -1.23, 0.31), (0.76, -1.17, 0.37), mat_index=0)
    add_axis_box(bm_ch, (-0.78,  1.11, 0.31), (0.78,  1.17, 0.37), mat_index=0)
    add_axis_box(bm_ch, (-0.13,  1.02, 0.25), (0.13,  1.26, 0.42), mat_index=0)
    # Wał napędowy, zbiornik paliwa i tłumik
    add_axis_box(bm_ch, (-0.035, -0.95, 0.29), (0.035, 1.05, 0.35), mat_index=0)
    add_axis_box(bm_ch, (-0.42,  0.32, 0.26), (0.38,  0.92, 0.35), mat_index=0)

    create_mesh_obj("GTA2_Chassis_Undercarriage", bm_ch, col_wheels, mats["chassis"], smooth=False)


# ==============================================================================
# STUDIO PREZENTACYJNE (PODŁOGA, 3 ŚWIATŁA AREA I KAMERA 3/4)
# ==============================================================================
def build_studio(col_studio):
    # Płaszczyzna podłogi na Z = 0.0
    bm_floor = bmesh.new()
    s = 14.0
    v = [bm_floor.verts.new((-s, -s, 0.0)), bm_floor.verts.new((s, -s, 0.0)),
         bm_floor.verts.new((s, s, 0.0)), bm_floor.verts.new((-s, s, 0.0))]
    bm_floor.faces.new(v)

    floor_mat = bpy.data.materials.new("GTA2_Studio_Floor")
    floor_mat.use_nodes = True
    bsdf = floor_mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        set_bsdf(bsdf, ["Base Color"], (0.72, 0.74, 0.76, 1.0))
        set_bsdf(bsdf, ["Roughness"], 0.55)

    create_mesh_obj("GTA2_Studio_Floor", bm_floor, col_studio, floor_mat, smooth=False)

    def add_area_light(name, loc, target, energy, size_x, size_y, color=(1.0, 1.0, 1.0)):
        ldata = bpy.data.lights.new(name, type='AREA')
        ldata.energy = energy
        ldata.shape = 'RECTANGLE'
        ldata.size = size_x
        ldata.size_y = size_y
        ldata.color = color
        lobj = bpy.data.objects.new(name, ldata)
        col_studio.objects.link(lobj)
        lobj.location = loc
        direction = Vector(target) - Vector(loc)
        lobj.rotation_euler = direction.to_track_quat('-Z', 'Y').to_euler()
        return lobj

    add_area_light("GTA2_Light_Key",  ( 4.5, -4.8, 4.6), (0.0, -0.2, 1.0), 1200.0, 5.5, 3.5, (1.0, 0.99, 0.97))
    add_area_light("GTA2_Light_Fill", (-5.2, -3.2, 3.0), (0.0,  0.0, 1.0),  550.0, 5.0, 3.0, (0.94, 0.97, 1.0))
    add_area_light("GTA2_Light_Rim",  (-2.5,  5.5, 4.2), (0.0,  0.3, 1.2),  800.0, 6.0, 2.5, (1.0, 1.0, 1.0))

    cam_data = bpy.data.cameras.new("GTA2_Camera_Front34")
    cam_data.lens = 58.0
    cam_obj = bpy.data.objects.new("GTA2_Camera_Front34", cam_data)
    col_studio.objects.link(cam_obj)
    cam_obj.location = (4.65, -5.35, 2.45)
    cam_dir = Vector((0.0, -0.05, 0.98)) - cam_obj.location
    cam_obj.rotation_euler = cam_dir.to_track_quat('-Z', 'Y').to_euler()
    bpy.context.scene.camera = cam_obj


# ==============================================================================
# GŁÓWNA FUNKCJA BUDUJĄCA MODEL
# ==============================================================================
def generate_gta2_van():
    clear_previous_van()

    root_col = bpy.data.collections.new("GTA2_Van")
    bpy.context.scene.collection.children.link(root_col)

    col_body = make_subcollection(root_col, "GTA2_Van_Body")
    col_glass = make_subcollection(root_col, "GTA2_Van_Glass_Seals")
    col_trim = make_subcollection(root_col, "GTA2_Van_Trim_Lights")
    col_int = make_subcollection(root_col, "GTA2_Van_Interior")
    col_wheels = make_subcollection(root_col, "GTA2_Van_Wheels_Chassis")

    mats = build_materials()

    body_obj, hull_bvh, bm_eval = build_body_hull(col_body, mats)
    apply_body_booleans(body_obj, col_body, mats)
    build_roof_and_panel_lines(hull_bvh, col_body, col_trim, mats)
    build_windows_and_wipers(hull_bvh, col_glass, col_trim, mats)
    build_front_fascia(hull_bvh, col_trim, mats)
    build_side_details(hull_bvh, col_body, col_trim, mats)
    build_rear_details(hull_bvh, col_trim, mats)
    build_interior(col_int, mats)
    build_wheels_and_chassis(col_wheels, mats)

    bm_eval.free()

    if CONFIG["setup_studio"]:
        col_studio = make_subcollection(root_col, "GTA2_Van_Studio")
        build_studio(col_studio)

    bpy.context.view_layer.update()
    print("GTA2 Retro Utility Van wygenerowany pomyślnie!")


if __name__ == "__main__":
    generate_gta2_van()
