import bpy
import bmesh
import math
from mathutils import Vector

# ==============================================================================
# KONFIGURACJA I CZYSZCZENIE SCENY
# ==============================================================================
COLLECTION_NAME = "GTA2_Classic_GT"
CLEAR_DEFAULT_CUBE = True


def setup_collection():
    if COLLECTION_NAME in bpy.data.collections:
        old_col = bpy.data.collections[COLLECTION_NAME]
        for obj in list(old_col.objects):
            bpy.data.objects.remove(obj, do_unlink=True)
        bpy.data.collections.remove(old_col)

    if CLEAR_DEFAULT_CUBE:
        for name in ("Cube", "Light", "Camera"):
            if name in bpy.data.objects:
                bpy.data.objects.remove(bpy.data.objects[name], do_unlink=True)

    col = bpy.data.collections.new(COLLECTION_NAME)
    bpy.context.scene.collection.children.link(col)
    return col


# ==============================================================================
# KOMPATYBILNE MATERIAŁY PBR (BLENDER 3.6 / 4.x+)
# ==============================================================================
def set_socket(node, names, value):
    for name in names:
        if name in node.inputs:
            node.inputs[name].default_value = value
            return True
    return False


def make_pbr_material(
    name,
    base_color,
    metallic=0.0,
    roughness=0.4,
    coat=0.0,
    coat_rough=0.05,
    transmission=0.0,
    ior=1.45,
    alpha=1.0,
    emission_color=None,
    emission_strength=0.0,
):
    mat = bpy.data.materials.get(name)
    if mat:
        bpy.data.materials.remove(mat)
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    bsdf = nodes.get("Principled BSDF")

    set_socket(bsdf, ["Base Color"], base_color)
    set_socket(bsdf, ["Metallic"], metallic)
    set_socket(bsdf, ["Roughness"], roughness)
    set_socket(bsdf, ["IOR"], ior)
    set_socket(bsdf, ["Coat Weight", "Clearcoat"], coat)
    set_socket(bsdf, ["Coat Roughness", "Clearcoat Roughness"], coat_rough)
    set_socket(bsdf, ["Transmission Weight", "Transmission"], transmission)
    set_socket(bsdf, ["Alpha"], alpha)

    if emission_color and emission_strength > 0.0:
        set_socket(bsdf, ["Emission Color", "Emission"], emission_color)
        set_socket(bsdf, ["Emission Strength"], emission_strength)

    if alpha < 1.0 or transmission > 0.0:
        if hasattr(mat, "blend_method"):
            mat.blend_method = 'BLEND'
        if hasattr(mat, "surface_render_method"):
            mat.surface_render_method = 'BLENDED'

    return mat


def create_materials():
    return {
        "body_blue": make_pbr_material(
            "GT_Body_SteelBlue",
            base_color=(0.045, 0.140, 0.285, 1.0),
            metallic=0.72,
            roughness=0.20,
            coat=1.0,
            coat_rough=0.03,
        ),
        "roof_black": make_pbr_material(
            "GT_Roof_GlossBlack",
            base_color=(0.008, 0.009, 0.011, 1.0),
            metallic=0.25,
            roughness=0.08,
            coat=1.0,
            coat_rough=0.03,
        ),
        "chrome": make_pbr_material(
            "GT_Chrome",
            base_color=(0.88, 0.90, 0.93, 1.0),
            metallic=1.0,
            roughness=0.05,
        ),
        "dark_trim": make_pbr_material(
            "GT_DarkTrim",
            base_color=(0.012, 0.012, 0.014, 1.0),
            metallic=0.25,
            roughness=0.50,
        ),
        "rubber": make_pbr_material(
            "GT_TireRubber",
            base_color=(0.016, 0.016, 0.018, 1.0),
            metallic=0.0,
            roughness=0.68,
        ),
        "brake_iron": make_pbr_material(
            "GT_BrakeDisc",
            base_color=(0.18, 0.18, 0.19, 1.0),
            metallic=0.85,
            roughness=0.38,
        ),
        "glass": make_pbr_material(
            "GT_TintedGlass",
            base_color=(0.04, 0.06, 0.07, 1.0),
            metallic=0.0,
            roughness=0.03,
            transmission=0.82,
            ior=1.50,
            alpha=0.38,
        ),
        "headlight_lens": make_pbr_material(
            "GT_HeadlightGlass",
            base_color=(0.85, 0.90, 0.96, 1.0),
            metallic=0.0,
            roughness=0.08,
            transmission=0.90,
            ior=1.52,
            alpha=0.55,
            emission_color=(1.0, 0.96, 0.88, 1.0),
            emission_strength=0.18,
        ),
        "tail_red": make_pbr_material(
            "GT_TaillightRed",
            base_color=(0.42, 0.008, 0.008, 1.0),
            roughness=0.12,
            transmission=0.55,
            emission_color=(0.9, 0.03, 0.02, 1.0),
            emission_strength=0.30,
        ),
        "amber": make_pbr_material(
            "GT_AmberLens",
            base_color=(0.62, 0.15, 0.005, 1.0),
            roughness=0.12,
            transmission=0.55,
            emission_color=(1.0, 0.32, 0.02, 1.0),
            emission_strength=0.22,
        ),
        "leather": make_pbr_material(
            "GT_InteriorLeather",
            base_color=(0.022, 0.022, 0.025, 1.0),
            roughness=0.52,
        ),
        "wood": make_pbr_material(
            "GT_SteeringWood",
            base_color=(0.15, 0.038, 0.010, 1.0),
            roughness=0.18,
            coat=0.85,
        ),
        "floor": make_pbr_material(
            "GT_StudioConcrete",
            base_color=(0.16, 0.155, 0.15, 1.0),
            roughness=0.45,
        ),
    }


# ==============================================================================
# FUNKCJE POMOCNICZE GEOMETRII (BMESH & CURVES)
# ==============================================================================
def shade_smooth(obj):
    if obj.type == 'MESH' and obj.data:
        for poly in obj.data.polygons:
            poly.use_smooth = True


def new_mesh_obj(name, bm, col, mat=None, smooth=True):
    mesh = bpy.data.meshes.new(name + "_Mesh")
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    col.objects.link(obj)
    if mat:
        obj.data.materials.append(mat)
    if smooth:
        shade_smooth(obj)
    return obj


def add_mirror(obj, clip=True, merge=0.002):
    mod = obj.modifiers.new("Mirror", 'MIRROR')
    mod.use_axis[0] = True
    mod.use_clip = clip
    mod.merge_threshold = merge
    return mod


def add_subsurf(obj, view=2, render=3):
    mod = obj.modifiers.new("Subsurf", 'SUBSURF')
    mod.levels = view
    mod.render_levels = render
    return mod


def create_half_loft(name, stations, col, mat, subsurf_lvl=2):
    """
    Tworzy wodoszczelną połówkę siatki (x >= 0) ze stacji przekrojowych (parzysta liczba punktów 2*K).
    Normalne skierowane na zewnątrz, gotowe pod modyfikator Mirror + Subsurf.
    """
    bm = bmesh.new()
    m = len(stations[0])
    grid = []

    for st in stations:
        row = [bm.verts.new(co) for co in st]
        grid.append(row)

    # Ściany boczne wzdłuż osi Y (-Y przód -> +Y tył)
    for i in range(len(grid) - 1):
        for k in range(m - 1):
            bm.faces.new([
                grid[i][k],
                grid[i + 1][k],
                grid[i + 1][k + 1],
                grid[i][k + 1],
            ])

    # Zamknięcie przodu (-Y) i tyłu (+Y) czystymi quadami
    pairs = m // 2 - 1
    for k in range(pairs):
        bm.faces.new([
            grid[0][k],
            grid[0][k + 1],
            grid[0][m - 2 - k],
            grid[0][m - 1 - k],
        ])
        bm.faces.new([
            grid[-1][k],
            grid[-1][m - 1 - k],
            grid[-1][m - 2 - k],
            grid[-1][k + 1],
        ])

    obj = new_mesh_obj(name, bm, col, mat=mat, smooth=True)
    add_mirror(obj, clip=True)
    if subsurf_lvl > 0:
        add_subsurf(obj, view=subsurf_lvl, render=subsurf_lvl + 1)
    return obj


def create_curve_tube(name, points, bevel_depth, mat, col, cyclic=False, mirror_x=False, order=4):
    curve = bpy.data.curves.new(name + "_Curve", type='CURVE')
    curve.dimensions = '3D'
    curve.resolution_u = 14
    curve.bevel_depth = bevel_depth
    curve.bevel_resolution = 6
    if hasattr(curve, "use_fill_caps"):
        curve.use_fill_caps = True

    spline = curve.splines.new('NURBS')
    spline.points.add(len(points) - 1)
    for idx, (x, y, z) in enumerate(points):
        spline.points[idx].co = (x, y, z, 1.0)
    spline.use_cyclic_u = cyclic
    if not cyclic:
        spline.use_endpoint_u = True
    spline.order_u = min(order, len(points))

    obj = bpy.data.objects.new(name, curve)
    col.objects.link(obj)
    if mat:
        obj.data.materials.append(mat)
    if mirror_x:
        add_mirror(obj, clip=False)
    return obj


def add_cylinder_bm(bm, p1, p2, r1, r2=None, segs=24, cap=True):
    if r2 is None:
        r2 = r1
    v1 = Vector(p1)
    v2 = Vector(p2)
    axis = v2 - v1
    length = axis.length
    if length < 1e-6:
        return
    axis.normalize()

    up = Vector((0, 0, 1)) if abs(axis.z) < 0.95 else Vector((0, 1, 0))
    u = axis.cross(up).normalized()
    v = axis.cross(u).normalized()

    ring1, ring2 = [], []
    for i in range(segs):
        ang = 2.0 * math.pi * i / segs
        ca, sa = math.cos(ang), math.sin(ang)
        d = u * ca + v * sa
        ring1.append(bm.verts.new(v1 + d * r1))
        ring2.append(bm.verts.new(v2 + d * r2))

    for i in range(segs):
        ni = (i + 1) % segs
        bm.faces.new([ring1[i], ring1[ni], ring2[ni], ring2[i]])

    if cap:
        c1 = bm.verts.new(v1)
        c2 = bm.verts.new(v2)
        for i in range(segs):
            ni = (i + 1) % segs
            bm.faces.new([c1, ring1[ni], ring1[i]])
            bm.faces.new([c2, ring2[i], ring2[ni]])


def revolve_profile_x(profile_xr, segs=48):
    """Obraca zamknięty profil 2D (x, r) wokół osi X (dla opon, felg, bębnów)."""
    bm = bmesh.new()
    n_p = len(profile_xr)
    rings = []
    for s in range(segs):
        ang = 2.0 * math.pi * s / segs
        ca, sa = math.cos(ang), math.sin(ang)
        ring = [bm.verts.new((x, r * ca, r * sa)) for (x, r) in profile_xr]
        rings.append(ring)

    for s in range(segs):
        ns = (s + 1) % segs
        for p in range(n_p):
            np = (p + 1) % n_p
            bm.faces.new([rings[s][p], rings[ns][p], rings[ns][np], rings[s][np]])

    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    return bm


# ==============================================================================
# 1. KAROSERIA GŁÓWNA, WNĘKI KÓŁ, WLOT NA MASCE I PODCIĘCIE GRILLA
# ==============================================================================
def grille_arch_points(y_pos, scale_x=1.0, scale_z=1.0, z_center=0.53):
    """Zwraca punkty charakterystycznego schodkowego obrysu grilla GT."""
    raw = [
        (0.00, -0.105),
        (0.24, -0.103),
        (0.41, -0.092),
        (0.46, -0.050),
        (0.45,  0.020),
        (0.39,  0.055),
        (0.27,  0.068),
        (0.16,  0.102),
        (0.00,  0.112),
        (-0.16, 0.102),
        (-0.27, 0.068),
        (-0.39, 0.055),
        (-0.45, 0.020),
        (-0.46, -0.050),
        (-0.41, -0.092),
        (-0.24, -0.103),
    ]
    return [(x * scale_x, y_pos, z_center + dz * scale_z) for (x, dz) in raw]


def build_main_body(col, mats):
    def st(y, z_un, ws, zs, wl, zl, wm, zm, wf, zf, wv, zv, wh, zh, zc):
        return [
            (0.0, y, z_un),
            (ws,  y, zs),
            (wl,  y, zl),
            (wm,  y, zm),
            (wf,  y, zf),
            (wv,  y, zv),
            (wh,  y, zh),
            (0.0, y, zc),
        ]

    # 15 stacji od przedniego pasa (-2.20 m) do tylnego pasa (+2.22 m)
    stations = [
        st(-2.20, 0.37, 0.50, 0.37, 0.72, 0.45, 0.77, 0.59, 0.64, 0.78, 0.45, 0.72, 0.27, 0.73, 0.74),
        st(-2.13, 0.34, 0.54, 0.34, 0.76, 0.44, 0.81, 0.60, 0.68, 0.79, 0.46, 0.74, 0.28, 0.75, 0.76),
        st(-1.96, 0.27, 0.60, 0.28, 0.81, 0.41, 0.84, 0.60, 0.72, 0.81, 0.49, 0.77, 0.29, 0.79, 0.80),
        st(-1.66, 0.22, 0.65, 0.23, 0.83, 0.39, 0.86, 0.60, 0.74, 0.82, 0.50, 0.79, 0.30, 0.82, 0.83),
        st(-1.28, 0.20, 0.67, 0.21, 0.84, 0.39, 0.87, 0.60, 0.75, 0.83, 0.51, 0.81, 0.30, 0.85, 0.86),
        st(-0.85, 0.20, 0.68, 0.21, 0.83, 0.38, 0.86, 0.60, 0.75, 0.83, 0.52, 0.83, 0.31, 0.87, 0.88),
        st(-0.52, 0.20, 0.68, 0.21, 0.82, 0.38, 0.85, 0.60, 0.75, 0.84, 0.55, 0.85, 0.32, 0.89, 0.90),
        st( 0.00, 0.20, 0.68, 0.21, 0.82, 0.38, 0.85, 0.60, 0.74, 0.83, 0.56, 0.83, 0.32, 0.83, 0.83),
        st( 0.56, 0.20, 0.68, 0.21, 0.83, 0.38, 0.86, 0.60, 0.75, 0.84, 0.56, 0.84, 0.32, 0.85, 0.85),
        st( 1.02, 0.21, 0.67, 0.22, 0.84, 0.39, 0.87, 0.61, 0.76, 0.85, 0.54, 0.84, 0.32, 0.86, 0.87),
        st( 1.28, 0.22, 0.66, 0.23, 0.84, 0.40, 0.87, 0.61, 0.75, 0.84, 0.52, 0.83, 0.31, 0.85, 0.86),
        st( 1.72, 0.26, 0.62, 0.27, 0.81, 0.42, 0.84, 0.60, 0.73, 0.81, 0.50, 0.79, 0.30, 0.80, 0.81),
        st( 2.04, 0.32, 0.56, 0.33, 0.76, 0.44, 0.79, 0.59, 0.69, 0.77, 0.47, 0.73, 0.28, 0.74, 0.75),
        st( 2.16, 0.36, 0.52, 0.37, 0.73, 0.45, 0.75, 0.58, 0.66, 0.74, 0.45, 0.68, 0.26, 0.68, 0.68),
        st( 2.22, 0.38, 0.49, 0.39, 0.70, 0.46, 0.73, 0.57, 0.64, 0.72, 0.43, 0.66, 0.24, 0.65, 0.65),
    ]

    body = create_half_loft("Body_Main", stations, col, mats["body_blue"], subsurf_lvl=2)

    # Przednie pontony reflektorów (idealne gniazda pod okrągłe lampy)
    bm_pod = bmesh.new()
    add_cylinder_bm(bm_pod, (0.63, -2.17, 0.67), (0.63, -1.78, 0.68), 0.112, 0.125, segs=32, cap=True)
    bmesh.ops.recalc_face_normals(bm_pod, faces=list(bm_pod.faces))
    pods = new_mesh_obj("Body_Headlight_Pods", bm_pod, col, mats["body_blue"])
    add_mirror(pods, clip=False)
    add_subsurf(pods, 1, 2)

    # Centralny wlot powietrza na masce (Hood Scoop)
    def sc_st(y, zb, wb, wm, zm, wt, zt, zc):
        return [
            (0.0, y, zb),
            (wb,  y, zb),
            (wm,  y, zm),
            (wt,  y, zt),
            (wt * 0.5, y, zc),
            (0.0, y, zc),
        ]

    scoop_stations = [
        sc_st(-1.53, 0.80, 0.21, 0.21, 0.85, 0.17, 0.885, 0.892),
        sc_st(-1.46, 0.80, 0.22, 0.22, 0.86, 0.18, 0.900, 0.908),
        sc_st(-1.18, 0.81, 0.21, 0.21, 0.87, 0.17, 0.912, 0.920),
        sc_st(-0.88, 0.83, 0.17, 0.17, 0.87, 0.13, 0.898, 0.904),
        sc_st(-0.70, 0.85, 0.12, 0.12, 0.87, 0.08, 0.880, 0.882),
    ]
    create_half_loft("Body_Hood_Scoop", scoop_stations, col, mats["body_blue"], subsurf_lvl=2)

    # Czarna wnęka wlotu na masce
    bm_sc_in = bmesh.new()
    v_sc = [
        bm_sc_in.verts.new((-0.17, -1.525, 0.82)),
        bm_sc_in.verts.new(( 0.17, -1.525, 0.82)),
        bm_sc_in.verts.new(( 0.15, -1.525, 0.885)),
        bm_sc_in.verts.new((-0.15, -1.525, 0.885)),
    ]
    bm_sc_in.faces.new(v_sc)
    new_mesh_obj("Hood_Scoop_Intake", bm_sc_in, col, mats["dark_trim"], smooth=False)

    # Obiekt tnący Boolean: 4 wnęki kół + otwór przedniego grilla
    bm_cut = bmesh.new()
    for sx in (-1.0, 1.0):
        for y_ax, r_arch in ((-1.28, 0.372), (1.28, 0.368)):
            add_cylinder_bm(
                bm_cut,
                (sx * 0.48, y_ax, 0.32),
                (sx * 1.02, y_ax, 0.32),
                r_arch,
                r_arch,
                segs=48,
                cap=True,
            )

    # Wycinka jamy przedniego grilla
    g_front = grille_arch_points(-2.30, scale_x=0.98, scale_z=0.96, z_center=0.53)
    g_back = grille_arch_points(-2.03, scale_x=0.95, scale_z=0.94, z_center=0.53)
    vf = [bm_cut.verts.new(p) for p in g_front]
    vb = [bm_cut.verts.new(p) for p in g_back]
    n_g = len(vf)
    for i in range(n_g):
        ni = (i + 1) % n_g
        bm_cut.faces.new([vf[i], vf[ni], vb[ni], vb[i]])
    bm_cut.faces.new(list(reversed(vf)))
    bm_cut.faces.new(vb)

    bmesh.ops.recalc_face_normals(bm_cut, faces=list(bm_cut.faces))
    cutter = new_mesh_obj("Cutter_Body_Openings", bm_cut, col, smooth=True)
    cutter.display_type = 'BOUNDS'
    cutter.hide_render = True
    try:
        cutter.hide_set(True)
    except Exception:
        pass

    bool_mod = body.modifiers.new("Cut_Openings", 'BOOLEAN')
    bool_mod.operation = 'DIFFERENCE'
    bool_mod.object = cutter
    bool_mod.solver = 'EXACT'

    edge_mod = body.modifiers.new("Crisp_Arches", 'EDGE_SPLIT')
    edge_mod.split_angle = math.radians(42.0)

    # Wewnętrzne czarne nadkola (osłony za kołami)
    bm_liner = bmesh.new()
    for y_ax, r_in in ((-1.28, 0.362), (1.28, 0.358)):
        add_cylinder_bm(bm_liner, (0.49, y_ax, 0.32), (0.81, y_ax, 0.32), r_in, r_in, segs=36, cap=True)
    bmesh.ops.recalc_face_normals(bm_liner, faces=list(bm_liner.faces))
    liners = new_mesh_obj("Body_Wheel_Liners", bm_liner, col, mats["dark_trim"])
    add_mirror(liners, clip=False)


# ==============================================================================
# 2. KABINA: CZARNY HARDTOP, SZYBY, CHROMOWANE RAMKI I WNĘTRZE
# ==============================================================================
def build_cabin_and_interior(col, mats):
    def cb_st(y, zb, wb, wm, zm, wr, zr, zc):
        return [
            (0.0, y, zb),
            (wb,  y, zb),
            (wm,  y, zm),
            (wr,  y, zr),
            (wr * 0.5, y, zc),
            (0.0, y, zc),
        ]

    # Przeszklona kopuła kabiny
    glass_stations = [
        cb_st(-0.54, 0.82, 0.62, 0.61, 0.89, 0.56, 0.94, 0.95),
        cb_st(-0.36, 0.82, 0.62, 0.59, 1.05, 0.53, 1.15, 1.17),
        cb_st(-0.18, 0.82, 0.63, 0.58, 1.12, 0.51, 1.27, 1.30),
        cb_st( 0.22, 0.81, 0.63, 0.58, 1.13, 0.50, 1.29, 1.32),
        cb_st( 0.62, 0.82, 0.61, 0.56, 1.10, 0.48, 1.24, 1.27),
        cb_st( 0.90, 0.82, 0.59, 0.55, 0.99, 0.48, 1.07, 1.09),
        cb_st( 1.12, 0.81, 0.56, 0.54, 0.87, 0.47, 0.90, 0.91),
    ]
    create_half_loft("Cabin_Glass", glass_stations, col, mats["glass"], subsurf_lvl=2)

    # Czarny błyszczący dach Hardtop + tylne słupki C
    bm_roof = bmesh.new()
    roof_rows = [
        [(-0.20, 1.308, 0.0), (-0.21, 1.296, 0.27), (-0.22, 1.274, 0.515)],
        [( 0.02, 1.326, 0.0), ( 0.02, 1.315, 0.27), ( 0.02, 1.290, 0.512)],
        [( 0.30, 1.324, 0.0), ( 0.30, 1.312, 0.26), ( 0.30, 1.286, 0.508)],
        [( 0.62, 1.276, 0.0), ( 0.62, 1.265, 0.25), ( 0.63, 1.242, 0.492)],
    ]
    r_grid = []
    for row in roof_rows:
        r_grid.append([bm_roof.verts.new((x, y, z)) for (y, z, x) in row])

    for i in range(len(r_grid) - 1):
        for k in range(len(r_grid[0]) - 1):
            bm_roof.faces.new([
                r_grid[i][k],
                r_grid[i][k + 1],
                r_grid[i + 1][k + 1],
                r_grid[i + 1][k],
            ])

    # Słupek C (spływający z dachu na tylne błotniki)
    cp_pts = [
        [(0.45, 0.60, 1.25), (0.495, 0.62, 1.24)],
        [(0.47, 0.84, 1.11), (0.555, 0.82, 1.04)],
        [(0.49, 1.10, 0.88), (0.600, 1.06, 0.85)],
    ]
    cp_grid = [[bm_roof.verts.new(p) for p in row] for row in cp_pts]
    for i in range(len(cp_grid) - 1):
        bm_roof.faces.new([cp_grid[i][0], cp_grid[i][1], cp_grid[i + 1][1], cp_grid[i + 1][0]])

    roof_obj = new_mesh_obj("Cabin_Black_Hardtop", bm_roof, col, mats["roof_black"])
    add_mirror(roof_obj, clip=True)
    sol = roof_obj.modifiers.new("Solidify", 'SOLIDIFY')
    sol.thickness = 0.018
    sol.offset = 1.0
    add_subsurf(roof_obj, 2, 3)

    # Chromowane ramki szyb i słupki A / B
    ws_frame = [
        (0.00, -0.545, 0.905),
        (0.32, -0.535, 0.895),
        (0.61, -0.500, 0.865),
        (0.515, -0.200, 1.275),
        (0.26, -0.195, 1.300),
        (0.00, -0.192, 1.306),
    ]
    create_curve_tube("Chrome_Windshield_Frame", ws_frame, 0.011, mats["chrome"], col, mirror_x=True)

    rw_frame = [
        (0.00, 0.63, 1.275),
        (0.24, 0.63, 1.265),
        (0.46, 0.64, 1.240),
        (0.51, 1.10, 0.875),
        (0.26, 1.12, 0.880),
        (0.00, 1.13, 0.882),
    ]
    create_curve_tube("Chrome_RearWindow_Frame", rw_frame, 0.010, mats["chrome"], col, mirror_x=True)

    side_win_upper = [
        (0.61, -0.49, 0.865),
        (0.515, -0.20, 1.275),
        (0.510,  0.25, 1.288),
        (0.495,  0.62, 1.240),
        (0.585,  0.86, 0.855),
        (0.615,  0.20, 0.845),
        (0.610, -0.49, 0.865),
    ]
    create_curve_tube("Chrome_SideWindow_Frame", side_win_upper, 0.009, mats["chrome"], col, mirror_x=True)

    b_pillar = [
        (0.605, 0.24, 0.845),
        (0.555, 0.25, 1.065),
        (0.510, 0.26, 1.285),
    ]
    create_curve_tube("Chrome_B_Pillar", b_pillar, 0.008, mats["chrome"], col, mirror_x=True, order=3)

    # Uproszczone wnętrze (widoczne przez szyby)
    bm_int = bmesh.new()
    # Deska rozdzielcza
    add_cylinder_bm(bm_int, (-0.56, -0.38, 0.80), (0.56, -0.38, 0.80), 0.11, 0.11, segs=18)
    # Dwa klasyczne fotele kubełkowe
    for sx in (-0.31, 0.31):
        add_cylinder_bm(bm_int, (sx, 0.12, 0.48), (sx, 0.46, 0.46), 0.21, 0.20, segs=16)
        add_cylinder_bm(bm_int, (sx, 0.42, 0.50), (sx, 0.54, 0.96), 0.19, 0.16, segs=16)
    bmesh.ops.recalc_face_normals(bm_int, faces=list(bm_int.faces))
    new_mesh_obj("Interior_Seats_Dash", bm_int, col, mats["leather"])

    # Drewniana kierownica po lewej stronie (-X)
    sw_pts = []
    sw_center = Vector((-0.32, -0.17, 0.83))
    for i in range(24):
        ang = 2.0 * math.pi * i / 24
        p = sw_center + Vector((0.17 * math.cos(ang), 0.06 * math.sin(ang), 0.16 * math.sin(ang)))
        sw_pts.append((p.x, p.y, p.z))
    create_curve_tube("Interior_Steering_Rim", sw_pts, 0.013, mats["wood"], col, cyclic=True)


# ==============================================================================
# 3. PRZEDNI GRILL, REFLEKTORY, TYLNE LAMPY, ZDERZAKI I DETALE CHROMOWANE
# ==============================================================================
def build_front_and_rear_details(col, mats):
    # Czarna ściana chłodnicy w głębi wnęki
    bm_rad = bmesh.new()
    rad_pts = grille_arch_points(-2.06, scale_x=1.02, scale_z=1.02, z_center=0.53)
    bm_rad.faces.new([bm_rad.verts.new(p) for p in reversed(rad_pts)])
    new_mesh_obj("Grille_Radiator_Backing", bm_rad, col, mats["dark_trim"], smooth=False)

    # Chromowana ramka grilla
    surround_pts = grille_arch_points(-2.175, scale_x=1.0, scale_z=1.0, z_center=0.53)
    create_curve_tube("Grille_Chrome_Surround", surround_pts, 0.016, mats["chrome"], col, cyclic=True)

    # Kratownica Egg-Crate (poziome i pionowe listwy chromowane)
    bm_bars = bmesh.new()
    for z_bar in (0.455, 0.490, 0.525, 0.560, 0.595):
        half_w = 0.43 if z_bar < 0.56 else (0.37 if z_bar < 0.59 else 0.24)
        add_cylinder_bm(bm_bars, (-half_w, -2.155, z_bar), (half_w, -2.155, z_bar), 0.0045, segs=8)

    for ix in range(-7, 8):
        x_bar = ix * 0.056
        ax = abs(x_bar)
        z_top = 0.635 - 0.16 * (ax / 0.44) ** 2
        z_bot = 0.432 + 0.03 * (ax / 0.44) ** 4
        add_cylinder_bm(bm_bars, (x_bar, -2.150, z_bot), (x_bar, -2.150, z_top), 0.0038, segs=8)

    bmesh.ops.recalc_face_normals(bm_bars, faces=list(bm_bars.faces))
    new_mesh_obj("Grille_EggCrate_Mesh", bm_bars, col, mats["chrome"])

    # Przednie reflektory + kierunkowskazy pod lampami
    ring_pts = [
        (0.63 + 0.102 * math.cos(a), -2.185, 0.67 + 0.102 * math.sin(a))
        for a in [2.0 * math.pi * i / 24 for i in range(24)]
    ]
    create_curve_tube("Headlight_Chrome_Bezels", ring_pts, 0.014, mats["chrome"], col, cyclic=True, mirror_x=True)

    park_ring = [
        (0.63 + 0.034 * math.cos(a), -2.185, 0.505 + 0.034 * math.sin(a))
        for a in [2.0 * math.pi * i / 16 for i in range(16)]
    ]
    create_curve_tube("ParkingLight_Bezels", park_ring, 0.006, mats["chrome"], col, cyclic=True, mirror_x=True)

    bm_hl = bmesh.new()
    add_cylinder_bm(bm_hl, (0.63, -2.13, 0.67), (0.63, -2.195, 0.67), 0.096, 0.082, segs=28)
    add_cylinder_bm(bm_hl, (0.63, -2.16, 0.505), (0.63, -2.195, 0.505), 0.030, 0.024, segs=18)
    bmesh.ops.recalc_face_normals(bm_hl, faces=list(bm_hl.faces))
    hl_glass = new_mesh_obj("Headlight_Lenses", bm_hl, col, mats["headlight_lens"])
    add_mirror(hl_glass, clip=False)

    # Boczne kierunkowskazy na przednim błotniku
    bm_sm = bmesh.new()
    add_cylinder_bm(bm_sm, (0.835, -1.66, 0.68), (0.858, -1.66, 0.68), 0.016, 0.012, segs=14)
    bmesh.ops.recalc_face_normals(bm_sm, faces=list(bm_sm.faces))
    sm_obj = new_mesh_obj("Side_Amber_Markers", bm_sm, col, mats["amber"])
    add_mirror(sm_obj, clip=False)

    # Tylne pionowe lampy zespolone (chromowana oprawa + klosz bursztynowy i czerwony)
    tl_ring = [
        (0.655, 2.215, 0.555),
        (0.682, 2.210, 0.585),
        (0.684, 2.205, 0.695),
        (0.655, 2.202, 0.728),
        (0.626, 2.205, 0.695),
        (0.628, 2.210, 0.585),
    ]
    create_curve_tube("Taillight_Chrome_Bezels", tl_ring, 0.010, mats["chrome"], col, cyclic=True, mirror_x=True)

    bm_tl_red = bmesh.new()
    add_cylinder_bm(bm_tl_red, (0.655, 2.18, 0.60), (0.655, 2.225, 0.60), 0.025, 0.021, segs=18)
    add_cylinder_bm(bm_tl_red, (0.655, 2.18, 0.64), (0.655, 2.225, 0.64), 0.025, 0.021, segs=18)
    bmesh.ops.recalc_face_normals(bm_tl_red, faces=list(bm_tl_red.faces))
    tl_r = new_mesh_obj("Taillight_Red_Lenses", bm_tl_red, col, mats["tail_red"])
    add_mirror(tl_r, clip=False)

    bm_tl_amb = bmesh.new()
    add_cylinder_bm(bm_tl_amb, (0.655, 2.18, 0.69), (0.655, 2.222, 0.69), 0.023, 0.019, segs=18)
    bmesh.ops.recalc_face_normals(bm_tl_amb, faces=list(bm_tl_amb.faces))
    tl_a = new_mesh_obj("Taillight_Amber_Lenses", bm_tl_amb, col, mats["amber"])
    add_mirror(tl_a, clip=False)

    # Przedni i tylny chromowany zderzak z zawiniętymi końcami + pionowe kły (Overriders)
    front_bumper = [
        ( 0.81, -1.92, 0.395),
        ( 0.77, -2.14, 0.395),
        ( 0.56, -2.25, 0.395),
        ( 0.00, -2.27, 0.395),
        (-0.56, -2.25, 0.395),
        (-0.77, -2.14, 0.395),
        (-0.81, -1.92, 0.395),
    ]
    create_curve_tube("Bumper_Front_Blade", front_bumper, 0.032, mats["chrome"], col)

    rear_bumper = [
        ( 0.81, 1.92, 0.405),
        ( 0.77, 2.15, 0.405),
        ( 0.56, 2.26, 0.405),
        ( 0.00, 2.28, 0.405),
        (-0.56, 2.26, 0.405),
        (-0.77, 2.15, 0.405),
        (-0.81, 1.92, 0.405),
    ]
    create_curve_tube("Bumper_Rear_Blade", rear_bumper, 0.032, mats["chrome"], col)

    overrider_f = [
        (0.43, -2.23, 0.33),
        (0.43, -2.29, 0.41),
        (0.43, -2.25, 0.51),
    ]
    create_curve_tube("Bumper_Front_Overriders", overrider_f, 0.024, mats["chrome"], col, mirror_x=True, order=3)

    overrider_r = [
        (0.44, 2.24, 0.34),
        (0.44, 2.30, 0.42),
        (0.44, 2.26, 0.52),
    ]
    create_curve_tube("Bumper_Rear_Overriders", overrider_r, 0.024, mats["chrome"], col, mirror_x=True, order=3)

    # Boczna listwa chromowana, boczne skrzela, klamki, lusterko, emblematy i wydechy
    side_trim = [
        (0.76, -2.06, 0.720),
        (0.84, -1.55, 0.730),
        (0.86, -0.80, 0.732),
        (0.85,  0.10, 0.730),
        (0.86,  1.10, 0.732),
        (0.79,  1.85, 0.722),
        (0.71,  2.14, 0.710),
    ]
    create_curve_tube("Chrome_Side_Waistline", side_trim, 0.007, mats["chrome"], col, mirror_x=True)

    # Boczne wloty za przednim kołem (Fender Vents)
    bm_vent = bmesh.new()
    v_pts = [
        bm_vent.verts.new((0.858, -0.96, 0.665)),
        bm_vent.verts.new((0.858, -0.70, 0.670)),
        bm_vent.verts.new((0.855, -0.72, 0.710)),
        bm_vent.verts.new((0.855, -0.98, 0.705)),
    ]
    bm_vent.faces.new(v_pts)
    vent_back = new_mesh_obj("Side_Fender_Vent_Slot", bm_vent, col, mats["dark_trim"], smooth=False)
    add_mirror(vent_back, clip=False)

    for z_strake in (0.680, 0.696):
        create_curve_tube(
            f"Side_Vent_Strake_{z_strake:.3f}",
            [(0.862, -0.98, z_strake), (0.862, -0.69, z_strake + 0.004)],
            0.0045,
            mats["chrome"],
            col,
            mirror_x=True,
            order=2,
        )

    # Klamki drzwi + klasyczne okrągłe lusterko boczne kierowcy
    handle_pts = [
        (0.850, 0.30, 0.755),
        (0.875, 0.33, 0.755),
        (0.875, 0.43, 0.755),
        (0.848, 0.45, 0.755),
    ]
    create_curve_tube("Chrome_Door_Handles", handle_pts, 0.0065, mats["chrome"], col, mirror_x=True)

    bm_mir = bmesh.new()
    add_cylinder_bm(bm_mir, (-0.82, -0.42, 0.84), (-0.89, -0.40, 0.91), 0.006, 0.005, segs=10)
    add_cylinder_bm(bm_mir, (-0.89, -0.41, 0.91), (-0.89, -0.38, 0.91), 0.045, 0.032, segs=20)
    bmesh.ops.recalc_face_normals(bm_mir, faces=list(bm_mir.faces))
    new_mesh_obj("Chrome_Driver_Mirror", bm_mir, col, mats["chrome"])

    # Emblematy skrzydlate na przodzie i klapie bagażnika
    create_curve_tube(
        "Front_Winged_Badge",
        [(-0.085, -2.182, 0.708), (0.0, -2.190, 0.702), (0.085, -2.182, 0.708)],
        0.0045,
        mats["chrome"],
        col,
        order=3,
    )
    create_curve_tube(
        "Rear_Winged_Badge",
        [(-0.080, 2.210, 0.618), (0.0, 2.218, 0.612), (0.080, 2.210, 0.618)],
        0.0045,
        mats["chrome"],
        col,
        order=3,
    )

    # Poczwórne chromowane końcówki wydechu (po dwie na stronę)
    bm_ex = bmesh.new()
    bm_ex_in = bmesh.new()
    for x_pipe in (0.44, 0.50):
        add_cylinder_bm(bm_ex, (x_pipe, 1.95, 0.285), (x_pipe, 2.29, 0.285), 0.021, 0.021, segs=18)
        add_cylinder_bm(bm_ex_in, (x_pipe, 2.24, 0.285), (x_pipe, 2.292, 0.285), 0.016, 0.016, segs=16)
    bmesh.ops.recalc_face_normals(bm_ex, faces=list(bm_ex.faces))
    bmesh.ops.recalc_face_normals(bm_ex_in, faces=list(bm_ex_in.faces))
    ex_out = new_mesh_obj("Exhaust_Chrome_Tips", bm_ex, col, mats["chrome"])
    ex_in = new_mesh_obj("Exhaust_Inner_Bore", bm_ex_in, col, mats["dark_trim"])
    add_mirror(ex_out, clip=False)
    add_mirror(ex_in, clip=False)


# ==============================================================================
# 4. KOŁA SZPRYCHOWE (48 SZPRYCH 3D + NAKRĘTKA MOTYLKOWA + BIEŻNIK)
# ==============================================================================
def build_wire_wheels(col, mats):
    # Profil opony z rowkami bieżnika obracany wokół osi X (+X = na zewnątrz)
    tire_profile = [
        (-0.082, 0.205),
        (-0.098, 0.245),
        (-0.102, 0.292),
        (-0.088, 0.324),
        (-0.055, 0.330),
        (-0.046, 0.323),
        (-0.038, 0.330),
        (-0.010, 0.331),
        (-0.004, 0.323),
        ( 0.004, 0.323),
        ( 0.010, 0.331),
        ( 0.038, 0.330),
        ( 0.046, 0.323),
        ( 0.055, 0.330),
        ( 0.088, 0.324),
        ( 0.102, 0.292),
        ( 0.098, 0.245),
        ( 0.082, 0.205),
        ( 0.065, 0.198),
        (-0.065, 0.198),
    ]
    bm_tire = revolve_profile_x(tire_profile, segs=56)
    tire_mesh = bpy.data.meshes.new("GT_Tire_Mesh")
    bm_tire.to_mesh(tire_mesh)
    bm_tire.free()
    tire_mesh.materials.append(mats["rubber"])

    # Obręcz chromowana + centralna piasta + motylek + szprychy
    rim_profile = [
        (-0.084, 0.194),
        (-0.084, 0.209),
        (-0.068, 0.208),
        (-0.055, 0.196),
        ( 0.055, 0.196),
        ( 0.072, 0.208),
        ( 0.084, 0.210),
        ( 0.084, 0.197),
        ( 0.055, 0.188),
        (-0.055, 0.188),
    ]
    bm_wheel = revolve_profile_x(rim_profile, segs=48)

    # Centralna piasta i nakrętka motylkowa (Knock-off spinner)
    add_cylinder_bm(bm_wheel, (-0.045, 0.0, 0.0), (0.078, 0.0, 0.0), 0.056, 0.044, segs=28)
    add_cylinder_bm(bm_wheel, (0.075, 0.0, 0.0), (0.098, 0.0, 0.0), 0.035, 0.024, segs=24)
    # Dwa skrzydełka nakrętki motylkowej
    add_cylinder_bm(bm_wheel, (0.086, -0.062, 0.0), (0.092, 0.062, 0.0), 0.010, 0.010, segs=10)

    # 48 zaplatanych szprych (24 rząd zewnętrzny + 24 rząd wewnętrzny)
    for i in range(24):
        base_ang = 2.0 * math.pi * i / 24
        twist = 0.48 if (i % 2 == 0) else -0.48

        # Rząd zewnętrzny
        p_hub_out = (0.068, 0.044 * math.cos(base_ang), 0.044 * math.sin(base_ang))
        p_rim_out = (0.046, 0.192 * math.cos(base_ang + twist), 0.192 * math.sin(base_ang + twist))
        add_cylinder_bm(bm_wheel, p_hub_out, p_rim_out, 0.0023, 0.0021, segs=6, cap=False)

        # Rząd wewnętrzny
        in_ang = base_ang + (math.pi / 24.0)
        in_twist = -0.56 if (i % 2 == 0) else 0.56
        p_hub_in = (-0.025, 0.053 * math.cos(in_ang), 0.053 * math.sin(in_ang))
        p_rim_in = (-0.018, 0.192 * math.cos(in_ang + in_twist), 0.192 * math.sin(in_ang + in_twist))
        add_cylinder_bm(bm_wheel, p_hub_in, p_rim_in, 0.0023, 0.0021, segs=6, cap=False)

    bmesh.ops.recalc_face_normals(bm_wheel, faces=list(bm_wheel.faces))
    chrome_wheel_mesh = bpy.data.meshes.new("GT_WireWheel_Chrome_Mesh")
    bm_wheel.to_mesh(chrome_wheel_mesh)
    bm_wheel.free()
    chrome_wheel_mesh.materials.append(mats["chrome"])

    # Tarcza hamulcowa za szprychami
    bm_disc = bmesh.new()
    add_cylinder_bm(bm_disc, (-0.055, 0.0, 0.0), (-0.035, 0.0, 0.0), 0.145, 0.145, segs=32)
    bmesh.ops.recalc_face_normals(bm_disc, faces=list(bm_disc.faces))
    disc_mesh = bpy.data.meshes.new("GT_BrakeDisc_Mesh")
    bm_disc.to_mesh(disc_mesh)
    bm_disc.free()
    disc_mesh.materials.append(mats["brake_iron"])

    # Instancjonowanie 4 kół w nadkolach
    wheel_positions = [
        ("FL", (-0.75, -1.28, 0.33), math.pi),
        ("FR", ( 0.75, -1.28, 0.33), 0.0),
        ("RL", (-0.75,  1.28, 0.33), math.pi),
        ("RR", ( 0.75,  1.28, 0.33), 0.0),
    ]

    for tag, loc, rot_z in wheel_positions:
        for part_name, mesh_data in (
            (f"Wheel_{tag}_Tire", tire_mesh),
            (f"Wheel_{tag}_SpokesRim", chrome_wheel_mesh),
            (f"Wheel_{tag}_Brake", disc_mesh),
        ):
            obj = bpy.data.objects.new(part_name, mesh_data)
            obj.location = loc
            obj.rotation_euler = (0.0, 0.0, rot_z)
            col.objects.link(obj)
            shade_smooth(obj)


# ==============================================================================
# 5. PODŁOGA STUDYJNA, ŚWIATŁA AREA I KAMERA FRONT 3/4
# ==============================================================================
def build_studio_scene(col, mats):
    bm_fl = bmesh.new()
    r_fl = 9.0
    v_fl = [
        bm_fl.verts.new((-r_fl, -r_fl, 0.0)),
        bm_fl.verts.new(( r_fl, -r_fl, 0.0)),
        bm_fl.verts.new(( r_fl,  r_fl, 0.0)),
        bm_fl.verts.new((-r_fl,  r_fl, 0.0)),
    ]
    bm_fl.faces.new(v_fl)
    new_mesh_obj("Studio_Floor", bm_fl, col, mats["floor"], smooth=False)

    lights_cfg = [
        ("Studio_Key_Light",  (-3.8, -3.5, 2.8), 650.0, 3.5, (1.0, 0.98, 0.95)),
        ("Studio_Fill_Light", ( 4.2, -2.2, 2.2), 350.0, 4.0, (0.92, 0.96, 1.0)),
        ("Studio_Rim_Top",    ( 0.0,  1.8, 3.6), 500.0, 4.5, (1.0, 1.0, 1.0)),
    ]
    target = Vector((0.0, 0.0, 0.65))
    for l_name, loc, energy, size, color in lights_cfg:
        ldata = bpy.data.lights.new(name=l_name, type='AREA')
        ldata.energy = energy
        ldata.size = size
        ldata.color = color
        lobj = bpy.data.objects.new(name=l_name, object_data=ldata)
        lobj.location = loc
        direction = target - Vector(loc)
        lobj.rotation_euler = direction.to_track_quat('-Z', 'Y').to_euler()
        col.objects.link(lobj)

    cam_data = bpy.data.cameras.new("Studio_Camera_3_4")
    cam_data.lens = 52.0
    cam_obj = bpy.data.objects.new("Studio_Camera_3_4", cam_data)
    cam_obj.location = (-3.55, -4.35, 1.38)
    cam_dir = Vector((0.0, -0.05, 0.62)) - cam_obj.location
    cam_obj.rotation_euler = cam_dir.to_track_quat('-Z', 'Y').to_euler()
    col.objects.link(cam_obj)
    bpy.context.scene.camera = cam_obj


# ==============================================================================
# URUCHOMIENIE GENERATORA
# ==============================================================================
def main():
    col = setup_collection()
    mats = create_materials()
    build_main_body(col, mats)
    build_cabin_and_interior(col, mats)
    build_front_and_rear_details(col, mats)
    build_wire_wheels(col, mats)
    build_studio_scene(col, mats)
    print("Model GTA2 Classic GT wygenerowany pomyślnie w kolekcji:", COLLECTION_NAME)


if __name__ == "__main__":
    main()
