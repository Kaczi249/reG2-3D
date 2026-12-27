import bpy
import bmesh
import math
from mathutils import Vector, Matrix, Euler


# ==============================================================================
# 1. KONFIGURACJA SCENY I KOLEKCJI
# ==============================================================================

def setup_scene_and_collections():
    if bpy.context.active_object and bpy.context.active_object.mode != 'OBJECT':
        try:
            bpy.ops.object.mode_set(mode='OBJECT')
        except Exception:
            pass

    root_name = "GTA2_Zaibatsu_ZType"
    if root_name in bpy.data.collections:
        old_root = bpy.data.collections[root_name]
        for obj in list(old_root.all_objects):
            bpy.data.objects.remove(obj, do_unlink=True)
        for child in list(old_root.children):
            bpy.data.collections.remove(child)
        bpy.data.collections.remove(old_root)

    # Usunięcie domyślnego sześcianu przy pierwszym uruchomieniu
    if "Cube" in bpy.data.objects:
        bpy.data.objects.remove(bpy.data.objects["Cube"], do_unlink=True)

    root_col = bpy.data.collections.new(root_name)
    bpy.context.scene.collection.children.link(root_col)

    sub_names = [
        "01_Bodywork",
        "02_Chrome_And_Trim",
        "03_Glass_And_Lights",
        "04_Wheels",
        "05_Interior_And_Decal",
        "06_Studio_And_Helpers",
    ]
    cols = {"root": root_col}
    for name in sub_names:
        c = bpy.data.collections.new(name)
        root_col.children.link(c)
        cols[name] = c

    return cols


# ==============================================================================
# 2. MATERIAŁY PROCEDURALNE (KOMPATYBILNE Z BLENDEREM 3.6 ORAZ 4.x)
# ==============================================================================

def set_bsdf(bsdf, names, value):
    for n in names:
        if n in bsdf.inputs:
            bsdf.inputs[n].default_value = value
            return


def make_mat(name, base_color, metallic=0.0, roughness=0.3, coat=0.0,
             transmission=0.0, ior=1.45, emission=None, emission_strength=0.0,
             alpha=1.0):
    mat = bpy.data.materials.get(name)
    if mat is None:
        mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    nodes.clear()

    out = nodes.new("ShaderNodeOutputMaterial")
    out.location = (300, 0)
    bsdf = nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.location = (0, 0)
    mat.node_tree.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    set_bsdf(bsdf, ["Base Color"], base_color)
    set_bsdf(bsdf, ["Metallic"], metallic)
    set_bsdf(bsdf, ["Roughness"], roughness)
    set_bsdf(bsdf, ["Coat Weight", "Clearcoat"], coat)
    set_bsdf(bsdf, ["Coat Roughness", "Clearcoat Roughness"], 0.04)
    set_bsdf(bsdf, ["Transmission Weight", "Transmission"], transmission)
    set_bsdf(bsdf, ["IOR"], ior)
    set_bsdf(bsdf, ["Alpha"], alpha)

    if emission is not None:
        set_bsdf(bsdf, ["Emission Color", "Emission"], emission)
        set_bsdf(bsdf, ["Emission Strength"], emission_strength)

    if alpha < 1.0 or transmission > 0.0:
        if hasattr(mat, "blend_method"):
            mat.blend_method = 'BLEND'
    mat.diffuse_color = base_color
    return mat


def create_materials():
    return {
        "paint": make_mat(
            "ZT_Charcoal_Paint", (0.030, 0.040, 0.046, 1.0),
            metallic=0.35, roughness=0.15, coat=1.0
        ),
        "chrome": make_mat(
            "ZT_Chrome", (0.88, 0.90, 0.92, 1.0),
            metallic=1.0, roughness=0.05, coat=0.3
        ),
        "brass": make_mat(
            "ZT_Brass_Gold", (0.74, 0.58, 0.28, 1.0),
            metallic=0.92, roughness=0.18, coat=0.4
        ),
        "decal_yellow": make_mat(
            "ZT_Zaibatsu_Yellow", (0.86, 0.66, 0.03, 1.0),
            metallic=0.05, roughness=0.22, coat=0.8
        ),
        "decal_grey": make_mat(
            "ZT_Roof_Frame_Grey", (0.24, 0.26, 0.27, 1.0),
            metallic=0.10, roughness=0.25, coat=0.8
        ),
        "decal_bg": make_mat(
            "ZT_Roof_Inner_Dark", (0.016, 0.020, 0.023, 1.0),
            metallic=0.20, roughness=0.20, coat=0.9
        ),
        "glass": make_mat(
            "ZT_Window_Glass", (0.72, 0.80, 0.82, 1.0),
            metallic=0.0, roughness=0.03, transmission=0.88, ior=1.50, alpha=0.32
        ),
        "headlight_lens": make_mat(
            "ZT_Headlight_Glass", (1.0, 0.97, 0.88, 1.0),
            metallic=0.0, roughness=0.08, transmission=0.85,
            emission=(1.0, 0.95, 0.82, 1.0), emission_strength=1.4, alpha=0.65
        ),
        "taillight_red": make_mat(
            "ZT_Taillight_Ruby", (0.72, 0.015, 0.015, 1.0),
            metallic=0.0, roughness=0.08, transmission=0.70,
            emission=(0.85, 0.02, 0.01, 1.0), emission_strength=1.5
        ),
        "rubber": make_mat(
            "ZT_Tire_Rubber", (0.020, 0.020, 0.022, 1.0),
            metallic=0.0, roughness=0.74
        ),
        "dark_matte": make_mat(
            "ZT_Dark_Matte", (0.010, 0.011, 0.013, 1.0),
            metallic=0.1, roughness=0.85
        ),
        "leather": make_mat(
            "ZT_Vintage_Leather", (0.045, 0.032, 0.026, 1.0),
            metallic=0.0, roughness=0.50
        ),
        "wood": make_mat(
            "ZT_Mahogany_Wood", (0.18, 0.055, 0.020, 1.0),
            metallic=0.0, roughness=0.18, coat=0.85
        ),
    }


# ==============================================================================
# 3. FUNKCJE GEOMETRYCZNE (BMESH LOFTING, REVOLVE, PROJEKCJA POWIERZCHNIOWA)
# ==============================================================================

def new_mesh_obj(name, bm, col, mat=None, smooth=True, recalc_normals=True):
    bmesh.ops.remove_doubles(bm, verts=bm.verts[:], dist=1e-5)
    bm.normal_update()
    if recalc_normals and len(bm.faces) > 0:
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    if smooth:
        for p in mesh.polygons:
            p.use_smooth = True
    obj = bpy.data.objects.new(name, mesh)
    col.objects.link(obj)
    if mat is not None:
        obj.data.materials.append(mat)
    return obj


def add_subsurf(obj, view_lvl=2, render_lvl=3, simple=False):
    mod = obj.modifiers.new("Subsurf", 'SUBSURF')
    mod.levels = view_lvl
    mod.render_levels = render_lvl
    if simple:
        mod.subdivision_type = 'SIMPLE'
    return mod


def add_boolean_diff(obj, cutter, name="BoolDiff"):
    mod = obj.modifiers.new(name, 'BOOLEAN')
    mod.operation = 'DIFFERENCE'
    mod.object = cutter
    try:
        mod.solver = 'FAST'
    except Exception:
        pass
    return mod


def hide_helper(obj):
    obj.display_type = 'BOUNDS'
    obj.hide_render = True
    obj.hide_set(True)
    for attr in ("visible_camera", "visible_diffuse", "visible_glossy",
                 "visible_transmission", "visible_shadow"):
        if hasattr(obj, attr):
            setattr(obj, attr, False)


def loft_closed_rings(name, rings, col, mat=None, subsurf=2, cap_ends=True):
    """Buduje zamkniętą siatkę quadów z przekrojów o tej samej liczbie punktów."""
    bm = bmesh.new()
    n_pts = len(rings[0])
    vert_rings = []

    for ring in rings:
        v_ring = [bm.verts.new(co) for co in ring]
        vert_rings.append(v_ring)

    for r in range(len(vert_rings) - 1):
        r1 = vert_rings[r]
        r2 = vert_rings[r + 1]
        for i in range(n_pts):
            j = (i + 1) % n_pts
            bm.faces.new((r1[i], r1[j], r2[j], r2[i]))

    if cap_ends:
        # Zamknięcie początku i końca fanem trójkątnym (szczelny manifold pod Boolean)
        first = vert_rings[0]
        c0 = sum((v.co for v in first), Vector()) / n_pts
        vc0 = bm.verts.new(c0)
        for i in range(n_pts):
            j = (i + 1) % n_pts
            bm.faces.new((vc0, first[j], first[i]))

        last = vert_rings[-1]
        c1 = sum((v.co for v in last), Vector()) / n_pts
        vc1 = bm.verts.new(c1)
        for i in range(n_pts):
            j = (i + 1) % n_pts
            bm.faces.new((vc1, last[i], last[j]))

    obj = new_mesh_obj(name, bm, col, mat=mat, smooth=True)
    if subsurf > 0:
        add_subsurf(obj, view_lvl=subsurf, render_lvl=max(subsurf, 3))
    return obj


def extrude_2d_prism(name, pts_2d, axis, val_min, val_max, col, mat=None):
    """Tworzy zamkniętą bryłę z profilu 2D wzdłuż wybranej osi ('X', 'Y', 'Z')."""
    bm = bmesh.new()

    def to_3d(u, v, w):
        if axis == 'X':
            return Vector((w, u, v))
        elif axis == 'Y':
            return Vector((u, w, v))
        return Vector((u, v, w))

    v_min = [bm.verts.new(to_3d(u, v, val_min)) for (u, v) in pts_2d]
    v_max = [bm.verts.new(to_3d(u, v, val_max)) for (u, v) in pts_2d]
    n = len(pts_2d)

    bm.faces.new(v_min[::-1])
    bm.faces.new(v_max)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((v_min[i], v_min[j], v_max[j], v_max[i]))

    return new_mesh_obj(name, bm, col, mat=mat, smooth=False)


def resample_polyline_2d(pts, step=0.015, closed=False):
    out = []
    count = len(pts) if closed else len(pts) - 1
    for i in range(count):
        p1 = Vector(pts[i])
        p2 = Vector(pts[(i + 1) % len(pts)])
        seg = p2 - p1
        dist = seg.length
        if dist < 1e-6:
            continue
        steps = max(1, int(math.ceil(dist / step)))
        for s in range(steps):
            out.append(p1.lerp(p2, s / steps))
    if not closed and len(pts) > 0:
        out.append(Vector(pts[-1]))
    return out


def apply_surface_projection(obj, target, axis, sign, offset, thickness, bevel=True):
    sw = obj.modifiers.new("Shrinkwrap", 'SHRINKWRAP')
    sw.target = target
    sw.wrap_method = 'PROJECT'
    sw.use_project_x = (axis == 'X')
    sw.use_project_y = (axis == 'Y')
    sw.use_project_z = (axis == 'Z')
    sw.use_negative_direction = (sign < 0)
    sw.use_positive_direction = (sign > 0)
    sw.offset = offset + 0.5 * thickness

    if thickness > 0.0:
        sol = obj.modifiers.new("Solidify", 'SOLIDIFY')
        sol.thickness = thickness
        sol.offset = 0.0

        if bevel and thickness >= 0.003:
            bev = obj.modifiers.new("Bevel", 'BEVEL')
            bev.width = min(0.0016, thickness * 0.28)
            bev.segments = 2
            bev.limit_method = 'ANGLE'


def create_surface_ribbon(name, raw_pts_2d, width, axis, sign, start_coord,
                          target, offset, thickness, col, mat, closed=False,
                          step=0.015, bevel=True):
    """Tworzy listwę 3D idealnie przylegającą do wyoblonej powierzchni nadwozia."""
    pts = resample_polyline_2d(raw_pts_2d, step=step, closed=closed)
    n = len(pts)
    if n < 2:
        return None

    normals = []
    for i in range(n):
        if closed:
            p_prev = pts[(i - 1) % n]
            p_curr = pts[i]
            p_next = pts[(i + 1) % n]
            t1 = (p_curr - p_prev).normalized()
            t2 = (p_next - p_curr).normalized()
            n1 = Vector((-t1.y, t1.x))
            n2 = Vector((-t2.y, t2.x))
            m = n1 + n2
            if m.length < 1e-5:
                miter = n2
            else:
                m.normalize()
                miter = m / max(0.45, m.dot(n2))
            normals.append(miter)
        else:
            if i == 0:
                t = (pts[1] - pts[0]).normalized()
                normals.append(Vector((-t.y, t.x)))
            elif i == n - 1:
                t = (pts[-1] - pts[-2]).normalized()
                normals.append(Vector((-t.y, t.x)))
            else:
                t1 = (pts[i] - pts[i - 1]).normalized()
                t2 = (pts[i + 1] - pts[i]).normalized()
                n1 = Vector((-t1.y, t1.x))
                n2 = Vector((-t2.y, t2.x))
                m = n1 + n2
                if m.length < 1e-5:
                    normals.append(n2)
                else:
                    m.normalize()
                    normals.append(m / max(0.45, m.dot(n2)))

    def to_3d(p2):
        if axis == 'X':
            return Vector((start_coord, p2.x, p2.y))
        elif axis == 'Y':
            return Vector((p2.x, start_coord, p2.y))
        return Vector((p2.x, p2.y, start_coord))

    bm = bmesh.new()
    left_v = []
    right_v = []
    hw = 0.5 * width
    for p, nrm in zip(pts, normals):
        left_v.append(bm.verts.new(to_3d(p - nrm * hw)))
        right_v.append(bm.verts.new(to_3d(p + nrm * hw)))

    seg_count = n if closed else n - 1
    for i in range(seg_count):
        j = (i + 1) % n
        bm.faces.new((left_v[i], right_v[i], right_v[j], left_v[j]))

    obj = new_mesh_obj(name, bm, col, mat=mat, smooth=True, recalc_normals=False)
    apply_surface_projection(obj, target, axis, sign, offset, thickness, bevel=bevel)
    return obj


def create_surface_sheet(name, pts_2d, axis, sign, start_coord, target,
                         offset, thickness, col, mat, subsurf_cuts=3):
    """Tworzy arkusz (np. szybę lub tło logo) dopasowany do powierzchni auta."""
    bm = bmesh.new()

    def to_3d(u, v):
        if axis == 'X':
            return Vector((start_coord, u, v))
        elif axis == 'Y':
            return Vector((u, start_coord, v))
        return Vector((u, v, start_coord))

    verts = [bm.verts.new(to_3d(u, v)) for (u, v) in pts_2d]
    center = sum((v.co for v in verts), Vector()) / len(verts)
    vc = bm.verts.new(center)
    n = len(verts)
    for i in range(n):
        j = (i + 1) % n
        # Podział na quady przez środek krawędzi dla równej siatki pod Shrinkwrap
        vm_i = bm.verts.new(0.5 * (verts[i].co + verts[(i - 1) % n].co))
        vm_j = bm.verts.new(0.5 * (verts[i].co + verts[j].co))
        bm.faces.new((vc, vm_i, verts[i], vm_j))

    obj = new_mesh_obj(name, bm, col, mat=mat, smooth=True, recalc_normals=False)
    if subsurf_cuts > 0:
        add_subsurf(obj, view_lvl=subsurf_cuts, render_lvl=subsurf_cuts, simple=True)
    apply_surface_projection(obj, target, axis, sign, offset, thickness, bevel=False)
    return obj


def revolve_profile_x(name, profile_dx_r, center, side, segments, col, mat):
    """Obraca profil (dx, r) wokół osi koła równoległej do osi X."""
    bm = bmesh.new()
    cx, cy, cz = center
    rings = []
    for dx, r in profile_dx_r:
        ring = []
        for s in range(segments):
            ang = 2.0 * math.pi * s / segments
            x = cx + side * dx
            y = cy + r * math.cos(ang)
            z = cz + r * math.sin(ang)
            ring.append(bm.verts.new((x, y, z)))
        rings.append(ring)

    for k in range(len(rings) - 1):
        r1 = rings[k]
        r2 = rings[k + 1]
        for s in range(segments):
            sn = (s + 1) % segments
            bm.faces.new((r1[s], r1[sn], r2[sn], r2[s]))

    return new_mesh_obj(name, bm, col, mat=mat, smooth=True)


def revolve_profile_local(name, profile_dy_r, origin, rot_euler, segments, col, mat):
    """Obraca profil (dy, r) wokół lokalnej osi Y (np. reflektory pociskowe, lampy)."""
    bm = bmesh.new()
    rot_mat = Euler(rot_euler, 'XYZ').to_matrix().to_4x4()
    trans_mat = Matrix.Translation(Vector(origin)) @ rot_mat

    rings = []
    for dy, r in profile_dy_r:
        ring = []
        for s in range(segments):
            ang = 2.0 * math.pi * s / segments
            local_p = Vector((r * math.cos(ang), dy, r * math.sin(ang)))
            ring.append(bm.verts.new(trans_mat @ local_p))
        rings.append(ring)

    for k in range(len(rings) - 1):
        r1 = rings[k]
        r2 = rings[k + 1]
        for s in range(segments):
            sn = (s + 1) % segments
            bm.faces.new((r1[s], r1[sn], r2[sn], r2[s]))

    return new_mesh_obj(name, bm, col, mat=mat, smooth=True)


def rounded_rect_2d(u_min, u_max, v_min, v_max, r, corner_segs=5):
    r = min(r, 0.45 * (u_max - u_min), 0.45 * (v_max - v_min))
    corners = [
        (u_max - r, v_max - r, 0.0, 0.5 * math.pi),
        (u_min + r, v_max - r, 0.5 * math.pi, math.pi),
        (u_min + r, v_min + r, math.pi, 1.5 * math.pi),
        (u_max - r, v_min + r, 1.5 * math.pi, 2.0 * math.pi),
    ]
    pts = []
    for cu, cv, a0, a1 in corners:
        for s in range(corner_segs + 1):
            a = a0 + (a1 - a0) * (s / corner_segs)
            pts.append((cu + r * math.cos(a), cv + r * math.sin(a)))
    return pts


# ==============================================================================
# 4. GŁÓWNA KAROSERIA FASTBACK + BŁOTNIKI PONTONOWE + PROGI
# ==============================================================================

def build_body_ring(y, z_bot, z_belt, z_upper, z_roof,
                    w_bot, w_flank, w_belt, w_upper, w_roof,
                    dy_top=0.0, dy_bot=0.0, dy_pillar=0.0):
    """14-punktowy symetryczny przekrój poprzeczny nadwozia streamline coupé."""
    z_flank = 0.5 * (z_bot + z_belt)
    return [
        Vector((0.0,          y + dy_bot,           z_bot)),            # 0: dół środek
        Vector((0.55 * w_bot, y + 0.4 * dy_bot,     z_bot)),            # 1: dół P
        Vector((w_bot,        y,                    z_bot + 0.035)),    # 2: krawędź progu P
        Vector((w_flank,      y,                    z_flank)),          # 3: bok dolny P
        Vector((w_belt,       y,                    z_belt)),           # 4: linia pasa P
        Vector((w_upper,      y - dy_pillar,        z_upper)),          # 5: słupek / góra maski P
        Vector((w_roof,       y - 0.5 * dy_pillar,  z_roof - 0.035)),   # 6: bark dachu P
        Vector((0.0,          y + dy_top,           z_roof)),           # 7: grzbiet dachu / maski
        Vector((-w_roof,      y - 0.5 * dy_pillar,  z_roof - 0.035)),   # 8: bark dachu L
        Vector((-w_upper,     y - dy_pillar,        z_upper)),          # 9: słupek / góra maski L
        Vector((-w_belt,      y,                    z_belt)),           # 10: linia pasa L
        Vector((-w_flank,     y,                    z_flank)),          # 11: bok dolny L
        Vector((-w_bot,       y,                    z_bot + 0.035)),    # 12: krawędź progu L
        Vector((-0.55 * w_bot, y + 0.4 * dy_bot,    z_bot)),            # 13: dół L
    ]


def create_main_body_and_ref(cols, mats):
    # Stacje od tylnego ogona fastback (y = -2.35) do szpiczastego nosa V-grilla (y = +2.29)
    stations = [
        # y,     z_bot, z_belt, z_up,  z_roof, w_bot, w_flk, w_blt, w_up,  w_rf,  dy_top, dy_bot, dy_pil
        (-2.35,  0.30,  0.44,   0.53,  0.59,   0.20,  0.30,  0.34,  0.28,  0.15,  -0.04,  -0.02,  0.00),
        (-2.10,  0.26,  0.58,   0.78,  0.89,   0.36,  0.47,  0.51,  0.45,  0.29,  -0.02,   0.00,  0.00),
        (-1.68,  0.24,  0.79,   1.05,  1.19,   0.46,  0.56,  0.60,  0.54,  0.41,   0.00,   0.00,  0.00),
        (-1.18,  0.23,  0.95,   1.25,  1.42,   0.53,  0.63,  0.66,  0.58,  0.46,   0.00,   0.00,  0.00),
        (-0.48,  0.22,  1.02,   1.33,  1.52,   0.58,  0.67,  0.70,  0.61,  0.49,   0.00,   0.00,  0.00),
        ( 0.16,  0.22,  1.03,   1.31,  1.47,   0.56,  0.65,  0.68,  0.57,  0.44,   0.08,   0.00,  0.03),
        ( 0.56,  0.23,  1.01,   1.06,  1.11,   0.51,  0.60,  0.62,  0.54,  0.35,   0.11,   0.00,  0.02),
        ( 0.74,  0.24,  0.99,   1.04,  1.09,   0.46,  0.54,  0.56,  0.49,  0.31,   0.06,   0.00,  0.00),
        ( 1.45,  0.26,  0.95,   1.00,  1.05,   0.33,  0.40,  0.42,  0.37,  0.22,   0.05,   0.00,  0.00),
        ( 2.12,  0.28,  0.86,   0.94,  0.99,   0.20,  0.26,  0.28,  0.25,  0.15,   0.09,   0.05,  0.00),
        ( 2.27,  0.26,  0.66,   0.85,  0.94,   0.11,  0.20,  0.23,  0.20,  0.11,   0.14,   0.10,  0.00),
    ]

    rings = [build_body_ring(*st) for st in stations]

    # Główna karoseria (otrzyma wycięcia okien i wnętrza kabiny)
    main_body = loft_closed_rings(
        "ZType_Main_Body", rings, cols["01_Bodywork"], mat=mats["paint"], subsurf=3
    )

    # Niewidoczna powierzchnia referencyjna (cel modyfikatorów Shrinkwrap dla szyb, ramek i logo 'Z')
    body_ref = loft_closed_rings(
        "ZType_Body_Surface_Ref", rings, cols["06_Studio_And_Helpers"], mat=None, subsurf=3
    )
    hide_helper(body_ref)

    # Wewnętrzna bryła wydrążająca kabinę (dzięki czemu widać wnętrze na wylot przez szyby)
    hollow_stations = [
        (-1.54, 0.36, 0.78, 0.99, 1.12, 0.38, 0.48, 0.52, 0.46, 0.34, 0.00, 0.00, 0.00),
        (-1.15, 0.35, 0.90, 1.18, 1.34, 0.45, 0.55, 0.58, 0.50, 0.39, 0.00, 0.00, 0.00),
        (-0.48, 0.34, 0.96, 1.26, 1.44, 0.50, 0.59, 0.62, 0.53, 0.42, 0.00, 0.00, 0.00),
        ( 0.14, 0.34, 0.97, 1.24, 1.39, 0.48, 0.57, 0.60, 0.49, 0.37, 0.07, 0.00, 0.02),
        ( 0.48, 0.35, 0.94, 0.99, 1.03, 0.43, 0.51, 0.53, 0.46, 0.29, 0.08, 0.00, 0.01),
    ]
    hollow_rings = [build_body_ring(*st) for st in hollow_stations]
    cabin_hollow = loft_closed_rings(
        "Helper_Cabin_Hollow_Cutter", hollow_rings, cols["06_Studio_And_Helpers"], subsurf=2
    )
    add_boolean_diff(main_body, cabin_hollow, name="Bool_Cabin_Hollow")
    hide_helper(cabin_hollow)

    return main_body, body_ref


def build_fender_ring(side, y, x_in, x_peak, x_out, z_bot, z_in_top, z_peak):
    """10-punktowy przekrój błotnika pontonowego z lat 40."""
    pts = [
        Vector((side * x_in,                         y, z_bot + 0.04)),
        Vector((side * x_in,                         y, 0.5 * (z_bot + z_in_top))),
        Vector((side * (x_in + 0.06),                y, z_in_top)),
        Vector((side * (0.5 * (x_in + x_peak)),      y, z_peak - 0.025)),
        Vector((side * x_peak,                       y, z_peak)),
        Vector((side * (0.5 * (x_peak + x_out)),     y, z_peak - 0.035)),
        Vector((side * (x_out - 0.012),              y, 0.55 * z_peak + 0.45 * z_bot)),
        Vector((side * x_out,                        y, z_bot + 0.09)),
        Vector((side * (x_out - 0.028),              y, z_bot)),
        Vector((side * (0.5 * (x_in + x_out)),       y, z_bot)),
    ]
    return pts if side > 0 else pts[::-1]


def create_pontoon_fenders_and_boards(cols, mats):
    front_stations = [
        # y,     x_in, x_peak, x_out, z_bot, z_in_top, z_peak
        ( 0.04,  0.54, 0.70,   0.84,  0.23,  0.28,     0.30),
        ( 0.34,  0.50, 0.68,   0.85,  0.23,  0.38,     0.44),
        ( 0.72,  0.43, 0.66,   0.88,  0.23,  0.54,     0.64),
        ( 1.10,  0.35, 0.65,   0.91,  0.23,  0.67,     0.80),
        ( 1.48,  0.29, 0.65,   0.93,  0.24,  0.73,     0.88),
        ( 1.86,  0.25, 0.64,   0.92,  0.25,  0.69,     0.84),
        ( 2.18,  0.21, 0.59,   0.85,  0.30,  0.57,     0.71),
        ( 2.34,  0.19, 0.52,   0.73,  0.34,  0.45,     0.51),
    ]

    rear_stations = [
        (-2.34,  0.23, 0.48,   0.68,  0.31,  0.39,     0.43),
        (-2.08,  0.33, 0.60,   0.83,  0.26,  0.52,     0.60),
        (-1.76,  0.42, 0.68,   0.91,  0.24,  0.66,     0.76),
        (-1.42,  0.47, 0.72,   0.94,  0.24,  0.76,     0.86),
        (-1.16,  0.50, 0.72,   0.94,  0.24,  0.74,     0.84),
        (-0.88,  0.52, 0.72,   0.91,  0.235, 0.58,     0.66),
        (-0.68,  0.54, 0.72,   0.85,  0.23,  0.33,     0.37),
    ]

    rear_refs = {}

    for side, tag in ((1, "R"), (-1, "L")):
        # 1. Przedni błotnik pontonowy
        f_rings = [build_fender_ring(side, *st) for st in front_stations]
        f_fender = loft_closed_rings(
            f"ZType_Front_Fender_{tag}", f_rings, cols["01_Bodywork"],
            mat=mats["paint"], subsurf=3
        )

        # Wycięcie łuku przedniego koła + wewnętrzne nadkole
        arch_pts = []
        segs = 48
        for s in range(segs):
            a = 2.0 * math.pi * s / segs
            arch_pts.append((1.48 + 0.425 * math.cos(a), 0.355 + 0.425 * math.sin(a)))
        arch_pts.extend([(1.48 + 0.425, 0.10), (1.48 - 0.425, 0.10)])
        # Czysty cylinder z dolnym otwarciem na przednie koło
        cyl_pts = [(1.48 + 0.425 * math.cos(2 * math.pi * s / segs),
                    0.355 + 0.425 * math.sin(2 * math.pi * s / segs)) for s in range(segs)]
        x0 = 0.50 * side
        x1 = 1.05 * side
        cutter_f = extrude_2d_prism(
            f"Helper_Front_Arch_Cutter_{tag}", cyl_pts, 'X',
            min(x0, x1), max(x0, x1), cols["06_Studio_And_Helpers"]
        )
        add_boolean_diff(f_fender, cutter_f, name="Bool_Wheel_Arch")
        hide_helper(cutter_f)

        # Wewnętrzna czarna osłona nadkola przedniego
        liner_pts = [(1.48 + 0.415 * math.cos(math.pi * s / 28),
                      0.355 + 0.415 * math.sin(math.pi * s / 28)) for s in range(29)]
        lx0, lx1 = sorted((0.52 * side, 0.88 * side))
        extrude_2d_prism(
            f"ZType_Front_Wheelhouse_Liner_{tag}", liner_pts, 'X',
            lx0, lx1, cols["01_Bodywork"], mat=mats["dark_matte"]
        )

        # 2. Tylny błotnik pontonowy z zakrytym nadkolem (Fender Skirt)
        r_rings = [build_fender_ring(side, *st) for st in rear_stations]
        r_fender = loft_closed_rings(
            f"ZType_Rear_Fender_{tag}", r_rings, cols["01_Bodywork"],
            mat=mats["paint"], subsurf=3
        )
        r_ref = loft_closed_rings(
            f"ZType_Rear_Fender_Ref_{tag}", r_rings, cols["06_Studio_And_Helpers"],
            mat=None, subsurf=3
        )
        hide_helper(r_ref)
        rear_refs[side] = r_ref

        # Wewnętrzna kieszeń na tylne koło (zatrzymuje się przed zewnętrzną osłoną skirtu x=0.94!)
        rcyl_pts = [( -1.42 + 0.41 * math.cos(2 * math.pi * s / segs),
                       0.355 + 0.41 * math.sin(2 * math.pi * s / segs)) for s in range(segs)]
        rx0, rx1 = sorted((0.52 * side, 0.885 * side))
        cutter_r = extrude_2d_prism(
            f"Helper_Rear_Pocket_Cutter_{tag}", rcyl_pts, 'X',
            rx0, rx1, cols["06_Studio_And_Helpers"]
        )
        add_boolean_diff(r_fender, cutter_r, name="Bool_Rear_Wheel_Pocket")
        hide_helper(cutter_r)

        # Chromowana osłona przeciwkamieniowa (Stone Guard) z przodu tylnego błotnika
        guard_poly = [
            (-0.69, 0.24), (-0.90, 0.24), (-0.91, 0.44), (-0.75, 0.39)
        ]
        create_surface_sheet(
            f"ZType_Rear_Stone_Guard_{tag}", guard_poly, 'X', -side, side * 1.05,
            r_ref, offset=0.001, thickness=0.005, col=cols["02_Chrome_And_Trim"],
            mat=mats["chrome"], subsurf_cuts=3
        )

        # Skrzydlaty chromowany detal na zakrytym tylnym nadkolu (Skirt Spear)
        spear_pts = [(-1.24, 0.34), (-1.70, 0.34)]
        create_surface_ribbon(
            f"ZType_Skirt_Wing_Spear_{tag}", spear_pts, width=0.022,
            axis='X', sign=-side, start_coord=side * 1.05, target=r_ref,
            offset=0.001, thickness=0.006, col=cols["02_Chrome_And_Trim"],
            mat=mats["chrome"]
        )
        create_surface_ribbon(
            f"ZType_Skirt_Wing_Upper_{tag}", [(-1.26, 0.356), (-1.56, 0.356)], width=0.008,
            axis='X', sign=-side, start_coord=side * 1.05, target=r_ref,
            offset=0.001, thickness=0.005, col=cols["02_Chrome_And_Trim"],
            mat=mats["chrome"]
        )

        # Szczelina obrysu zdejmowanej osłony tylnego koła (Fender Skirt Seam)
        skirt_arch = []
        for s in range(25):
            a = math.pi * (s / 24)
            skirt_arch.append((-1.42 + 0.41 * math.cos(a), 0.245 + 0.34 * math.sin(a)))
        create_surface_ribbon(
            f"ZType_Skirt_Panel_Seam_{tag}", skirt_arch, width=0.004,
            axis='X', sign=-side, start_coord=side * 1.05, target=r_ref,
            offset=0.0005, thickness=0.0015, col=cols["01_Bodywork"],
            mat=mats["dark_matte"], bevel=False
        )

        # 3. Progi boczne (Running Boards) z 3 chromowanymi listwami
        board_rings = []
        for yb, x_outer in ((-0.74, 0.855), (-0.40, 0.845), (0.00, 0.845), (0.36, 0.850)):
            pts = [
                Vector((side * 0.52,              yb, 0.215)),
                Vector((side * 0.52,              yb, 0.245)),
                Vector((side * (x_outer - 0.015), yb, 0.245)),
                Vector((side * x_outer,           yb, 0.232)),
                Vector((side * (x_outer - 0.015), yb, 0.215)),
            ]
            board_rings.append(pts if side > 0 else pts[::-1])
        loft_closed_rings(
            f"ZType_Running_Board_{tag}", board_rings, cols["01_Bodywork"],
            mat=mats["paint"], subsurf=2
        )

        for idx, xr in enumerate((0.68, 0.74, 0.80)):
            rib_pts = [(xr * side - 0.005, -0.68), (xr * side + 0.005, -0.68),
                       (xr * side + 0.005,  0.28), (xr * side - 0.005,  0.28)]
            extrude_2d_prism(
                f"ZType_Running_Board_Rib_{tag}_{idx+1}", rib_pts, 'Z',
                0.244, 0.250, cols["02_Chrome_And_Trim"], mat=mats["chrome"]
            )

    return rear_refs


# ==============================================================================
# 5. SZYBY, CHROMOWANE RAMKI OKIEN, WYCIERACZKI I LINIE PODZIAŁU BLACH
# ==============================================================================

def create_windows_and_shutlines(main_body, body_ref, cols, mats):
    # --- A. DZIELONA PRZEDNIA SZYBA V-WINDSHIELD ---
    for side, tag in ((1, "R"), (-1, "L")):
        ws_poly = [
            (side * 0.024, 1.13),
            (side * 0.435, 1.12),
            (side * 0.405, 1.385),
            (side * 0.024, 1.405),
        ]
        if side < 0:
            ws_poly = ws_poly[::-1]

        ws_cutter = extrude_2d_prism(
            f"Helper_Windshield_Cutter_{tag}", ws_poly, 'Y',
            0.05, 0.90, cols["06_Studio_And_Helpers"]
        )
        add_boolean_diff(main_body, ws_cutter, name=f"Bool_Windshield_{tag}")
        hide_helper(ws_cutter)

        create_surface_sheet(
            f"ZType_Windshield_Glass_{tag}", ws_poly, 'Y', -1, 1.15,
            body_ref, offset=-0.006, thickness=0.005,
            col=cols["03_Glass_And_Lights"], mat=mats["glass"], subsurf_cuts=3
        )
        create_surface_ribbon(
            f"ZType_Windshield_Chrome_Frame_{tag}", ws_poly, width=0.018,
            axis='Y', sign=-1, start_coord=1.15, target=body_ref,
            offset=0.001, thickness=0.008, col=cols["02_Chrome_And_Trim"],
            mat=mats["chrome"], closed=True
        )

        # Chromowane wycieraczki szyby przedniej
        wiper_pts = [(side * 0.09, 1.135), (side * 0.33, 1.175)]
        create_surface_ribbon(
            f"ZType_Windshield_Wiper_{tag}", wiper_pts, width=0.009,
            axis='Y', sign=-1, start_coord=1.15, target=body_ref,
            offset=0.008, thickness=0.007, col=cols["02_Chrome_And_Trim"],
            mat=mats["chrome"]
        )

    # Centralny pionowy chromowany słupek dzielący przednią szybę
    create_surface_ribbon(
        "ZType_Windshield_Center_Divider", [(0.0, 1.115), (0.0, 1.42)], width=0.026,
        axis='Y', sign=-1, start_coord=1.15, target=body_ref,
        offset=0.002, thickness=0.010, col=cols["02_Chrome_And_Trim"],
        mat=mats["chrome"]
    )

    # --- B. BOCZNE SZYBY DRZWI + TYLNE OKIENKA BOCZNE (QUARTER WINDOWS) ---
    door_win_2d = [
        (-0.42, 1.06), ( 0.35, 1.06), ( 0.25, 1.22),
        ( 0.09, 1.355), (-0.16, 1.385), (-0.42, 1.375)
    ]
    quarter_win_2d = [
        (-0.49, 1.06), (-0.49, 1.365), (-0.70, 1.315),
        (-0.90, 1.19), (-0.98, 1.08),  (-0.88, 1.06)
    ]

    for side, tag in ((1, "R"), (-1, "L")):
        for w_name, poly in (("Door_Window", door_win_2d), ("Quarter_Window", quarter_win_2d)):
            x0, x1 = sorted((0.26 * side, 0.88 * side))
            sc = extrude_2d_prism(
                f"Helper_{w_name}_Cutter_{tag}", poly, 'X',
                x0, x1, cols["06_Studio_And_Helpers"]
            )
            add_boolean_diff(main_body, sc, name=f"Bool_{w_name}_{tag}")
            hide_helper(sc)

            create_surface_sheet(
                f"ZType_{w_name}_Glass_{tag}", poly, 'X', -side, side * 1.02,
                body_ref, offset=-0.006, thickness=0.005,
                col=cols["03_Glass_And_Lights"], mat=mats["glass"], subsurf_cuts=3
            )
            create_surface_ribbon(
                f"ZType_{w_name}_Chrome_Frame_{tag}", poly, width=0.017,
                axis='X', sign=-side, start_coord=side * 1.02, target=body_ref,
                offset=0.001, thickness=0.008, col=cols["02_Chrome_And_Trim"],
                mat=mats["chrome"], closed=True
            )

        # Linie podziału drzwi coupé (Shutlines) + klamka
        door_seam = [
            (0.40, 1.01), (0.41, 0.50), (0.32, 0.34),
            (-0.40, 0.34), (-0.455, 0.45), (-0.455, 1.02)
        ]
        create_surface_ribbon(
            f"ZType_Door_Shutline_{tag}", door_seam, width=0.005,
            axis='X', sign=-side, start_coord=side * 1.02, target=body_ref,
            offset=0.0005, thickness=0.0015, col=cols["01_Bodywork"],
            mat=mats["dark_matte"], bevel=False
        )

        # Chromowana klamka drzwi
        create_surface_ribbon(
            f"ZType_Door_Handle_{tag}", [(-0.40, 0.96), (-0.28, 0.96)], width=0.016,
            axis='X', sign=-side, start_coord=side * 1.02, target=body_ref,
            offset=0.006, thickness=0.016, col=cols["02_Chrome_And_Trim"],
            mat=mats["chrome"]
        )

    # --- C. DZIELONA OWALNA TYLNA SZYBA (SPLIT OVAL REAR WINDOW) ---
    for side, tag in ((1, "R"), (-1, "L")):
        u0, u1 = sorted((side * 0.036, side * 0.34))
        oval_2d = rounded_rect_2d(u0, u1, -1.46, -1.04, r=0.085, corner_segs=6)

        rc = extrude_2d_prism(
            f"Helper_Rear_Oval_Cutter_{tag}", oval_2d, 'Z',
            0.96, 1.62, cols["06_Studio_And_Helpers"]
        )
        add_boolean_diff(main_body, rc, name=f"Bool_Rear_Oval_{tag}")
        hide_helper(rc)

        create_surface_sheet(
            f"ZType_Rear_Oval_Glass_{tag}", oval_2d, 'Z', -1, 1.68,
            body_ref, offset=-0.006, thickness=0.005,
            col=cols["03_Glass_And_Lights"], mat=mats["glass"], subsurf_cuts=3
        )
        create_surface_ribbon(
            f"ZType_Rear_Oval_Chrome_Frame_{tag}", oval_2d, width=0.017,
            axis='Z', sign=-1, start_coord=1.68, target=body_ref,
            offset=0.001, thickness=0.008, col=cols["02_Chrome_And_Trim"],
            mat=mats["chrome"], closed=True
        )

    # Obrys klapy bagażnika fastback + szczelina podszybia maski
    trunk_seam = [
        (-0.38, -1.58), (0.0, -1.54), (0.38, -1.58),
        (0.35, -1.96),  (0.22, -2.25), (0.0, -2.30),
        (-0.22, -2.25), (-0.35, -1.96)
    ]
    create_surface_ribbon(
        "ZType_Trunk_Shutline", trunk_seam, width=0.005,
        axis='Z', sign=-1, start_coord=1.68, target=body_ref,
        offset=0.0005, thickness=0.0015, col=cols["01_Bodywork"],
        mat=mats["dark_matte"], closed=True, bevel=False
    )

    cowl_seam = [(-0.56, 0.62), (0.0, 0.70), (0.56, 0.62)]
    create_surface_ribbon(
        "ZType_Hood_Cowl_Shutline", cowl_seam, width=0.005,
        axis='Z', sign=-1, start_coord=1.68, target=body_ref,
        offset=0.0005, thickness=0.0015, col=cols["01_Bodywork"],
        mat=mats["dark_matte"], bevel=False
    )


# ==============================================================================
# 6. LOGO ZAIBATSU "Z" NA DACHU + CHROMY MASKI, ŻALUZJE I EMBLEMATY
# ==============================================================================

def create_roof_z_decal_and_trim(body_ref, cols, mats):
    # 1. Ciemne tło pod literą 'Z' + Szara kwadratowa ramka na dachu
    bg_square = [(-0.37, -0.85), (0.37, -0.85), (0.37, -0.11), (-0.37, -0.11)]
    create_surface_sheet(
        "ZType_Roof_Logo_Dark_BG", bg_square, 'Z', -1, 1.70,
        body_ref, offset=0.0010, thickness=0.0010,
        col=cols["05_Interior_And_Decal"], mat=mats["decal_bg"], subsurf_cuts=4
    )

    frame_square = [(-0.39, -0.87), (0.39, -0.87), (0.39, -0.09), (-0.39, -0.09)]
    create_surface_ribbon(
        "ZType_Roof_Logo_Grey_Frame", frame_square, width=0.046,
        axis='Z', sign=-1, start_coord=1.70, target=body_ref,
        offset=0.0018, thickness=0.0015, col=cols["05_Interior_And_Decal"],
        mat=mats["decal_grey"], closed=True, bevel=False
    )

    # 2. Żółta litera 'Z' zorientowana dokładnie jak na oryginalnym spricie z GTA 2:
    # Belka przednia i tylna równoległe do szyb, przekątna od (+X, przód) do (-X, tył).
    bm = bmesh.new()
    z_start = 1.70

    def add_subdivided_quad(p00, p10, p11, p01, nx=16, ny=4):
        p00, p10, p11, p01 = map(Vector, (p00, p10, p11, p01))
        grid = []
        for iy in range(ny + 1):
            ty = iy / ny
            left = p00.lerp(p01, ty)
            right = p10.lerp(p11, ty)
            row = []
            for ix in range(nx + 1):
                tx = ix / nx
                pt = left.lerp(right, tx)
                row.append(bm.verts.new((pt.x, pt.y, z_start)))
            grid.append(row)
        for iy in range(ny):
            for ix in range(nx):
                bm.faces.new((grid[iy][ix], grid[iy][ix + 1],
                              grid[iy + 1][ix + 1], grid[iy + 1][ix]))

    # Belka przednia, przekątna i belka tylna (wspólne węzły zespawane przez remove_doubles)
    add_subdivided_quad((-0.30, -0.26), ( 0.30, -0.26), ( 0.30, -0.16), (-0.30, -0.16), 18, 4)
    add_subdivided_quad((-0.30, -0.70), (-0.16, -0.70), ( 0.30, -0.26), ( 0.16, -0.26), 6, 18)
    add_subdivided_quad((-0.30, -0.80), ( 0.30, -0.80), ( 0.30, -0.70), (-0.30, -0.70), 18, 4)

    z_obj = new_mesh_obj(
        "ZType_Roof_Yellow_Z", bm, cols["05_Interior_And_Decal"],
        mat=mats["decal_yellow"], smooth=True, recalc_normals=False
    )
    apply_surface_projection(
        z_obj, body_ref, axis='Z', sign=-1, offset=0.0026, thickness=0.0018, bevel=False
    )

    # 3. Dwukolorowa (mosiądz + chrom) listwa wzdłuż środka maski
    create_surface_ribbon(
        "ZType_Hood_Brass_Strip", [(0.0, 0.68), (0.0, 2.22)], width=0.082,
        axis='Z', sign=-1, start_coord=1.60, target=body_ref,
        offset=0.0012, thickness=0.003, col=cols["02_Chrome_And_Trim"],
        mat=mats["brass"]
    )
    create_surface_ribbon(
        "ZType_Hood_Chrome_Center_Spear", [(0.0, 0.66), (0.0, 2.30)], width=0.022,
        axis='Z', sign=-1, start_coord=1.60, target=body_ref,
        offset=0.0035, thickness=0.009, col=cols["02_Chrome_And_Trim"],
        mat=mats["chrome"]
    )

    # 4. Boczne listwy pasa (Beltline) oraz 6 poziomych żaluzji maski (Louvers)
    beltline_pts = [
        (2.14, 0.945), (1.45, 0.985), (0.60, 1.015),
        (-0.45, 1.025), (-1.10, 1.015)
    ]
    for side, tag in ((1, "R"), (-1, "L")):
        create_surface_ribbon(
            f"ZType_Beltline_Chrome_{tag}", beltline_pts, width=0.016,
            axis='X', sign=-side, start_coord=side * 1.02, target=body_ref,
            offset=0.001, thickness=0.006, col=cols["02_Chrome_And_Trim"],
            mat=mats["chrome"]
        )

        # 6 zwężających się ku dołowi chromowanych żaluzji bocznych maski
        for i in range(6):
            z_l = 0.935 - i * 0.024
            y_front = 1.62 - i * 0.075
            y_back = 0.88 + i * 0.012
            create_surface_ribbon(
                f"ZType_Hood_Louver_{tag}_{i+1}", [(y_back, z_l), (y_front, z_l)],
                width=0.009, axis='X', sign=-side, start_coord=side * 1.02,
                target=body_ref, offset=0.001, thickness=0.006,
                col=cols["02_Chrome_And_Trim"], mat=mats["chrome"]
            )

    # 5. Emblemat skrzydlaty i pionowa chromowana klamka na tylnej klapie
    wing_emblem = [(-0.14, -1.78), (0.0, -1.765), (0.14, -1.78)]
    create_surface_ribbon(
        "ZType_Trunk_Winged_Emblem", wing_emblem, width=0.020,
        axis='Z', sign=-1, start_coord=1.60, target=body_ref,
        offset=0.002, thickness=0.007, col=cols["02_Chrome_And_Trim"],
        mat=mats["chrome"]
    )
    medallion = rounded_rect_2d(-0.026, 0.026, -1.80, -1.75, r=0.024, corner_segs=6)
    create_surface_sheet(
        "ZType_Trunk_Emblem_Medallion", medallion, 'Z', -1, 1.60,
        body_ref, offset=0.003, thickness=0.010, col=cols["02_Chrome_And_Trim"],
        mat=mats["chrome"], subsurf_cuts=2
    )
    create_surface_ribbon(
        "ZType_Trunk_Vertical_Handle", [(0.0, -1.96), (0.0, -2.29)], width=0.018,
        axis='Z', sign=-1, start_coord=1.60, target=body_ref,
        offset=0.002, thickness=0.012, col=cols["02_Chrome_And_Trim"],
        mat=mats["chrome"]
    )


# ==============================================================================
# 7. SZPICZASTY GRILL V-WATERFALL, ZDERZAKI, WYDECH I ŚWIATŁA
# ==============================================================================

def grille_bounds_at_x(ax):
    """Zwraca (z_min, z_max) obrysu tarczy grilla dla danego |x| <= 0.215."""
    t = min(1.0, ax / 0.215)
    z_min = 0.255 + 0.34 * (t ** 1.45)
    z_max = 0.945 + 0.018 * math.sin(math.pi * min(1.0, ax / 0.16)) - 0.08 * (t ** 3.0)
    return z_min, z_max


def grille_y_at(ax, z):
    """Płaszczyzna V-nosa grilla wysunięta do przodu na osi X=0."""
    z_norm = (z - 0.25) / 0.70
    y_center = 2.37 + 0.065 * z_norm
    return y_center - 0.50 * ax


def create_waterfall_grille(cols, mats):
    # 1. Zewnętrzna chromowana rama grilla V-waterfall (krzywa 3D z fazowaniem)
    outline_pts = []
    steps_half = 24
    # Prawa połówka od góry do szpica na dole
    for i in range(steps_half + 1):
        u = i / steps_half
        if u < 0.35:
            ax = 0.212 * math.sin(0.5 * math.pi * (u / 0.35))
            _, z = grille_bounds_at_x(ax)
        else:
            v = (u - 0.35) / 0.65
            ax = 0.212 * (1.0 - v ** 1.25)
            z_bot, z_top = grille_bounds_at_x(ax)
            z = z_top * ((1.0 - v) ** 1.6) + z_bot * (1.0 - (1.0 - v) ** 1.6)
        outline_pts.append(Vector((ax, grille_y_at(ax, z), z)))

    # Odbicie lewej połówki
    full_loop = outline_pts + [Vector((-p.x, p.y, p.z)) for p in reversed(outline_pts[1:-1])]

    cu = bpy.data.curves.new("ZType_Grille_Surround_Curve", 'CURVE')
    cu.dimensions = '3D'
    cu.bevel_depth = 0.022
    cu.bevel_resolution = 6
    spline = cu.splines.new('POLY')
    spline.points.add(len(full_loop) - 1)
    for idx, pt in enumerate(full_loop):
        spline.points[idx].co = (pt.x, pt.y, pt.z, 1.0)
    spline.use_cyclic_u = True

    frame_obj = bpy.data.objects.new("ZType_Waterfall_Grille_Frame", cu)
    frame_obj.data.materials.append(mats["chrome"])
    cols["02_Chrome_And_Trim"].objects.link(frame_obj)

    # 2. Centralne żebro + 20 pionowych chromowanych szczebli waterfall
    bm_bars = bmesh.new()
    x_positions = [0.0]
    for k in range(1, 11):
        xk = k * 0.019
        x_positions.extend([xk, -xk])

    for xp in x_positions:
        ax = abs(xp)
        z0, z1 = grille_bounds_at_x(ax)
        if z1 - z0 < 0.06:
            continue
        hw = 0.007 if ax < 1e-4 else 0.0032
        hd = 0.014 if ax < 1e-4 else 0.010
        segs_z = 10
        ring_list = []
        for sz in range(segs_z + 1):
            zc = z0 + (z1 - z0) * (sz / segs_z)
            yc = grille_y_at(ax, zc)
            r_verts = [
                bm_bars.verts.new((xp - hw, yc + hd, zc)),
                bm_bars.verts.new((xp + hw, yc + hd, zc)),
                bm_bars.verts.new((xp + hw, yc - hd, zc)),
                bm_bars.verts.new((xp - hw, yc - hd, zc)),
            ]
            ring_list.append(r_verts)
        for sz in range(segs_z):
            a, b = ring_list[sz], ring_list[sz + 1]
            for i in range(4):
                j = (i + 1) % 4
                bm_bars.faces.new((a[i], a[j], b[j], b[i]))

    new_mesh_obj(
        "ZType_Waterfall_Grille_Bars", bm_bars, cols["02_Chrome_And_Trim"],
        mat=mats["chrome"], smooth=True
    )

    # 3. Ciemna maskownica chłodnicy za szczeblami grilla
    bm_back = bmesh.new()
    back_verts = [bm_back.verts.new((p.x * 0.96, p.y - 0.022, p.z)) for p in full_loop]
    c_back = sum((v.co for v in back_verts), Vector()) / len(back_verts)
    vc = bm_back.verts.new(c_back)
    for i in range(len(back_verts)):
        j = (i + 1) % len(back_verts)
        bm_back.faces.new((vc, back_verts[i], back_verts[j]))
    new_mesh_obj(
        "ZType_Radiator_Backing", bm_back, cols["01_Bodywork"],
        mat=mats["dark_matte"], smooth=False
    )

    # 4. Złoty skrzydlaty znaczek na szczycie grilla + chromowana figurka maski
    bm_badge = bmesh.new()
    badge_pts = [
        (0.0, 2.452, 0.915), (0.065, 2.422, 0.940), (0.0, 2.450, 0.945), (-0.065, 2.422, 0.940)
    ]
    bv_f = [bm_badge.verts.new(p) for p in badge_pts]
    bv_b = [bm_badge.verts.new((p[0], p[1] - 0.015, p[2])) for p in badge_pts]
    bm_badge.faces.new(bv_f)
    bm_badge.faces.new(bv_b[::-1])
    for i in range(4):
        j = (i + 1) % 4
        bm_badge.faces.new((bv_f[i], bv_f[j], bv_b[j], bv_b[i]))
    new_mesh_obj(
        "ZType_Grille_Gold_Badge", bm_badge, cols["02_Chrome_And_Trim"],
        mat=mats["brass"], smooth=False
    )

    # Chromowana figurka Art Deco na szczycie nosa
    orn_pts = [(2.42, 0.965), (2.45, 0.995), (2.30, 1.005), (2.26, 0.975)]
    extrude_2d_prism(
        "ZType_Hood_Ornament", orn_pts, 'X',
        -0.008, 0.008, cols["02_Chrome_And_Trim"], mat=mats["chrome"]
    )


def build_bumper_blade(name, path_xy, z_mid, height, depth, col, mat):
    """Buduje wyprofilowane chromowane pióro zderzaka wzdłuż ścieżki (x, y)."""
    rings = []
    hh = 0.5 * height
    n = len(path_xy)
    for i, (px, py) in enumerate(path_xy):
        if i == 0:
            t = (Vector(path_xy[1]) - Vector(path_xy[0])).normalized()
        elif i == n - 1:
            t = (Vector(path_xy[-1]) - Vector(path_xy[-2])).normalized()
        else:
            t = (Vector(path_xy[i + 1]) - Vector(path_xy[i - 1])).normalized()
        nrm = Vector((t.y, -t.x))
        if nrm.y < 0 and py > 0:
            nrm = -nrm
        elif nrm.y > 0 and py < 0:
            nrm = -nrm

        scale = 0.65 if (i == 0 or i == n - 1) else 1.0
        p_out = Vector((px, py)) + nrm * (depth * scale)
        p_in = Vector((px, py))
        ring = [
            Vector((p_in.x,  p_in.y,  z_mid - hh * scale)),
            Vector((p_out.x, p_out.y, z_mid - 0.75 * hh * scale)),
            Vector((p_out.x + nrm.x * 0.008, p_out.y + nrm.y * 0.008, z_mid)),
            Vector((p_out.x, p_out.y, z_mid + 0.75 * hh * scale)),
            Vector((p_in.x,  p_in.y,  z_mid + hh * scale)),
            Vector((p_in.x - nrm.x * 0.008, p_in.y - nrm.y * 0.008, z_mid)),
        ]
        rings.append(ring)

    return loft_closed_rings(name, rings, col, mat=mat, subsurf=2, cap_ends=True)


def create_bumpers_lights_and_exhaust(cols, mats):
    # 1. Dzielony przedni chromowany zderzak (L i P, odsłaniający szpic V-grilla)
    for side, tag in ((1, "R"), (-1, "L")):
        f_path = [
            (side * 0.16, 2.38),
            (side * 0.34, 2.39),
            (side * 0.60, 2.38),
            (side * 0.81, 2.34),
            (side * 0.89, 2.24),
        ]
        if side < 0:
            f_path = f_path[::-1]
        build_bumper_blade(
            f"ZType_Front_Split_Bumper_{tag}", f_path, z_mid=0.33,
            height=0.082, depth=0.042, col=cols["02_Chrome_And_Trim"], mat=mats["chrome"]
        )

        # Wsporniki montażowe zderzaka przedniego
        br_pts = [(side * 0.46, 2.15), (side * 0.50, 2.15),
                  (side * 0.50, 2.38), (side * 0.46, 2.38)]
        if side < 0:
            br_pts = br_pts[::-1]
        extrude_2d_prism(
            f"ZType_Front_Bumper_Bracket_{tag}", br_pts, 'Z',
            0.315, 0.345, cols["01_Bodywork"], mat=mats["dark_matte"]
        )

    # 2. Pełny tylny chromowany zderzak z pionowymi kłami (Overriders)
    r_path = [
        (-0.88, -2.20), (-0.78, -2.35), (-0.45, -2.43), (0.0, -2.45),
        ( 0.45, -2.43), ( 0.78, -2.35), ( 0.88, -2.20)
    ]
    build_bumper_blade(
        "ZType_Rear_Bumper", r_path, z_mid=0.33,
        height=0.086, depth=0.045, col=cols["02_Chrome_And_Trim"], mat=mats["chrome"]
    )

    for side, tag in ((1, "R"), (-1, "L")):
        guard_rings = []
        for zg, sy in ((0.25, 0.025), (0.29, 0.042), (0.38, 0.042), (0.43, 0.024)):
            gx = side * 0.40
            gy = -2.435
            guard_rings.append([
                Vector((gx - 0.022, gy,      zg)),
                Vector((gx + 0.022, gy,      zg)),
                Vector((gx + 0.018, gy - sy, zg)),
                Vector((gx - 0.018, gy - sy, zg)),
            ])
        loft_closed_rings(
            f"ZType_Rear_Bumper_Guard_{tag}", guard_rings,
            cols["02_Chrome_And_Trim"], mat=mats["chrome"], subsurf=2
        )

        # Podwójne chromowane końcówki wydechu pod tylnym zderzakiem
        ex_prof = [
            (0.0, 0.024), (-0.26, 0.024), (-0.26, 0.020), (-0.02, 0.020), (-0.02, 0.0)
        ]
        revolve_profile_local(
            f"ZType_Exhaust_Tip_{tag}", ex_prof,
            origin=(side * 0.47, -2.18, 0.235), rot_euler=(0.05, 0.0, 0.0),
            segments=32, col=cols["02_Chrome_And_Trim"], mat=mats["chrome"]
        )

    # 3. Reflektory przednie w obudowach pociskowych (Bullet Headlights)
    pod_prof = [
        (-0.32, 0.000), (-0.28, 0.042), (-0.18, 0.088),
        (-0.06, 0.112), ( 0.00, 0.114), ( 0.00, 0.098)
    ]
    bezel_prof = [
        (-0.015, 0.114), (0.012, 0.116), (0.024, 0.106),
        ( 0.020, 0.096), (-0.010, 0.098)
    ]
    lens_prof = [
        (0.005, 0.098), (0.022, 0.082), (0.034, 0.048), (0.038, 0.000)
    ]

    for side, tag in ((1, "R"), (-1, "L")):
        hl_pos = (side * 0.43, 2.08, 0.77)
        revolve_profile_local(
            f"ZType_Headlight_Pod_{tag}", pod_prof, hl_pos, (0.0, 0.0, 0.0),
            36, cols["01_Bodywork"], mats["paint"]
        )
        revolve_profile_local(
            f"ZType_Headlight_Bezel_{tag}", bezel_prof, hl_pos, (0.0, 0.0, 0.0),
            36, cols["02_Chrome_And_Trim"], mats["chrome"]
        )
        revolve_profile_local(
            f"ZType_Headlight_Lens_{tag}", lens_prof, hl_pos, (0.0, 0.0, 0.0),
            36, cols["03_Glass_And_Lights"], mats["headlight_lens"]
        )

        # Cokół łączący reflektor z doliną błotnika
        ped_pts = [(side * 0.40, 1.96), (side * 0.46, 1.96),
                   (side * 0.46, 2.05), (side * 0.40, 2.05)]
        if side < 0:
            ped_pts = ped_pts[::-1]
        extrude_2d_prism(
            f"ZType_Headlight_Pedestal_{tag}", ped_pts, 'Z',
            0.62, 0.75, cols["01_Bodywork"], mat=mats["paint"]
        )

    # 4. Tylne lampy łezkowe (Teardrop Ruby Taillights) na tylnych błotnikach
    tl_pod = [(0.14, 0.000), (0.08, 0.030), (0.00, 0.038), (0.00, 0.030)]
    tl_bez = [(0.005, 0.038), (-0.010, 0.039), (-0.014, 0.031), (0.00, 0.030)]
    tl_lns = [(-0.006, 0.031), (-0.022, 0.022), (-0.030, 0.000)]

    for side, tag in ((1, "R"), (-1, "L")):
        tl_pos = (side * 0.71, -2.11, 0.52)
        tl_rot = (-0.28, 0.0, -side * 0.10)
        revolve_profile_local(
            f"ZType_Taillight_Pod_{tag}", tl_pod, tl_pos, tl_rot,
            28, cols["01_Bodywork"], mats["paint"]
        )
        revolve_profile_local(
            f"ZType_Taillight_Bezel_{tag}", tl_bez, tl_pos, tl_rot,
            28, cols["02_Chrome_And_Trim"], mats["chrome"]
        )
        revolve_profile_local(
            f"ZType_Taillight_Ruby_Lens_{tag}", tl_lns, tl_pos, tl_rot,
            28, cols["03_Glass_And_Lights"], mats["taillight_red"]
        )


# ==============================================================================
# 8. KOŁA Z LAT 40. ORAZ WNĘTRZE KABINY (KIEROWNICA, DESKA, FOTELE)
# ==============================================================================

def create_vintage_wheels(cols, mats):
    # Profil opony (dx, promień)
    tire_prof = [
        (-0.085, 0.205), (-0.104, 0.255), (-0.106, 0.315),
        (-0.088, 0.348), (-0.050, 0.355), ( 0.000, 0.356),
        ( 0.050, 0.355), ( 0.088, 0.348), ( 0.106, 0.315),
        ( 0.104, 0.255), ( 0.085, 0.205), (-0.085, 0.205),
    ]
    # Profil lakierowanej stalowej felgi
    rim_prof = [
        (-0.075, 0.208), (0.082, 0.208), (0.088, 0.195),
        ( 0.074, 0.175), (0.078, 0.145), (-0.075, 0.145), (-0.075, 0.208),
    ]
    # Zewnętrzny chromowany pierścień (Beauty Ring)
    ring_prof = [
        (0.082, 0.206), (0.093, 0.202), (0.092, 0.186),
        (0.078, 0.184), (0.082, 0.206),
    ]
    # Wypukły chromowany kołpak Art Deco (Domed Hubcap)
    cap_prof = [
        (0.076, 0.146), (0.094, 0.138), (0.098, 0.115),
        (0.108, 0.105), (0.116, 0.065), (0.120, 0.000),
        (0.076, 0.000), (0.076, 0.146),
    ]

    wheel_positions = [
        ("FL", (-0.76,  1.48, 0.355), -1),
        ("FR", ( 0.76,  1.48, 0.355),  1),
        ("RL", (-0.76, -1.42, 0.355), -1),
        ("RR", ( 0.76, -1.42, 0.355),  1),
    ]

    for code, pos, side in wheel_positions:
        revolve_profile_x(f"ZType_Tire_{code}", tire_prof, pos, side, 56, cols["04_Wheels"], mats["rubber"])
        revolve_profile_x(f"ZType_Steel_Rim_{code}", rim_prof, pos, side, 48, cols["04_Wheels"], mats["paint"])
        revolve_profile_x(f"ZType_Beauty_Ring_{code}", ring_prof, pos, side, 48, cols["04_Wheels"], mats["chrome"])
        revolve_profile_x(f"ZType_Chrome_Hubcap_{code}", cap_prof, pos, side, 48, cols["04_Wheels"], mats["chrome"])


def create_cabin_interior(cols, mats):
    col = cols["05_Interior_And_Decal"]

    # 1. Podłoga podwozia / dywan kabiny (zamyka spód między osiami)
    floor_pts = [
        (-0.48, -1.65), (0.48, -1.65), (0.54, -0.45),
        ( 0.50,  0.60), (0.24,  2.10), (-0.24, 2.10),
        (-0.50,  0.60), (-0.54, -0.45)
    ]
    extrude_2d_prism("ZType_Chassis_Undertray", floor_pts, 'Z', 0.22, 0.37, col, mat=mats["dark_matte"])

    # 2. Deska rozdzielcza (Dashboard) z 3 chromowanymi zegarami
    dash_pts = [(0.24, 0.74), (0.52, 0.74), (0.52, 1.03), (0.28, 1.02), (0.22, 0.90)]
    dash = extrude_2d_prism("ZType_Dashboard", dash_pts, 'X', -0.52, 0.52, col, mat=mats["wood"])
    add_subsurf(dash, 1, 2)

    gauge_prof = [(0.0, 0.042), (-0.018, 0.044), (-0.020, 0.036), (0.0, 0.036)]
    for idx, gx in enumerate((-0.36, -0.26, -0.16)):
        revolve_profile_local(
            f"ZType_Dash_Gauge_{idx+1}", gauge_prof, (gx, 0.24, 0.94),
            (0.0, 0.0, 0.0), 24, col, mats["chrome"]
        )

    # 3. Trójramienna kierownica (drewniany wieniec + chromowana kolumna i ramiona)
    sw_center = Vector((-0.26, 0.08, 0.95))
    sw_rot = Euler((-0.45, 0.0, 0.0), 'XYZ')

    # Kolumna kierownicy i chromowana piasta
    col_prof = [(0.24, 0.024), (0.0, 0.032), (-0.03, 0.038), (-0.04, 0.000)]
    revolve_profile_local(
        "ZType_Steering_Column", col_prof, sw_center, (-0.45, 0.0, 0.0),
        24, col, mats["chrome"]
    )

    # Drewniany wieniec kierownicy (torus na krzywej)
    cu = bpy.data.curves.new("ZType_Steering_Rim_Curve", 'CURVE')
    cu.dimensions = '3D'
    cu.bevel_depth = 0.014
    cu.bevel_resolution = 5
    sp = cu.splines.new('POLY')
    segs = 36
    sp.points.add(segs - 1)
    rmat = Matrix.Translation(sw_center) @ sw_rot.to_matrix().to_4x4()
    for s in range(segs):
        a = 2.0 * math.pi * s / segs
        p = rmat @ Vector((0.185 * math.cos(a), 0.0, 0.185 * math.sin(a)))
        sp.points[s].co = (p.x, p.y, p.z, 1.0)
    sp.use_cyclic_u = True
    rim_obj = bpy.data.objects.new("ZType_Steering_Wheel_Rim", cu)
    rim_obj.data.materials.append(mats["wood"])
    col.objects.link(rim_obj)

    # 3 chromowane ramiona kierownicy
    cu_sp = bpy.data.curves.new("ZType_Steering_Spokes_Curve", 'CURVE')
    cu_sp.dimensions = '3D'
    cu_sp.bevel_depth = 0.006
    cu_sp.bevel_resolution = 3
    for ang_deg in (-30, 90, 210):
        ar = math.radians(ang_deg)
        s_line = cu_sp.splines.new('POLY')
        s_line.points.add(1)
        p0 = rmat @ Vector((0.02 * math.cos(ar), 0.0, 0.02 * math.sin(ar)))
        p1 = rmat @ Vector((0.18 * math.cos(ar), 0.0, 0.18 * math.sin(ar)))
        s_line.points[0].co = (p0.x, p0.y, p0.z, 1.0)
        s_line.points[1].co = (p1.x, p1.y, p1.z, 1.0)
    spokes_obj = bpy.data.objects.new("ZType_Steering_Spokes", cu_sp)
    spokes_obj.data.materials.append(mats["chrome"])
    col.objects.link(spokes_obj)

    # 4. Fotele przednie oraz tylna kanapa
    seat_side_2d = [
        (-0.52, 0.37), (-0.06, 0.37), (-0.05, 0.56), (-0.36, 0.55),
        (-0.46, 0.96), (-0.57, 0.95), (-0.55, 0.52)
    ]
    for side, tag in ((1, "R"), (-1, "L")):
        sx0, sx1 = sorted((side * 0.05, side * 0.48))
        st = extrude_2d_prism(f"ZType_Front_Seat_{tag}", seat_side_2d, 'X', sx0, sx1, col, mat=mats["leather"])
        add_subsurf(st, 2, 2)

    rear_seat_2d = [
        (-1.38, 0.37), (-0.88, 0.37), (-0.88, 0.55), (-1.18, 0.54),
        (-1.32, 0.92), (-1.42, 0.90)
    ]
    rst = extrude_2d_prism("ZType_Rear_Bench_Seat", rear_seat_2d, 'X', -0.45, 0.45, col, mat=mats["leather"])
    add_subsurf(rst, 2, 2)


# ==============================================================================
# 9. OŚWIETLENIE STUDYJNE I KAMERA (WIDOK 3/4 HERO)
# ==============================================================================

def setup_studio_lighting_and_camera(cols):
    col = cols["06_Studio_And_Helpers"]
    scene = bpy.context.scene

    # Neutralne jasnoszare tło studyjne
    if scene.world is None:
        scene.world = bpy.data.worlds.new("ZType_Studio_World")
    scene.world.use_nodes = True
    bg = scene.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.62, 0.63, 0.64, 1.0)
        bg.inputs[1].default_value = 0.85

    def add_area_light(name, loc, rot_deg, size_x, size_y, energy):
        ld = bpy.data.lights.new(name=name, type='AREA')
        ld.shape = 'RECTANGLE'
        ld.size = size_x
        ld.size_y = size_y
        ld.energy = energy
        lo = bpy.data.objects.new(name, ld)
        lo.location = loc
        lo.rotation_euler = tuple(math.radians(a) for a in rot_deg)
        col.objects.link(lo)
        return lo

    # Górny długi softbox podkreślający przetłoczenia błotników i maski
    add_area_light("Studio_Top_Softbox", (0.0, 0.1, 4.4), (0, 0, 0), 3.2, 6.8, 900.0)
    add_area_light("Studio_Key_FrontLeft", (-3.8, 3.6, 2.2), (58, 0, -44), 2.8, 2.2, 550.0)
    add_area_light("Studio_Rim_RearRight", (3.6, -3.5, 2.4), (55, 0, 135), 3.0, 2.0, 500.0)

    # Kamera ustawiona w ujęciu 3/4 z przodu (zbliżona do Renderu #1)
    cam_data = bpy.data.cameras.new("ZType_Hero_Camera")
    cam_data.lens = 65.0
    cam_obj = bpy.data.objects.new("ZType_Hero_Camera", cam_data)
    cam_obj.location = (-4.55, 5.25, 2.85)
    direction = Vector((0.0, 0.10, 0.72)) - cam_obj.location
    cam_obj.rotation_euler = direction.to_track_quat('-Z', 'Y').to_euler()
    col.objects.link(cam_obj)
    scene.camera = cam_obj


# ==============================================================================
# URUCHOMIENIE GENERATORA
# ==============================================================================

def build_gta2_ztype():
    cols = setup_scene_and_collections()
    mats = create_materials()

    main_body, body_ref = create_main_body_and_ref(cols, mats)
    create_pontoon_fenders_and_boards(cols, mats)
    create_windows_and_shutlines(main_body, body_ref, cols, mats)
    create_roof_z_decal_and_trim(body_ref, cols, mats)
    create_waterfall_grille(cols, mats)
    create_bumpers_lights_and_exhaust(cols, mats)
    create_vintage_wheels(cols, mats)
    create_cabin_interior(cols, mats)
    setup_studio_lighting_and_camera(cols)

    bpy.context.view_layer.update()
    print("GTA 2 Zaibatsu Z-Type (1:1) wygenerowany pomyślnie.")


if __name__ == "__main__":
    build_gta2_ztype()
