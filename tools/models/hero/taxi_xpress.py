import bpy
import bmesh
import math
from mathutils import Vector, Matrix


# ==============================================================================
# 1. CZYSZCZENIE POPRZEDNIEJ WERSJI I POMOCNIKI KOMPATYBILNOŚCI (Blender 3.x-5.x)
# ==============================================================================

def cleanup_previous():
    if bpy.context.active_object and bpy.context.active_object.mode != 'OBJECT':
        bpy.ops.object.mode_set(mode='OBJECT')

    # Usunięcie domyślnego sześcianu, jeśli scena jest świeża
    if "Cube" in bpy.data.objects and len(bpy.data.objects) <= 3:
        bpy.data.objects.remove(bpy.data.objects["Cube"], do_unlink=True)

    for col_name in ("Taxi_Xpress", "Taxi_Studio"):
        if col_name in bpy.data.collections:
            col = bpy.data.collections[col_name]
            for obj in list(col.objects):
                bpy.data.objects.remove(obj, do_unlink=True)
            bpy.data.collections.remove(col)

    for mat in list(bpy.data.materials):
        if mat.name.startswith("TX_"):
            bpy.data.materials.remove(mat)


def set_bsdf(bsdf, **kwargs):
    """Bezpieczne ustawianie wejść Principled BSDF niezależnie od wersji Blendera."""
    mapping = {
        "base_color": ["Base Color"],
        "metallic": ["Metallic"],
        "roughness": ["Roughness"],
        "ior": ["IOR"],
        "specular": ["Specular IOR Level", "Specular"],
        "transmission": ["Transmission Weight", "Transmission"],
        "coat": ["Coat Weight", "Clearcoat"],
        "coat_roughness": ["Coat Roughness", "Clearcoat Roughness"],
        "emission_color": ["Emission Color", "Emission"],
        "emission_strength": ["Emission Strength"],
    }
    for key, val in kwargs.items():
        for socket_name in mapping.get(key, [key]):
            if socket_name in bsdf.inputs:
                bsdf.inputs[socket_name].default_value = val
                break


def smooth_mesh(mesh):
    for poly in mesh.polygons:
        poly.use_smooth = True


def create_obj(name, mesh, collection, parent=None, materials=None):
    obj = bpy.data.objects.new(name, mesh)
    collection.objects.link(obj)
    if parent:
        obj.parent = parent
    if materials:
        for m in materials:
            obj.data.materials.append(m)
    return obj


def add_mirror(obj, clip=True):
    mod = obj.modifiers.new(name="Mirror", type='MIRROR')
    mod.use_axis[0] = True
    mod.use_clip = clip
    mod.merge_threshold = 0.001
    return mod


def add_subsurf(obj, levels=2, render_levels=3):
    mod = obj.modifiers.new(name="Subsurf", type='SUBSURF')
    mod.levels = levels
    mod.render_levels = render_levels
    return mod


def add_edge_split(obj, angle_deg=42.0):
    mod = obj.modifiers.new(name="EdgeSplit", type='EDGE_SPLIT')
    mod.split_angle = math.radians(angle_deg)
    return mod


# ==============================================================================
# 2. PROCEDURALNE MATERIAŁY PBR
# ==============================================================================

def build_materials():
    mats = {}

    # 1. Żółty lakier taksówki z lekką patyną i lakierem bezbarwnym (clearcoat)
    m_yellow = bpy.data.materials.new("TX_Taxi_Yellow")
    m_yellow.use_nodes = True
    nt = m_yellow.node_tree
    bsdf = nt.nodes.get("Principled BSDF")

    tex_coord = nt.nodes.new("ShaderNodeTexCoord")
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 6.5
    noise.inputs["Detail"].default_value = 8.0
    noise.inputs["Roughness"].default_value = 0.65

    ramp_col = nt.nodes.new("ShaderNodeValToRGB")
    ramp_col.color_ramp.elements[0].position = 0.30
    ramp_col.color_ramp.elements[0].color = (0.70, 0.33, 0.02, 1.0)
    ramp_col.color_ramp.elements[1].position = 0.72
    ramp_col.color_ramp.elements[1].color = (0.85, 0.46, 0.045, 1.0)

    ramp_rough = nt.nodes.new("ShaderNodeValToRGB")
    ramp_rough.color_ramp.elements[0].position = 0.25
    ramp_rough.color_ramp.elements[0].color = (0.18, 0.18, 0.18, 1.0)
    ramp_rough.color_ramp.elements[1].position = 0.75
    ramp_rough.color_ramp.elements[1].color = (0.30, 0.30, 0.30, 1.0)

    nt.links.new(tex_coord.outputs["Object"], noise.inputs["Vector"])
    nt.links.new(noise.outputs["Fac"], ramp_col.inputs["Fac"])
    nt.links.new(noise.outputs["Fac"], ramp_rough.inputs["Fac"])
    nt.links.new(ramp_col.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(ramp_rough.outputs["Color"], bsdf.inputs["Roughness"])
    set_bsdf(bsdf, metallic=0.05, coat=0.65, coat_roughness=0.08)
    mats["yellow"] = m_yellow

    # 2. Szachownica (UV + przesunięcie Z=0.5 eliminujące artefakty na płaszczyźnie 0)
    m_check = bpy.data.materials.new("TX_Checker_Stripe")
    m_check.use_nodes = True
    nt = m_check.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Location"].default_value = (0.0, 0.0, 0.5)
    chk = nt.nodes.new("ShaderNodeTexChecker")
    chk.inputs["Scale"].default_value = 1.0
    chk.inputs["Color1"].default_value = (0.025, 0.025, 0.028, 1.0)
    chk.inputs["Color2"].default_value = (0.86, 0.84, 0.78, 1.0)
    nt.links.new(tc.outputs["UV"], mp.inputs["Vector"])
    nt.links.new(mp.outputs["Vector"], chk.inputs["Vector"])
    nt.links.new(chk.outputs["Color"], bsdf.inputs["Base Color"])
    set_bsdf(bsdf, metallic=0.0, roughness=0.24, coat=0.5, coat_roughness=0.1)
    mats["checker"] = m_check

    # 3. Chrom
    m_chrome = bpy.data.materials.new("TX_Chrome")
    m_chrome.use_nodes = True
    set_bsdf(
        m_chrome.node_tree.nodes.get("Principled BSDF"),
        base_color=(0.88, 0.89, 0.91, 1.0),
        metallic=1.0,
        roughness=0.08,
    )
    mats["chrome"] = m_chrome

    # 4. Ciemna stal (felgi, wnęka grilla, obudowa koguta, podwozie)
    m_dark = bpy.data.materials.new("TX_Dark_Steel")
    m_dark.use_nodes = True
    set_bsdf(
        m_dark.node_tree.nodes.get("Principled BSDF"),
        base_color=(0.065, 0.07, 0.075, 1.0),
        metallic=0.55,
        roughness=0.38,
    )
    mats["dark_metal"] = m_dark

    # 5. Guma (opony, uszczelki szyb, szczeliny)
    m_rubber = bpy.data.materials.new("TX_Rubber")
    m_rubber.use_nodes = True
    set_bsdf(
        m_rubber.node_tree.nodes.get("Principled BSDF"),
        base_color=(0.025, 0.025, 0.028, 1.0),
        metallic=0.0,
        roughness=0.72,
    )
    mats["rubber"] = m_rubber

    # 6. Przyciemniane szkło kabiny
    m_glass = bpy.data.materials.new("TX_Cabin_Glass")
    m_glass.use_nodes = True
    set_bsdf(
        m_glass.node_tree.nodes.get("Principled BSDF"),
        base_color=(0.02, 0.028, 0.035, 1.0),
        metallic=0.0,
        roughness=0.05,
        ior=1.48,
        transmission=0.35,
        coat=0.8,
    )
    mats["glass"] = m_glass

    # 7. Reflektory przednie i halogeny
    m_head = bpy.data.materials.new("TX_Headlight_Glow")
    m_head.use_nodes = True
    set_bsdf(
        m_head.node_tree.nodes.get("Principled BSDF"),
        base_color=(1.0, 0.94, 0.80, 1.0),
        roughness=0.1,
        emission_color=(1.0, 0.88, 0.62, 1.0),
        emission_strength=7.5,
    )
    mats["headlight"] = m_head

    # 8. Tylne lampy
    m_tail = bpy.data.materials.new("TX_Taillight_Glow")
    m_tail.use_nodes = True
    set_bsdf(
        m_tail.node_tree.nodes.get("Principled BSDF"),
        base_color=(0.8, 0.02, 0.015, 1.0),
        roughness=0.12,
        emission_color=(1.0, 0.05, 0.02, 1.0),
        emission_strength=4.5,
    )
    mats["taillight"] = m_tail

    # 9. Podświetlany panel koguta TAXI
    m_sign = bpy.data.materials.new("TX_Sign_Glow")
    m_sign.use_nodes = True
    set_bsdf(
        m_sign.node_tree.nodes.get("Principled BSDF"),
        base_color=(1.0, 0.95, 0.84, 1.0),
        roughness=0.25,
        emission_color=(1.0, 0.91, 0.74, 1.0),
        emission_strength=5.5,
    )
    mats["sign_glow"] = m_sign

    # 10. Litery TAXI
    m_txt = bpy.data.materials.new("TX_Sign_Text")
    m_txt.use_nodes = True
    set_bsdf(
        m_txt.node_tree.nodes.get("Principled BSDF"),
        base_color=(0.02, 0.02, 0.02, 1.0),
        roughness=0.45,
    )
    mats["sign_text"] = m_txt

    return mats


# ==============================================================================
# 3. GŁÓWNA KAROSERIA FASTBACK Z WPUSZCZANYMI SZYBAMI I USZCZELKAMI
# ==============================================================================

def build_main_body(col, root, mats):
    """
    Buduje połowę głównego kadłuba (15 stacji x 7 punktów profilu) z odbiciem
    lustrzanym, wyoblonym dziobem V, dzieloną szybą V i opadającym tyłem fastback.
    """
    # Każda stacja ma 7 punktów (j = 0..6):
    # j=0: dół środek (x=0) | j=1: próg | j=2: dolny bok | j=3: linia pasa (beltline)
    # j=4: słupek / krawędź dachu | j=5: łuk dachu / tylna szyba | j=6: góra środek (x=0)
    stations = [
        # i=0: Dziób V za grillem
        [(0.0, -2.26, 0.31), (0.25, -2.06, 0.31), (0.33, -2.04, 0.54), (0.34, -2.06, 0.88),
         (0.25, -2.11, 0.93), (0.13, -2.18, 0.95), (0.0, -2.23, 0.96)],
        # i=1: Pętla podtrzymująca przód maski
        [(0.0, -2.04, 0.29), (0.33, -1.91, 0.29), (0.41, -1.89, 0.56), (0.41, -1.91, 0.91),
         (0.32, -1.94, 0.96), (0.17, -1.99, 0.98), (0.0, -2.03, 0.99)],
        # i=2: Maska nad przednią osią
        [(0.0, -1.42, 0.28), (0.48, -1.42, 0.28), (0.55, -1.42, 0.58), (0.55, -1.42, 0.96),
         (0.45, -1.42, 1.01), (0.24, -1.42, 1.035), (0.0, -1.42, 1.045)],
        # i=3: Tylna część maski
        [(0.0, -0.94, 0.27), (0.64, -0.92, 0.27), (0.71, -0.92, 0.59), (0.68, -0.92, 1.00),
         (0.57, -0.92, 1.05), (0.31, -0.93, 1.075), (0.0, -0.95, 1.085)],
        # i=4: Podszybie (cowl)
        [(0.0, -0.79, 0.26), (0.71, -0.68, 0.27), (0.78, -0.68, 0.60), (0.73, -0.68, 1.02),
         (0.63, -0.68, 1.065), (0.34, -0.73, 1.085), (0.0, -0.79, 1.095)],
        # i=5: Dolna krawędź dzielonej przedniej szyby V
        [(0.0, -0.74, 0.26), (0.73, -0.63, 0.27), (0.80, -0.63, 0.60), (0.74, -0.63, 1.025),
         (0.64, -0.63, 1.075), (0.35, -0.68, 1.095), (0.0, -0.74, 1.105)],
        # i=6: Górna krawędź przedniej szyby / początek dachu
        [(0.0, -0.45, 0.26), (0.76, -0.36, 0.27), (0.83, -0.36, 0.60), (0.76, -0.36, 1.035),
         (0.59, -0.36, 1.40), (0.38, -0.41, 1.505), (0.0, -0.45, 1.53)],
        # i=7: Środek przednich drzwi
        [(0.0, -0.02, 0.26), (0.77, -0.02, 0.27), (0.84, -0.02, 0.60), (0.77, -0.02, 1.035),
         (0.59, -0.02, 1.43), (0.39, -0.02, 1.54), (0.0, -0.02, 1.56)],
        # i=8: Słupek B - przód
        [(0.0, 0.26, 0.26), (0.77, 0.26, 0.27), (0.84, 0.26, 0.60), (0.77, 0.26, 1.03),
         (0.59, 0.26, 1.425), (0.39, 0.26, 1.535), (0.0, 0.26, 1.555)],
        # i=9: Słupek B - tył
        [(0.0, 0.35, 0.26), (0.77, 0.35, 0.27), (0.84, 0.35, 0.60), (0.77, 0.35, 1.03),
         (0.59, 0.35, 1.42), (0.39, 0.35, 1.53), (0.0, 0.35, 1.55)],
        # i=10: Tylne drzwi / górna krawędź tylnej szyby
        [(0.0, 0.72, 0.26), (0.75, 0.72, 0.27), (0.82, 0.72, 0.60), (0.76, 0.72, 1.015),
         (0.58, 0.72, 1.35), (0.43, 0.72, 1.45), (0.0, 0.72, 1.475)],
        # i=11: Słupek C / dolna krawędź tylnej szyby
        [(0.0, 1.15, 0.27), (0.71, 1.15, 0.27), (0.78, 1.15, 0.59), (0.73, 1.15, 0.98),
         (0.57, 1.15, 1.18), (0.42, 1.18, 1.24), (0.0, 1.20, 1.26)],
        # i=12: Klapa bagażnika fastback
        [(0.0, 1.64, 0.28), (0.65, 1.64, 0.29), (0.72, 1.64, 0.56), (0.67, 1.64, 0.89),
         (0.53, 1.64, 0.98), (0.35, 1.66, 1.02), (0.0, 1.68, 1.035)],
        # i=13: Dolne zejście fastbacka
        [(0.0, 2.06, 0.30), (0.56, 2.03, 0.31), (0.63, 2.03, 0.51), (0.58, 2.03, 0.72),
         (0.45, 2.04, 0.77), (0.27, 2.06, 0.79), (0.0, 2.08, 0.80)],
        # i=14: Tylny pas pod zderzakiem
        [(0.0, 2.27, 0.33), (0.44, 2.17, 0.33), (0.50, 2.17, 0.45), (0.46, 2.18, 0.56),
         (0.35, 2.21, 0.60), (0.20, 2.25, 0.62), (0.0, 2.28, 0.63)],
    ]

    bm = bmesh.new()
    v_grid = []
    for st in stations:
        row = [bm.verts.new(co) for co in st]
        v_grid.append(row)

    face_grid = {}
    num_st = len(stations)
    for i in range(num_st - 1):
        for j in range(6):
            f = bm.faces.new((
                v_grid[i][j],
                v_grid[i + 1][j],
                v_grid[i + 1][j + 1],
                v_grid[i][j + 1],
            ))
            f.material_index = 0
            face_grid[(i, j)] = f

    # Zamknięcie przodu (4 czworokąty na osi X=0)
    fc2 = bm.verts.new((0.0, -2.25, 0.54))
    fc3 = bm.verts.new((0.0, -2.26, 0.88))
    fc4 = bm.verts.new((0.0, -2.24, 0.93))
    s0 = v_grid[0]
    for quad in [
        (s0[0], s0[1], s0[2], fc2),
        (fc2, s0[2], s0[3], fc3),
        (fc3, s0[3], s0[4], fc4),
        (fc4, s0[4], s0[5], s0[6]),
    ]:
        f = bm.faces.new(quad)
        f.material_index = 0

    # Zamknięcie tyłu (4 czworokąty na osi X=0)
    rc2 = bm.verts.new((0.0, 2.28, 0.45))
    rc3 = bm.verts.new((0.0, 2.29, 0.56))
    rc4 = bm.verts.new((0.0, 2.285, 0.60))
    sn = v_grid[-1]
    for quad in [
        (sn[0], rc2, sn[2], sn[1]),
        (rc2, rc3, sn[3], sn[2]),
        (rc3, rc4, sn[4], sn[3]),
        (rc4, sn[6], sn[5], sn[4]),
    ]:
        f = bm.faces.new(quad)
        f.material_index = 0

    # Funkcja pomocnicza: trzystopniowy inset okien (rant lakieru -> uszczelka -> szkło)
    def inset_window(coords, split_at_center=True):
        win_faces = [face_grid[c] for c in coords]
        # 1. Pętla trzymająca krawędź lakieru
        bmesh.ops.inset_region(
            bm, faces=win_faces, thickness=0.015, depth=0.0,
            use_boundary=split_at_center, use_even_offset=True
        )
        # 2. Wpuszczona gumowa uszczelka (materiał 2 = rubber)
        ret_seal = bmesh.ops.inset_region(
            bm, faces=win_faces, thickness=0.016, depth=-0.020,
            use_boundary=split_at_center, use_even_offset=True
        )
        for f in ret_seal["faces"]:
            f.material_index = 2
        # 3. Pętla napinająca taflę szkła (materiał 1 = glass)
        ret_glass_rim = bmesh.ops.inset_region(
            bm, faces=win_faces, thickness=0.010, depth=0.0,
            use_boundary=split_at_center, use_even_offset=True
        )
        for f in ret_glass_rim["faces"]:
            f.material_index = 1
        for f in win_faces:
            f.material_index = 1

    # Dzielona przednia szyba V (split_at_center=True tworzy słupek środkowy!)
    inset_window([(5, 4), (5, 5)], split_at_center=True)
    # Przednie okno boczne (drzwi przednie)
    inset_window([(6, 3), (7, 3)], split_at_center=True)
    # Tylne okno boczne (za słupkiem B w segmencie 8)
    inset_window([(9, 3), (10, 3)], split_at_center=True)
    # Pojedyncza zaokrąglona tylna szyba fastback (split_at_center=False łączy ją przez oś X=0)
    inset_window([(10, 5)], split_at_center=False)

    mesh = bpy.data.meshes.new("Taxi_Body_Mesh")
    bm.to_mesh(mesh)
    bm.free()
    smooth_mesh(mesh)

    body = create_obj(
        "Karoseria_Glowna", mesh, col, root,
        materials=[mats["yellow"], mats["glass"], mats["rubber"]]
    )
    add_mirror(body, clip=True)
    add_subsurf(body, levels=2, render_levels=3)

    # Wewnętrzna ciemna wkładka kabiny (zapobiega prześwitywaniu tła przez szyby)
    bm_int = bmesh.new()
    bmesh.ops.create_cube(bm_int, size=1.0)
    for v in bm_int.verts:
        v.co.x *= 1.05
        v.co.y = v.co.y * 1.55 + 0.20
        v.co.z = v.co.z * 0.72 + 0.88
        if v.co.z > 1.0:
            v.co.x *= 0.78
            v.co.y *= 0.85
    m_int = bpy.data.meshes.new("Cabin_Interior_Mesh")
    bm_int.to_mesh(m_int)
    bm_int.free()
    create_obj("Wnetrze_Kabiny", m_int, col, root, materials=[mats["rubber"]])

    return body


# ==============================================================================
# 4. BŁOTNIKI PONTONOWE (PRZÓD I TYŁ) Z WYCIĘCIAMI NADKOLI I RANTAMI
# ==============================================================================

def create_lofted_solid(name, sections):
    """Tworzy zamkniętą bryłę z listy zamkniętych przekrojów o tej samej liczbie punktów."""
    bm = bmesh.new()
    rings = [[bm.verts.new(p) for p in sec] for sec in sections]
    n_pts = len(sections[0])

    for i in range(len(rings) - 1):
        for j in range(n_pts):
            jn = (j + 1) % n_pts
            bm.faces.new((rings[i][j], rings[i + 1][j], rings[i + 1][jn], rings[i][jn]))

    bm.faces.new(rings[0][::-1])
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    mesh = bpy.data.meshes.new(name + "_Mesh")
    bm.to_mesh(mesh)
    bm.free()
    smooth_mesh(mesh)
    return mesh


def make_fender_section(x_in, x_out, y, z_bot, z_top):
    xm = 0.5 * (x_in + x_out)
    zm = 0.5 * (z_bot + z_top)
    xr = 0.5 * (x_out - x_in)
    zr = 0.5 * (z_top - z_bot)
    return [
        (x_in, y, z_bot),
        (xm + 0.4 * xr, y, z_bot),
        (x_out, y, z_bot + 0.18 * zr),
        (x_out, y, zm + 0.25 * zr),
        (xm + 0.55 * xr, y, z_top - 0.08 * zr),
        (xm, y, z_top),
        (x_in + 0.15 * xr, y, z_top - 0.15 * zr),
        (x_in, y, zm),
    ]


def build_wheel_cutter(name, y_center, radius, x_min, x_max, col, root):
    """Tworzy profilowany wycinak łuku koła (półkole u góry, pionowe ścianki u dołu)."""
    bm = bmesh.new()
    pts_2d = [(y_center - radius, 0.10)]
    steps = 24
    for k in range(steps + 1):
        ang = math.pi - (math.pi * k / steps)
        pts_2d.append((y_center + radius * math.cos(ang), 0.34 + radius * math.sin(ang)))
    pts_2d.append((y_center + radius, 0.10))

    v_in = [bm.verts.new((x_min, py, pz)) for py, pz in pts_2d]
    v_out = [bm.verts.new((x_max, py, pz)) for py, pz in pts_2d]
    n = len(pts_2d)
    for k in range(n - 1):
        bm.faces.new((v_in[k], v_in[k + 1], v_out[k + 1], v_out[k]))
    bm.faces.new((v_in[-1], v_in[0], v_out[0], v_out[-1]))
    bm.faces.new(v_in[::-1])
    bm.faces.new(v_out)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    mesh = bpy.data.meshes.new(name + "_Mesh")
    bm.to_mesh(mesh)
    bm.free()
    smooth_mesh(mesh)

    cutter = create_obj(name, mesh, col, root)
    add_mirror(cutter, clip=False)
    cutter.display_type = 'BOUNDS'
    cutter.hide_render = True
    cutter.hide_set(True)
    return cutter


def build_arch_flare_and_liner(name_prefix, y_center, radius, x_outer, col, root, mats):
    """Dodaje wytłoczony rant nadkola oraz czarne nadkole wewnętrzne."""
    # 1. Rant nadkola (łuk wokół otworu koła)
    bm = bmesh.new()
    arch_pts = []
    steps = 26
    arch_pts.append((y_center - radius, 0.28))
    for k in range(steps + 1):
        ang = math.pi - (math.pi * k / steps)
        arch_pts.append((y_center + radius * math.cos(ang), 0.34 + radius * math.sin(ang)))
    arch_pts.append((y_center + radius, 0.28))

    rings = []
    for py, pz in arch_pts:
        dy = py - y_center
        dz = max(0.0, pz - 0.34)
        norm_len = math.hypot(dy, dz) or 1.0
        ny, nz = dy / norm_len, dz / norm_len
        if pz <= 0.34:
            ny, nz = (-1.0 if dy < 0 else 1.0), 0.0
        # Mały przekrój półokrągłego rantu
        r_prof = [
            (x_outer - 0.045, py, pz),
            (x_outer + 0.012, py, pz),
            (x_outer + 0.018, py + ny * 0.018, pz + nz * 0.018),
            (x_outer + 0.008, py + ny * 0.036, pz + nz * 0.036),
            (x_outer - 0.045, py + ny * 0.036, pz + nz * 0.036),
        ]
        rings.append([bm.verts.new(p) for p in r_prof])

    for i in range(len(rings) - 1):
        for j in range(5):
            jn = (j + 1) % 5
            bm.faces.new((rings[i][j], rings[i + 1][j], rings[i + 1][jn], rings[i][jn]))
    bm.faces.new(rings[0][::-1])
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    m_flare = bpy.data.meshes.new(name_prefix + "_Flare_Mesh")
    bm.to_mesh(m_flare)
    bm.free()
    smooth_mesh(m_flare)
    flare = create_obj(name_prefix + "_Rant", m_flare, col, root, materials=[mats["yellow"]])
    add_mirror(flare, clip=False)
    add_subsurf(flare, levels=1, render_levels=2)

    # 2. Czarne nadkole wewnętrzne (osłona wnęki koła)
    bm_l = bmesh.new()
    r_in = radius - 0.006
    l_pts = [(y_center - r_in, 0.28)]
    for k in range(steps + 1):
        ang = math.pi - (math.pi * k / steps)
        l_pts.append((y_center + r_in * math.cos(ang), 0.34 + r_in * math.sin(ang)))
    l_pts.append((y_center + r_in, 0.28))

    vin = [bm_l.verts.new((0.54, py, pz)) for py, pz in l_pts]
    vout = [bm_l.verts.new((x_outer - 0.02, py, pz)) for py, pz in l_pts]
    for k in range(len(l_pts) - 1):
        bm_l.faces.new((vin[k], vout[k], vout[k + 1], vin[k + 1]))
    # Tylna ścianka wnęki
    bm_l.faces.new(vin)
    bmesh.ops.recalc_face_normals(bm_l, faces=bm_l.faces)

    m_liner = bpy.data.meshes.new(name_prefix + "_Liner_Mesh")
    bm_l.to_mesh(m_liner)
    bm_l.free()
    smooth_mesh(m_liner)
    liner = create_obj(name_prefix + "_Wneka", m_liner, col, root, materials=[mats["rubber"]])
    add_mirror(liner, clip=False)


def build_fenders(col, root, mats):
    # Błotnik przedni (pontonowy, spływający łukiem na przednie drzwi)
    front_secs = [
        make_fender_section(0.34, 0.85, -2.13, 0.30, 0.78),
        make_fender_section(0.34, 0.92, -1.85, 0.28, 0.86),
        make_fender_section(0.38, 0.95, -1.42, 0.27, 0.90),
        make_fender_section(0.45, 0.93, -0.96, 0.27, 0.84),
        make_fender_section(0.55, 0.86, -0.45, 0.27, 0.69),
        make_fender_section(0.62, 0.81, -0.05, 0.28, 0.48),
        make_fender_section(0.66, 0.76,  0.12, 0.28, 0.35),
    ]
    m_ff = create_lofted_solid("Front_Fender", front_secs)
    ff = create_obj("Blotniki_Przednie", m_ff, col, root, materials=[mats["yellow"]])
    add_mirror(ff, clip=False)
    add_subsurf(ff, levels=2, render_levels=3)

    cut_f = build_wheel_cutter("Cutter_Wheel_Front", -1.42, 0.40, 0.52, 1.05, col, root)
    bool_f = ff.modifiers.new("WheelWell_Front", type='BOOLEAN')
    bool_f.operation = 'DIFFERENCE'
    bool_f.object = cut_f
    try:
        bool_f.solver = 'EXACT'
    except Exception:
        pass
    add_edge_split(ff, 42.0)
    build_arch_flare_and_liner("Nadkole_Przod", -1.42, 0.40, 0.915, col, root, mats)

    # Błotnik tylny (kroplowy łuk od tylnych drzwi do tylnego zderzaka)
    rear_secs = [
        make_fender_section(0.64, 0.78, 0.46, 0.28, 0.44),
        make_fender_section(0.54, 0.90, 0.88, 0.27, 0.77),
        make_fender_section(0.48, 0.95, 1.38, 0.27, 0.88),
        make_fender_section(0.46, 0.90, 1.82, 0.28, 0.74),
        make_fender_section(0.43, 0.82, 2.09, 0.30, 0.56),
        make_fender_section(0.40, 0.73, 2.20, 0.32, 0.41),
    ]
    m_rf = create_lofted_solid("Rear_Fender", rear_secs)
    rf = create_obj("Blotniki_Tylne", m_rf, col, root, materials=[mats["yellow"]])
    add_mirror(rf, clip=False)
    add_subsurf(rf, levels=2, render_levels=3)

    cut_r = build_wheel_cutter("Cutter_Wheel_Rear", 1.38, 0.40, 0.52, 1.05, col, root)
    bool_r = rf.modifiers.new("WheelWell_Rear", type='BOOLEAN')
    bool_r.operation = 'DIFFERENCE'
    bool_r.object = cut_r
    try:
        bool_r.solver = 'EXACT'
    except Exception:
        pass
    add_edge_split(rf, 42.0)
    build_arch_flare_and_liner("Nadkole_Tyl", 1.38, 0.40, 0.915, col, root, mats)

    # Płyta podwozia zamykająca dół auta
    bm_ch = bmesh.new()
    ch_pts = [
        (0.0, -2.18, 0.27), (0.36, -2.05, 0.27), (0.56, -1.50, 0.27),
        (0.76, -0.95, 0.26), (0.76, 0.85, 0.26), (0.56, 1.45, 0.27),
        (0.46, 2.15, 0.29), (0.0, 2.24, 0.29)
    ]
    v_bot = [bm_ch.verts.new(p) for p in ch_pts]
    v_top = [bm_ch.verts.new((p[0], p[1], p[2] + 0.05)) for p in ch_pts]
    for k in range(len(ch_pts) - 1):
        bm_ch.faces.new((v_bot[k], v_bot[k + 1], v_top[k + 1], v_top[k]))
    bm_ch.faces.new(v_bot[::-1])
    bm_ch.faces.new(v_top)
    bmesh.ops.recalc_face_normals(bm_ch, faces=bm_ch.faces)
    m_ch = bpy.data.meshes.new("Chassis_Floor_Mesh")
    bm_ch.to_mesh(m_ch)
    bm_ch.free()
    ch_obj = create_obj("Plyta_Podwozia", m_ch, col, root, materials=[mats["dark_metal"]])
    add_mirror(ch_obj, clip=True)


# ==============================================================================
# 5. PASY SZACHOWNICY (BOCZNE I DACHOWY) DOPASOWANE DO KAROSERII
# ==============================================================================

def build_checker_stripes(col, root, body_obj, mats):
    # 1. Boczny 3-rzędowy pas szachownicy (od grilla wzdłuż maski pod oknami do słupka C)
    guide_yz = [
        (-1.98, 0.84), (-1.70, 0.88), (-1.42, 0.91), (-1.05, 0.945),
        (-0.68, 0.97), (-0.36, 0.975), (0.0, 0.975), (0.40, 0.97),
        (0.80, 0.955), (1.18, 0.93), (1.48, 0.895),
    ]
    # Zagęszczenie punktów przez interpolację liniową dla idealnego przylegania
    dense_yz = []
    sub_per_seg = 7
    for i in range(len(guide_yz) - 1):
        y0, z0 = guide_yz[i]
        y1, z1 = guide_yz[i + 1]
        for s in range(sub_per_seg):
            t = s / sub_per_seg
            dense_yz.append((y0 + (y1 - y0) * t, z0 + (z1 - z0) * t))
    dense_yz.append(guide_yz[-1])

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.verify()
    half_h = 0.046  # wysokość paska ~9.2 cm (3 rzędy kwadratów ~3.1 cm)
    sq_size = 0.031

    rows_v = []
    u_coords = [0.0]
    for idx, (py, pz) in enumerate(dense_yz):
        if idx > 0:
            dy = py - dense_yz[idx - 1][0]
            dz = pz - dense_yz[idx - 1][1]
            u_coords.append(u_coords[-1] + math.hypot(dy, dz) / sq_size)
        # 4 wierzchołki w pionie (3 rzędy), by pasek uginał się też w pionie na obłościach
        col_verts = [
            bm.verts.new((1.02, py, pz - half_h + (2 * half_h * r / 3.0)))
            for r in range(4)
        ]
        rows_v.append(col_verts)

    for i in range(len(rows_v) - 1):
        u0, u1 = u_coords[i], u_coords[i + 1]
        for r in range(3):
            v0, v1 = float(r), float(r + 1)
            f = bm.faces.new((
                rows_v[i][r], rows_v[i + 1][r],
                rows_v[i + 1][r + 1], rows_v[i][r + 1]
            ))
            uvs = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
            for loop, uv in zip(f.loops, uvs):
                loop[uv_layer].uv = uv

    m_side = bpy.data.meshes.new("Side_Checker_Mesh")
    bm.to_mesh(m_side)
    bm.free()
    smooth_mesh(m_side)

    side_chk = create_obj("Szachownica_Boczna", m_side, col, root, materials=[mats["checker"]])
    sw = side_chk.modifiers.new("Shrinkwrap", type='SHRINKWRAP')
    sw.target = body_obj
    sw.wrap_method = 'PROJECT'
    sw.use_project_x = True
    sw.use_negative_direction = True
    sw.use_positive_direction = False
    sw.offset = 0.0022
    add_mirror(side_chk, clip=False)
    sol = side_chk.modifiers.new("Solidify", type='SOLIDIFY')
    sol.thickness = 0.0012

    # 2. Dachowy 4-kolumnowy pas szachownicy (wzdłuż środka dachu aż do tylnej szyby)
    bm_r = bmesh.new()
    uv_r = bm_r.loops.layers.uv.verify()
    y_start, y_end = -0.36, 0.70
    n_y = 28
    n_x = 4  # 4 kolumny kwadratów
    half_w = 0.13
    cell_len = (2 * half_w) / n_x

    r_grid = []
    for iy in range(n_y + 1):
        py = y_start + (y_end - y_start) * (iy / n_y)
        row = []
        for ix in range(n_x + 1):
            px = -half_w + (2 * half_w) * (ix / n_x)
            row.append(bm_r.verts.new((px, py, 1.65)))
        r_grid.append(row)

    for iy in range(n_y):
        v0 = ((y_start + (y_end - y_start) * (iy / n_y)) - y_start) / cell_len
        v1 = ((y_start + (y_end - y_start) * ((iy + 1) / n_y)) - y_start) / cell_len
        for ix in range(n_x):
            u0, u1 = float(ix), float(ix + 1)
            f = bm_r.faces.new((
                r_grid[iy][ix], r_grid[iy][ix + 1],
                r_grid[iy + 1][ix + 1], r_grid[iy + 1][ix]
            ))
            for loop, uv in zip(f.loops, [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]):
                loop[uv_r].uv = uv

    m_roof = bpy.data.meshes.new("Roof_Checker_Mesh")
    bm_r.to_mesh(m_roof)
    bm_r.free()
    smooth_mesh(m_roof)

    roof_chk = create_obj("Szachownica_Dachowa", m_roof, col, root, materials=[mats["checker"]])
    sw_r = roof_chk.modifiers.new("Shrinkwrap", type='SHRINKWRAP')
    sw_r.target = body_obj
    sw_r.wrap_method = 'PROJECT'
    sw_r.use_project_z = True
    sw_r.use_negative_direction = True
    sw_r.use_positive_direction = False
    sw_r.offset = 0.0022
    sol_r = roof_chk.modifiers.new("Solidify", type='SOLIDIFY')
    sol_r.thickness = 0.0012


# ==============================================================================
# 6. CHROMOWANY GRILL V-SHIELD, LISTWA MASKI I SŁUPKA SZYBY
# ==============================================================================

def build_grille_and_trim(col, root, mats):
    def grille_y(x, z):
        # Kształt klina V z lekkim pochyleniem ku górze
        return -2.27 + 0.56 * abs(x) + 0.06 * (z - 0.34)

    # 1. Zewnętrzna chromowana rama tarczy grilla (połowa + Mirror)
    outer_2d = [
        (0.0, 0.32), (0.14, 0.33), (0.23, 0.43),
        (0.31, 0.65), (0.35, 0.88), (0.18, 0.94), (0.0, 0.97)
    ]
    inner_2d = [
        (0.0, 0.365), (0.11, 0.375), (0.185, 0.46),
        (0.255, 0.65), (0.29, 0.845), (0.15, 0.895), (0.0, 0.92)
    ]

    bm = bmesh.new()
    vo_f = [bm.verts.new((x, grille_y(x, z) - 0.02, z)) for x, z in outer_2d]
    vi_f = [bm.verts.new((x, grille_y(x, z) - 0.025, z)) for x, z in inner_2d]
    vo_b = [bm.verts.new((x, grille_y(x, z) + 0.11, z)) for x, z in outer_2d]
    vi_b = [bm.verts.new((x, grille_y(x, z) + 0.035, z)) for x, z in inner_2d]

    for k in range(len(outer_2d) - 1):
        bm.faces.new((vo_f[k], vo_f[k + 1], vi_f[k + 1], vi_f[k]))  # lico ramki
        bm.faces.new((vo_b[k], vo_f[k], vo_f[k + 1], vo_b[k + 1]))  # bok zewnętrzny
        bm.faces.new((vi_f[k], vi_b[k], vi_b[k + 1], vi_f[k + 1]))  # wnęka wewnętrzna
        bm.faces.new((vi_b[k], vo_b[k], vo_b[k + 1], vi_b[k + 1]))  # tył

    # Ciemna płyta zamykająca wnętrze grilla (materiał 1)
    f_back = bm.faces.new(vi_b)
    f_back.material_index = 1
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    m_gr = bpy.data.meshes.new("Grille_Frame_Mesh")
    bm.to_mesh(m_gr)
    bm.free()
    smooth_mesh(m_gr)
    gr_obj = create_obj("Atrapa_Chlodnicy_Rama", m_gr, col, root, materials=[mats["chrome"], mats["dark_metal"]])
    add_mirror(gr_obj, clip=True)
    add_subsurf(gr_obj, levels=1, render_levels=2)

    # 2. Pionowe żeberka grilla
    bm_s = bmesh.new()
    for sx in (0.06, 0.105, 0.15, 0.195, 0.24):
        z_low = 0.37 + 0.42 * sx
        z_high = 0.91 - 0.22 * sx
        yf = grille_y(sx, 0.65) - 0.005
        yb = yf + 0.045
        hw = 0.007
        pts = [
            (sx - hw, yf, z_low), (sx + hw, yf, z_low),
            (sx + hw, yb, z_low), (sx - hw, yb, z_low),
            (sx - hw, yf + 0.03, z_high), (sx + hw, yf + 0.03, z_high),
            (sx + hw, yb + 0.03, z_high), (sx - hw, yb + 0.03, z_high),
        ]
        vs = [bm_s.verts.new(p) for p in pts]
        for q in [(0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 6, 7), (3, 2, 1, 0)]:
            bm_s.faces.new([vs[i] for i in q])
    bmesh.ops.recalc_face_normals(bm_s, faces=bm_s.faces)
    m_slats = bpy.data.meshes.new("Grille_Slats_Mesh")
    bm_s.to_mesh(m_slats)
    bm_s.free()
    slats_obj = create_obj("Atrapa_Zeberka", m_slats, col, root, materials=[mats["chrome"]])
    add_mirror(slats_obj, clip=False)

    # 3. Centralne żebro grilla przechodzące w listwę maski i słupek szyby V
    spine_path = [
        (0.0, -2.30, 0.33, 0.026, 0.04),
        (0.0, -2.285, 0.65, 0.026, 0.04),
        (0.0, -2.26, 0.94, 0.024, 0.035),
        (0.0, -2.21, 0.975, 0.020, 0.018),
        (0.0, -1.80, 1.015, 0.018, 0.014),
        (0.0, -1.30, 1.058, 0.018, 0.014),
        (0.0, -0.78, 1.102, 0.017, 0.014),
        (0.0, -0.60, 1.315, 0.015, 0.014),
        (0.0, -0.45, 1.532, 0.015, 0.014),
    ]
    secs = []
    for _, py, pz, hw, hh in spine_path:
        secs.append([
            (0.0, py - hh * 0.4, pz - hh * 0.5),
            (hw, py - hh * 0.2, pz - hh * 0.3),
            (hw * 0.85, py + hh * 0.3, pz + hh * 0.5),
            (0.0, py + hh * 0.4, pz + hh * 0.6),
        ])
    bm_sp = bmesh.new()
    rings = [[bm_sp.verts.new(p) for p in s] for s in secs]
    for i in range(len(rings) - 1):
        for j in range(3):
            bm_sp.faces.new((rings[i][j], rings[i + 1][j], rings[i + 1][j + 1], rings[i][j + 1]))
    bm_sp.faces.new(rings[0][::-1])
    bm_sp.faces.new(rings[-1])
    m_sp = bpy.data.meshes.new("Center_Chrome_Spine_Mesh")
    bm_sp.to_mesh(m_sp)
    bm_sp.free()
    smooth_mesh(m_sp)
    sp_obj = create_obj("Listwa_Centralna_Maski", m_sp, col, root, materials=[mats["chrome"]])
    add_mirror(sp_obj, clip=True)
    add_subsurf(sp_obj, levels=1, render_levels=2)

    # 4. Chromowana listwa progowa i klamki drzwi + uchwyt bagażnika
    rocker_secs = [
        [(0.77, y, 0.275), (0.81, y, 0.28), (0.81, y, 0.305), (0.77, y, 0.31)]
        for y in (-1.00, -0.40, 0.20, 0.96)
    ]
    m_rk = create_lofted_solid("Rocker_Trim", rocker_secs)
    rk_obj = create_obj("Listwy_Progowe", m_rk, col, root, materials=[mats["chrome"]])
    add_mirror(rk_obj, clip=False)

    # Klamki boczne (drzwi przednie i tylne)
    for idx, hy in enumerate((0.12, 0.78)):
        h_secs = [
            [(0.79, hy - 0.06, 0.89), (0.835, hy - 0.05, 0.89), (0.835, hy - 0.05, 0.912), (0.79, hy - 0.06, 0.912)],
            [(0.79, hy + 0.05, 0.89), (0.845, hy + 0.04, 0.89), (0.845, hy + 0.04, 0.912), (0.79, hy + 0.05, 0.912)],
            [(0.79, hy + 0.08, 0.892), (0.81, hy + 0.08, 0.895), (0.81, hy + 0.08, 0.908), (0.79, hy + 0.08, 0.91)],
        ]
        mh = create_lofted_solid(f"Door_Handle_{idx}", h_secs)
        ho = create_obj(f"Klamki_Drzwi_{idx+1}", mh, col, root, materials=[mats["chrome"]])
        add_mirror(ho, clip=False)
        add_subsurf(ho, levels=1, render_levels=2)

    # Skrzydlaty chromowany uchwyt tylnej klapy (widoczny na tylnym rzucie)
    wing_secs = [
        [(0.0, 2.02, 0.74), (0.0, 2.07, 0.73), (0.0, 2.07, 0.77), (0.0, 2.02, 0.77)],
        [(0.06, 2.01, 0.745), (0.06, 2.055, 0.74), (0.06, 2.055, 0.765), (0.06, 2.01, 0.768)],
        [(0.16, 1.99, 0.76), (0.16, 2.025, 0.758), (0.16, 2.025, 0.772), (0.16, 1.99, 0.774)],
    ]
    mw = create_lofted_solid("Trunk_Wing_Handle", wing_secs)
    wo = create_obj("Emblemat_Bagaznika", mw, col, root, materials=[mats["chrome"]])
    add_mirror(wo, clip=True)
    add_subsurf(wo, levels=1, render_levels=2)


# ==============================================================================
# 7. ZDERZAKI Z KŁAMI, HALOGENAMI, REFLEKTORY OKTAGONALNE, LAMPY I WYDECH
# ==============================================================================

def sweep_bumper(name, path_pts, col, root, mats):
    """Wyciąga profilowany chromowany zderzak wzdłuż zadanej ścieżki połowy auta."""
    bm = bmesh.new()
    rings = []
    for i, (px, py, pz) in enumerate(path_pts):
        if i < len(path_pts) - 1:
            tx = path_pts[i + 1][0] - px
            ty = path_pts[i + 1][1] - py
        else:
            tx = px - path_pts[i - 1][0]
            ty = py - path_pts[i - 1][1]
        tlen = math.hypot(tx, ty) or 1.0
        # Wektor normalny na zewnątrz obrysu w płaszczyźnie XY
        nx = -ty / tlen if py < 0 else ty / tlen
        ny = tx / tlen if py < 0 else -tx / tlen
        if py < 0:
            nx, ny = ty / tlen, -tx / tlen
        else:
            nx, ny = -ty / tlen, tx / tlen

        # Profil C-kształtnego chromowanego zderzaka
        prof = [
            (px - nx * 0.02, py - ny * 0.02, pz - 0.055),
            (px + nx * 0.035, py + ny * 0.035, pz - 0.045),
            (px + nx * 0.050, py + ny * 0.050, pz),
            (px + nx * 0.035, py + ny * 0.035, pz + 0.045),
            (px - nx * 0.02, py - ny * 0.02, pz + 0.055),
            (px - nx * 0.03, py - ny * 0.03, pz),
        ]
        rings.append([bm.verts.new(p) for p in prof])

    for i in range(len(rings) - 1):
        for j in range(6):
            jn = (j + 1) % 6
            bm.faces.new((rings[i][j], rings[i + 1][j], rings[i + 1][jn], rings[i][jn]))
    bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    mesh = bpy.data.meshes.new(name + "_Mesh")
    bm.to_mesh(mesh)
    bm.free()
    smooth_mesh(mesh)
    obj = create_obj(name, mesh, col, root, materials=[mats["chrome"]])
    add_mirror(obj, clip=True)
    add_subsurf(obj, levels=2, render_levels=3)
    return obj


def build_bumpers_and_lights(col, root, mats):
    # 1. Zderzak przedni (profil V) + kły + wbudowane halogeny
    front_path = [
        (0.0, -2.35, 0.34), (0.28, -2.27, 0.34), (0.58, -2.21, 0.34),
        (0.84, -2.14, 0.34), (0.94, -2.02, 0.34), (0.96, -1.86, 0.34)
    ]
    sweep_bumper("Zderzak_Przedni", front_path, col, root, mats)

    # Kły przedniego zderzaka
    fg_secs = [
        [(0.30, -2.33, z), (0.36, -2.32, z), (0.36, -2.22, z), (0.30, -2.23, z)]
        for z in (0.25, 0.34, 0.48, 0.51)
    ]
    fg_secs[-1] = [(0.31, -2.30, 0.51), (0.35, -2.29, 0.51), (0.35, -2.23, 0.51), (0.31, -2.24, 0.51)]
    mfg = create_lofted_solid("Front_Guards", fg_secs)
    fgo = create_obj("Kly_Zderzaka_Przod", mfg, col, root, materials=[mats["chrome"]])
    add_mirror(fgo, clip=False)
    add_subsurf(fgo, levels=2, render_levels=2)

    # Wbudowane prostokątno-owalne halogeny w przednim zderzaku (charakterystyczne dla GTA 2)
    bm_fog = bmesh.new()
    fog_rings = []
    for dy, sc, _ in [(0.04, 1.0, 0), (-0.035, 1.0, 0), (-0.045, 0.78, 0), (-0.025, 0.72, 1)]:
        pts = []
        for k in range(12):
            ang = 2 * math.pi * k / 12
            px = 0.56 + 0.068 * sc * math.cos(ang)
            pz = 0.34 + 0.034 * sc * math.sin(ang)
            pts.append(bm_fog.verts.new((px, -2.24 + dy, pz)))
        fog_rings.append(pts)
    for i in range(len(fog_rings) - 1):
        mat_idx = 1 if i == len(fog_rings) - 2 else 0
        for j in range(12):
            jn = (j + 1) % 12
            f = bm_fog.faces.new((fog_rings[i][j], fog_rings[i + 1][j], fog_rings[i + 1][jn], fog_rings[i][jn]))
            f.material_index = mat_idx
    f_lens = bm_fog.faces.new(fog_rings[-1])
    f_lens.material_index = 1
    bm_fog.faces.new(fog_rings[0][::-1])
    bmesh.ops.recalc_face_normals(bm_fog, faces=bm_fog.faces)
    m_fog = bpy.data.meshes.new("Bumper_FogLight_Mesh")
    bm_fog.to_mesh(m_fog)
    bm_fog.free()
    smooth_mesh(m_fog)
    fog_obj = create_obj("Halogeny_Zderzaka", m_fog, col, root, materials=[mats["dark_metal"], mats["headlight"]])
    add_mirror(fog_obj, clip=False)
    add_subsurf(fog_obj, levels=1, render_levels=2)

    # 2. Oktagonalne reflektory przednie wbudowane w błotniki pontonowe
    bm_hl = bmesh.new()
    cx, cz = 0.63, 0.61
    # 8-kątny przekrój (nawiązujący bezpośrednio do siatki koncepcyjnej GTA 2)
    hl_stations = [
        (-1.82, 0.165, 0),  # 0: żółta obudowa wtapiająca się w błotnik
        (-2.06, 0.145, 0),
        (-2.12, 0.138, 1),  # 1: chromowana ramka oktagonalna
        (-2.155, 0.126, 1),
        (-2.135, 0.105, 1),
        (-2.125, 0.098, 2), # 2: świecąca soczewka
    ]
    hl_rings = []
    for py, rad, _ in hl_stations:
        ring = []
        for k in range(8):
            ang = (2 * math.pi * k / 8) + (math.pi / 8)
            ring.append(bm_hl.verts.new((cx + rad * math.cos(ang), py, cz + rad * 1.05 * math.sin(ang))))
        hl_rings.append(ring)

    for i in range(len(hl_rings) - 1):
        mat_id = hl_stations[i + 1][2]
        for j in range(8):
            jn = (j + 1) % 8
            f = bm_hl.faces.new((hl_rings[i][j], hl_rings[i + 1][j], hl_rings[i + 1][jn], hl_rings[i][jn]))
            f.material_index = mat_id
    bm_hl.faces.new(hl_rings[0][::-1]).material_index = 0
    # Wypukły środek soczewki
    v_tip = bm_hl.verts.new((cx, -2.15, cz))
    for j in range(8):
        jn = (j + 1) % 8
        f = bm_hl.faces.new((hl_rings[-1][j], hl_rings[-1][jn], v_tip))
        f.material_index = 2
    bmesh.ops.recalc_face_normals(bm_hl, faces=bm_hl.faces)

    m_hl = bpy.data.meshes.new("Headlight_Mesh")
    bm_hl.to_mesh(m_hl)
    bm_hl.free()
    smooth_mesh(m_hl)
    hl_obj = create_obj(
        "Reflektory_Przednie", m_hl, col, root,
        materials=[mats["yellow"], mats["chrome"], mats["headlight"]]
    )
    add_mirror(hl_obj, clip=False)
    add_subsurf(hl_obj, levels=1, render_levels=2)

    # 3. Tylny zderzak + kły + podwójny wydech + tylne lampy
    rear_path = [
        (0.0, 2.35, 0.34), (0.35, 2.32, 0.34), (0.66, 2.26, 0.34),
        (0.86, 2.18, 0.34), (0.94, 2.04, 0.34), (0.95, 1.88, 0.34)
    ]
    sweep_bumper("Zderzak_Tylny", rear_path, col, root, mats)

    rg_secs = [
        [(0.39, 2.26, z), (0.45, 2.25, z), (0.45, 2.35, z), (0.39, 2.36, z)]
        for z in (0.25, 0.34, 0.47, 0.50)
    ]
    mrg = create_lofted_solid("Rear_Guards", rg_secs)
    rgo = create_obj("Kly_Zderzaka_Tyl", mrg, col, root, materials=[mats["chrome"]])
    add_mirror(rgo, clip=False)
    add_subsurf(rgo, levels=2, render_levels=2)

    # Pionowe owalne tylne lampy na błotnikach
    bm_tl = bmesh.new()
    tcx, tcz = 0.67, 0.52
    tl_st = [(2.04, 1.05, 0), (2.11, 1.0, 0), (2.135, 0.85, 0), (2.13, 0.75, 1)]
    tl_rings = []
    for py, sc, _ in tl_st:
        ring = [
            bm_tl.verts.new((
                tcx + 0.042 * sc * math.cos(2 * math.pi * k / 12),
                py,
                tcz + 0.075 * sc * math.sin(2 * math.pi * k / 12)
            ))
            for k in range(12)
        ]
        tl_rings.append(ring)
    for i in range(len(tl_rings) - 1):
        mid = tl_st[i + 1][2]
        for j in range(12):
            jn = (j + 1) % 12
            f = bm_tl.faces.new((tl_rings[i][j], tl_rings[i + 1][j], tl_rings[i + 1][jn], tl_rings[i][jn]))
            f.material_index = mid
    bm_tl.faces.new(tl_rings[0][::-1]).material_index = 0
    v_tl_tip = bm_tl.verts.new((tcx, 2.155, tcz))
    for j in range(12):
        f = bm_tl.faces.new((tl_rings[-1][j], tl_rings[-1][(j + 1) % 12], v_tl_tip))
        f.material_index = 1
    bmesh.ops.recalc_face_normals(bm_tl, faces=bm_tl.faces)
    m_tl = bpy.data.meshes.new("Taillight_Mesh")
    bm_tl.to_mesh(m_tl)
    bm_tl.free()
    smooth_mesh(m_tl)
    tl_obj = create_obj("Lampy_Tylne", m_tl, col, root, materials=[mats["chrome"], mats["taillight"]])
    add_mirror(tl_obj, clip=False)
    add_subsurf(tl_obj, levels=1, render_levels=2)

    # Podwójne końcówki wydechu
    bm_ex = bmesh.new()
    ex_st = [(1.95, 0.026, 0), (2.33, 0.028, 0), (2.335, 0.022, 1), (2.15, 0.022, 1)]
    ex_rings = [
        [bm_ex.verts.new((0.48 + r * math.cos(2 * math.pi * k / 16), py, 0.22 + r * math.sin(2 * math.pi * k / 16)))
         for k in range(16)]
        for py, r, _ in ex_st
    ]
    for i in range(len(ex_rings) - 1):
        mid = ex_st[i + 1][2]
        for j in range(16):
            jn = (j + 1) % 16
            f = bm_ex.faces.new((ex_rings[i][j], ex_rings[i + 1][j], ex_rings[i + 1][jn], ex_rings[i][jn]))
            f.material_index = mid
    bm_ex.faces.new(ex_rings[0][::-1]).material_index = 0
    bm_ex.faces.new(ex_rings[-1]).material_index = 1
    bmesh.ops.recalc_face_normals(bm_ex, faces=bm_ex.faces)
    m_ex = bpy.data.meshes.new("Exhaust_Mesh")
    bm_ex.to_mesh(m_ex)
    bm_ex.free()
    smooth_mesh(m_ex)
    ex_obj = create_obj("Rury_Wydechowe", m_ex, col, root, materials=[mats["chrome"], mats["rubber"]])
    add_mirror(ex_obj, clip=False)


# ==============================================================================
# 8. KOGUT DACHOWY Z PODWÓJNYMI ŁAPAMI I NAPISAMI 3D „TAXI” (PRZÓD + TYŁ)
# ==============================================================================

def build_taxi_roof_sign(col, root, mats):
    sy, sz = -0.16, 1.545
    bx, by = 0.25, 0.135
    tx, ty, dh = 0.20, 0.095, 0.12

    bm = bmesh.new()
    # Trapezowa bryła koguta
    v0 = bm.verts.new((-bx, sy - by, sz))
    v1 = bm.verts.new(( bx, sy - by, sz))
    v2 = bm.verts.new(( bx, sy + by, sz))
    v3 = bm.verts.new((-bx, sy + by, sz))

    v4 = bm.verts.new((-tx, sy - ty, sz + dh))
    v5 = bm.verts.new(( tx, sy - ty, sz + dh))
    v6 = bm.verts.new(( tx, sy + ty, sz + dh))
    v7 = bm.verts.new((-tx, sy + ty, sz + dh))

    f_front = bm.faces.new((v0, v1, v5, v4))
    f_right = bm.faces.new((v1, v2, v6, v5))
    f_back  = bm.faces.new((v2, v3, v7, v6))
    f_left  = bm.faces.new((v3, v0, v4, v7))
    f_top   = bm.faces.new((v4, v5, v6, v7))
    f_bot   = bm.faces.new((v3, v2, v1, v0))

    for f in (f_front, f_right, f_back, f_left, f_top, f_bot):
        f.material_index = 0

    # Wpuszczone świecące klosze z przodu i z tyłu
    for panel in (f_front, f_back):
        bmesh.ops.inset_individual(bm, faces=[panel], thickness=0.018, depth=-0.005)
        panel.material_index = 1

    bmesh.ops.bevel(
        bm,
        geom=list(bm.edges),
        offset=0.006,
        segments=2,
        affect='EDGES'
    )
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    m_sign = bpy.data.meshes.new("Taxi_Sign_Mesh")
    bm.to_mesh(m_sign)
    bm.free()
    smooth_mesh(m_sign)
    create_obj("Kogut_Obudowa", m_sign, col, root, materials=[mats["dark_metal"], mats["sign_glow"]])

    # Dwie łapy mocujące koguta do dachu (zgodnie z siatką z GTA 2)
    foot_secs = [
        [(0.18, y, 1.515), (0.26, y, 1.505), (0.26, y, 1.552), (0.18, y, 1.552)]
        for y in (sy - 0.16, sy - 0.05, sy + 0.05, sy + 0.16)
    ]
    mf = create_lofted_solid("Taxi_Sign_Foot", foot_secs)
    fo = create_obj("Kogut_Mocowania", mf, col, root, materials=[mats["dark_metal"]])
    add_mirror(fo, clip=False)

    # Trójwymiarowy napis TAXI na przednim i tylnym panelu
    slope = math.atan2(by - ty, dh)
    y_mid = 0.5 * (by + ty) + 0.002
    z_mid = sz + 0.5 * dh

    for side_name, y_pos, rot_z in [
        ("Kogut_Napis_Przod", sy - y_mid, 0.0),
        ("Kogut_Napis_Tyl",   sy + y_mid, math.pi),
    ]:
        f_curve = bpy.data.curves.new(name=side_name + "_Curve", type='FONT')
        f_curve.body = "TAXI"
        f_curve.align_x = 'CENTER'
        f_curve.align_y = 'CENTER'
        f_curve.size = 0.076
        f_curve.space_character = 1.12
        f_curve.extrude = 0.004
        f_curve.materials.append(mats["sign_text"])

        txt_obj = bpy.data.objects.new(side_name, f_curve)
        col.objects.link(txt_obj)
        txt_obj.parent = root
        txt_obj.location = (0.0, y_pos, z_mid)
        txt_obj.rotation_euler = (math.pi / 2.0 - slope, 0.0, rot_z)


# ==============================================================================
# 9. KOŁA RETRO (OPONA Z BIEŻNIKIEM + FELGA STALOWA + CHROMOWANY KOŁPAK)
# ==============================================================================

def create_wheel_mesh():
    """Generuje kompletne koło poprzez obrót profilu (spin) wokół osi X."""
    # Punkty profilu (x_offset od środka koła, promień r, indeks materiału)
    # 0 = opona (rubber), 1 = felga (dark_metal), 2 = kołpak (chrome)
    prof = [
        # Wewnętrzna ściana opony i bieżnik
        (-0.085, 0.215, 0),
        (-0.105, 0.255, 0),
        (-0.108, 0.305, 0),
        (-0.092, 0.334, 0),
        (-0.060, 0.340, 0),
        (-0.055, 0.335, 0),  # rowek bieżnika 1
        (-0.045, 0.341, 0),
        (-0.006, 0.341, 0),
        ( 0.000, 0.335, 0),  # rowek bieżnika 2
        ( 0.006, 0.341, 0),
        ( 0.045, 0.341, 0),
        ( 0.055, 0.335, 0),  # rowek bieżnika 3
        ( 0.060, 0.340, 0),
        ( 0.092, 0.334, 0),
        ( 0.108, 0.305, 0),
        ( 0.105, 0.255, 0),
        ( 0.082, 0.215, 1),  # rant stalowej felgi
        ( 0.088, 0.205, 1),
        ( 0.062, 0.195, 1),
        ( 0.055, 0.165, 1),
        ( 0.070, 0.148, 1),
        ( 0.065, 0.132, 2),  # chromowany wypukły kołpak
        ( 0.084, 0.125, 2),
        ( 0.098, 0.090, 2),
        ( 0.106, 0.045, 2),
        ( 0.109, 0.000, 2),
    ]

    bm = bmesh.new()
    segs = 48
    rings = []
    for x_off, rad, _ in prof:
        if rad == 0.0:
            v_center = bm.verts.new((x_off, 0.0, 0.0))
            rings.append([v_center])
        else:
            ring = [
                bm.verts.new((
                    x_off,
                    rad * math.cos(2 * math.pi * k / segs),
                    rad * math.sin(2 * math.pi * k / segs)
                ))
                for k in range(segs)
            ]
            rings.append(ring)

    # Domknięcie tyłu felgi od wewnątrz
    v_back_c = bm.verts.new((-0.075, 0.0, 0.0))
    for k in range(segs):
        kn = (k + 1) % segs
        f = bm.faces.new((v_back_c, rings[0][kn], rings[0][k]))
        f.material_index = 1

    for i in range(len(prof) - 1):
        mat_id = prof[i + 1][2]
        if len(rings[i + 1]) == 1:
            vc = rings[i + 1][0]
            for k in range(segs):
                kn = (k + 1) % segs
                f = bm.faces.new((rings[i][k], rings[i][kn], vc))
                f.material_index = mat_id
        else:
            for k in range(segs):
                kn = (k + 1) % segs
                f = bm.faces.new((rings[i][k], rings[i][kn], rings[i + 1][kn], rings[i + 1][k]))
                f.material_index = mat_id

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new("Taxi_Wheel_Mesh")
    bm.to_mesh(mesh)
    bm.free()
    smooth_mesh(mesh)
    return mesh


def build_wheels(col, root, mats):
    w_mesh = create_wheel_mesh()
    wheel_mats = [mats["rubber"], mats["dark_metal"], mats["chrome"]]
    positions = [
        ("Kolo_Przednie_Prawe",  0.79, -1.42, 0.34, False),
        ("Kolo_Przednie_Lewe",  -0.79, -1.42, 0.34, True),
        ("Kolo_Tylne_Prawe",     0.79,  1.38, 0.34, False),
        ("Kolo_Tylne_Lewe",     -0.79,  1.38, 0.34, True),
    ]
    for name, wx, wy, wz, flip in positions:
        w_obj = create_obj(name, w_mesh.copy(), col, root, materials=wheel_mats)
        w_obj.location = (wx, wy, wz)
        if flip:
            w_obj.rotation_euler = (0.0, 0.0, math.pi)


# ==============================================================================
# 10. STUDIO OŚWIETLENIOWE I KAMERA (JAK NA WIZUALIZACJI)
# ==============================================================================

def build_studio(mats):
    studio_col = bpy.data.collections.new("Taxi_Studio")
    bpy.context.scene.collection.children.link(studio_col)

    # Ciemna satynowa podłoga studyjna
    bm = bmesh.new()
    bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=14.0)
    m_fl = bpy.data.meshes.new("Studio_Floor_Mesh")
    bm.to_mesh(m_fl)
    bm.free()

    m_floor_mat = bpy.data.materials.new("TX_Studio_Floor")
    m_floor_mat.use_nodes = True
    set_bsdf(
        m_floor_mat.node_tree.nodes.get("Principled BSDF"),
        base_color=(0.035, 0.036, 0.04, 1.0),
        metallic=0.1,
        roughness=0.26,
    )
    create_obj("Podloga_Studyjna", m_fl, studio_col, materials=[m_floor_mat])

    # Cel dla świateł i kamery
    target = bpy.data.objects.new("Studio_Target", None)
    target.location = (0.0, -0.05, 0.72)
    target.empty_display_size = 0.3
    studio_col.objects.link(target)

    # 3-punktowe oświetlenie Area (Softbox górny + kluczowy przód + kontra tył)
    lights_cfg = [
        ("Key_Overhead_Softbox", (0.0, -0.1, 4.8), 4200.0, 6.5, 2.8, (1.0, 0.98, 0.95)),
        ("Fill_Front_Left",     (-4.6, -4.8, 2.1), 1600.0, 3.0, 2.0, (0.96, 0.98, 1.0)),
        ("Rim_Rear_Right",       (4.6,  4.6, 2.4), 2000.0, 3.2, 2.0, (1.0, 0.94, 0.86)),
    ]
    for lname, loc, energy, sx, sy, color in lights_cfg:
        ldata = bpy.data.lights.new(name=lname, type='AREA')
        ldata.energy = energy
        ldata.shape = 'RECTANGLE'
        ldata.size = sx
        ldata.size_y = sy
        ldata.color = color
        lobj = bpy.data.objects.new(lname, ldata)
        lobj.location = loc
        studio_col.objects.link(lobj)
        tr = lobj.constraints.new(type='TRACK_TO')
        tr.target = target
        tr.track_axis = 'TRACK_NEGATIVE_Z'
        tr.up_axis = 'UP_Y'

    # Kamera 3/4 przód
    cam_data = bpy.data.cameras.new("Kamera_Front_3_4")
    cam_data.lens = 58.0
    cam_obj = bpy.data.objects.new("Kamera_Front_3_4", cam_data)
    cam_obj.location = (-3.85, -4.75, 1.52)
    studio_col.objects.link(cam_obj)
    tr_c = cam_obj.constraints.new(type='TRACK_TO')
    tr_c.target = target
    tr_c.track_axis = 'TRACK_NEGATIVE_Z'
    tr_c.up_axis = 'UP_Y'
    bpy.context.scene.camera = cam_obj

    # Ciemne tło świata
    world = bpy.context.scene.world or bpy.data.worlds.new("TX_World")
    bpy.context.scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.018, 0.019, 0.022, 1.0)
        bg.inputs[1].default_value = 0.7


# ==============================================================================
# GŁÓWNE URUCHOMIENIE
# ==============================================================================

def create_gta2_taxi_xpress():
    cleanup_previous()

    taxi_col = bpy.data.collections.new("Taxi_Xpress")
    bpy.context.scene.collection.children.link(taxi_col)

    root = bpy.data.objects.new("Taxi_Xpress_Root", None)
    root.empty_display_type = 'ARROWS'
    root.empty_display_size = 0.6
    taxi_col.objects.link(root)

    mats = build_materials()
    body_obj = build_main_body(taxi_col, root, mats)
    build_fenders(taxi_col, root, mats)
    build_checker_stripes(taxi_col, root, body_obj, mats)
    build_grille_and_trim(taxi_col, root, mats)
    build_bumpers_and_lights(taxi_col, root, mats)
    build_taxi_roof_sign(taxi_col, root, mats)
    build_wheels(taxi_col, root, mats)
    build_studio(mats)

    # Domyślne ustawienia renderu Cycles (z bezpiecznym fallbackiem)
    scene = bpy.context.scene
    try:
        scene.render.engine = 'CYCLES'
        scene.cycles.samples = 128
        scene.cycles.use_denoising = True
    except Exception:
        pass
    scene.render.resolution_x = 1920
    scene.render.resolution_y = 1080


if __name__ == "__main__":
    create_gta2_taxi_xpress()
