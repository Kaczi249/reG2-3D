import bpy
import bmesh
import math
from mathutils import Vector, Matrix

# ==============================================================================
# KONFIGURACJA SKRYPTU
# ==============================================================================
CLEAR_EXISTING_SCENE = True      # Czyści domyślną scenę przed budową modelu
CREATE_STUDIO_SETUP = True       # Dodaje podłogę studyjną, światła 3-punktowe i 5 kamer


# ==============================================================================
# NARZĘDZIA POMOCNICZE API (KOMPATYBILNOŚĆ BLENDER 3.6 / 4.0 / 4.2 / 4.3+)
# ==============================================================================
def set_socket(node, names, value):
    """Bezpiecznie ustawia wartość wejścia węzła niezależnie od wersji Blendera."""
    if isinstance(names, str):
        names = [names]
    for name in names:
        if name in node.inputs:
            node.inputs[name].default_value = value
            return True
    return False


def clear_scene():
    """Usuwa obiekty i osierocone bloki danych z poprzednich uruchomień."""
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    for col in list(bpy.data.collections):
        bpy.data.collections.remove(col)
    for mesh in list(bpy.data.meshes):
        if mesh.users == 0:
            bpy.data.meshes.remove(mesh)
    for mat in list(bpy.data.materials):
        if mat.users == 0:
            bpy.data.materials.remove(mat)
    for curve in list(bpy.data.curves):
        if curve.users == 0:
            bpy.data.curves.remove(curve)


def ensure_collection(name, parent=None):
    col = bpy.data.collections.new(name)
    if parent is None:
        bpy.context.scene.collection.children.link(col)
    else:
        parent.children.link(col)
    return col


def finalize_bmesh_object(name, bm, collection, materials, bevel_width=0.0, bevel_segs=2):
    """Konwertuje BMesh na obiekt Blendera z materiałami i modyfikatorem Bevel."""
    bm.normal_update()
    mesh = bpy.data.meshes.new(name + "_Mesh")
    bm.to_mesh(mesh)
    bm.free()

    for mat in materials:
        mesh.materials.append(mat)

    obj = bpy.data.objects.new(name, mesh)
    collection.objects.link(obj)

    if bevel_width > 0.0:
        bev = obj.modifiers.new(name="ArmorBevel", type='BEVEL')
        bev.width = bevel_width
        bev.segments = bevel_segs
        bev.limit_method = 'ANGLE'
        bev.angle_limit = math.radians(34.0)
        bev.use_clamp_overlap = True

    return obj


# ==============================================================================
# PROCEDURALNA BIBLIOTEKA MATERIAŁÓW PBR
# ==============================================================================
def build_materials():
    mats = {}

    # 1. Pancerny Stalowy Granat (G$ Steel Blue z proceduralnym ziarnem i AO)
    mat_blue = bpy.data.materials.new("G$_Armor_Blue")
    mat_blue.use_nodes = True
    nt = mat_blue.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    tex_coord = nt.nodes.new("ShaderNodeTexCoord")
    noise_macro = nt.nodes.new("ShaderNodeTexNoise")
    noise_micro = nt.nodes.new("ShaderNodeTexNoise")
    ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
    ramp_col = nt.nodes.new("ShaderNodeValToRGB")
    ramp_rough = nt.nodes.new("ShaderNodeValToRGB")
    math_mul = nt.nodes.new("ShaderNodeMath")
    bump = nt.nodes.new("ShaderNodeBump")

    ao.samples = 8
    ao.inputs["Distance"].default_value = 0.35

    noise_macro.inputs["Scale"].default_value = 4.5
    noise_macro.inputs["Detail"].default_value = 8.0
    noise_macro.inputs["Roughness"].default_value = 0.65

    noise_micro.inputs["Scale"].default_value = 140.0
    noise_micro.inputs["Detail"].default_value = 6.0

    math_mul.operation = 'MULTIPLY'

    # Głęboki industrialny granat stali pancernej (Linear RGB)
    ramp_col.color_ramp.elements[0].position = 0.18
    ramp_col.color_ramp.elements[0].color = (0.018, 0.044, 0.088, 1.0)
    ramp_col.color_ramp.elements[1].position = 0.85
    ramp_col.color_ramp.elements[1].color = (0.048, 0.115, 0.215, 1.0)

    ramp_rough.color_ramp.elements[0].position = 0.2
    ramp_rough.color_ramp.elements[0].color = (0.34, 0.34, 0.34, 1.0)
    ramp_rough.color_ramp.elements[1].position = 0.8
    ramp_rough.color_ramp.elements[1].color = (0.56, 0.56, 0.56, 1.0)

    bump.inputs["Strength"].default_value = 0.035

    set_socket(bsdf, "Metallic", 0.38)
    set_socket(bsdf, ["Coat Weight", "Clearcoat"], 0.12)
    set_socket(bsdf, ["Coat Roughness", "Clearcoat Roughness"], 0.35)

    nt.links.new(tex_coord.outputs["Object"], noise_macro.inputs["Vector"])
    nt.links.new(tex_coord.outputs["Object"], noise_micro.inputs["Vector"])
    nt.links.new(ao.outputs["AO"], math_mul.inputs[0])
    nt.links.new(noise_macro.outputs["Fac"], math_mul.inputs[1])
    nt.links.new(math_mul.outputs["Value"], ramp_col.inputs["Fac"])
    nt.links.new(noise_macro.outputs["Fac"], ramp_rough.inputs["Fac"])
    nt.links.new(noise_micro.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(ramp_col.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(ramp_rough.outputs["Color"], bsdf.inputs["Roughness"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    mats["blue"] = mat_blue

    # 2. Szczotkowane Srebro Dachu i Włazów Skarbca
    mat_silver = bpy.data.materials.new("G$_Vault_Silver")
    mat_silver.use_nodes = True
    nt = mat_silver.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    tex_coord = nt.nodes.new("ShaderNodeTexCoord")
    mapping = nt.nodes.new("ShaderNodeMapping")
    noise = nt.nodes.new("ShaderNodeTexNoise")
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    bump = nt.nodes.new("ShaderNodeBump")

    mapping.inputs["Scale"].default_value = (12.0, 2.5, 12.0)
    noise.inputs["Scale"].default_value = 18.0
    noise.inputs["Detail"].default_value = 10.0
    ramp.color_ramp.elements[0].color = (0.28, 0.31, 0.35, 1.0)
    ramp.color_ramp.elements[1].color = (0.48, 0.51, 0.55, 1.0)
    bump.inputs["Strength"].default_value = 0.025

    set_socket(bsdf, "Metallic", 0.82)
    set_socket(bsdf, "Roughness", 0.36)
    nt.links.new(tex_coord.outputs["Object"], mapping.inputs["Vector"])
    nt.links.new(mapping.outputs["Vector"], noise.inputs["Vector"])
    nt.links.new(noise.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    mats["silver"] = mat_silver

    # 3. Przemysłowy Chrom / Stal Nierdzewna (Bullbar, wydechy, baki, koło sejfu)
    mat_chrome = bpy.data.materials.new("G$_Industrial_Chrome")
    mat_chrome.use_nodes = True
    nt = mat_chrome.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    noise = nt.nodes.new("ShaderNodeTexNoise")
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    noise.inputs["Scale"].default_value = 25.0
    ramp.color_ramp.elements[0].color = (0.14, 0.14, 0.14, 1.0)
    ramp.color_ramp.elements[1].color = (0.28, 0.28, 0.28, 1.0)
    set_socket(bsdf, "Base Color", (0.62, 0.65, 0.68, 1.0))
    set_socket(bsdf, "Metallic", 0.96)
    nt.links.new(noise.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bsdf.inputs["Roughness"])
    mats["chrome"] = mat_chrome

    # 4. Ciemna Stal Konstrukcyjna / Żeliwo (Rama, felgi, kraty okienne, zawiasy)
    mat_iron = bpy.data.materials.new("G$_Dark_Steel")
    mat_iron.use_nodes = True
    bsdf = mat_iron.node_tree.nodes["Principled BSDF"]
    set_socket(bsdf, "Base Color", (0.048, 0.052, 0.058, 1.0))
    set_socket(bsdf, "Metallic", 0.78)
    set_socket(bsdf, "Roughness", 0.46)
    mats["iron"] = mat_iron

    # 5. Guma Opon Ciężarowych z mikro-bumpem
    mat_rubber = bpy.data.materials.new("G$_Tire_Rubber")
    mat_rubber.use_nodes = True
    nt = mat_rubber.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    noise = nt.nodes.new("ShaderNodeTexNoise")
    bump = nt.nodes.new("ShaderNodeBump")
    noise.inputs["Scale"].default_value = 220.0
    bump.inputs["Strength"].default_value = 0.05
    set_socket(bsdf, "Base Color", (0.016, 0.016, 0.018, 1.0))
    set_socket(bsdf, "Metallic", 0.0)
    set_socket(bsdf, "Roughness", 0.80)
    nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    mats["rubber"] = mat_rubber

    # 6. Pancerne Przyciemniane Szkło
    mat_glass = bpy.data.materials.new("G$_Ballistic_Glass")
    mat_glass.use_nodes = True
    bsdf = mat_glass.node_tree.nodes["Principled BSDF"]
    set_socket(bsdf, "Base Color", (0.008, 0.016, 0.024, 1.0))
    set_socket(bsdf, "Metallic", 0.15)
    set_socket(bsdf, "Roughness", 0.04)
    set_socket(bsdf, ["Specular IOR Level", "Specular"], 0.85)
    mats["glass"] = mat_glass

    # 7. Lustro Wsteczne
    mat_mirror = bpy.data.materials.new("G$_Mirror_Surface")
    mat_mirror.use_nodes = True
    bsdf = mat_mirror.node_tree.nodes["Principled BSDF"]
    set_socket(bsdf, "Base Color", (0.85, 0.88, 0.90, 1.0))
    set_socket(bsdf, "Metallic", 1.0)
    set_socket(bsdf, "Roughness", 0.02)
    mats["mirror"] = mat_mirror

    # 8. Białosrebrna Farba Typografii (G$ BANK VAN)
    mat_text = bpy.data.materials.new("G$_Decal_White")
    mat_text.use_nodes = True
    bsdf = mat_text.node_tree.nodes["Principled BSDF"]
    set_socket(bsdf, "Base Color", (0.68, 0.71, 0.74, 1.0))
    set_socket(bsdf, "Metallic", 0.15)
    set_socket(bsdf, "Roughness", 0.38)
    mats["text"] = mat_text

    # 9. Mosiężno-Srebrny Emblemat Dolara ($)
    mat_dollar = bpy.data.materials.new("G$_Decal_Dollar")
    mat_dollar.use_nodes = True
    bsdf = mat_dollar.node_tree.nodes["Principled BSDF"]
    set_socket(bsdf, "Base Color", (0.45, 0.44, 0.36, 1.0))
    set_socket(bsdf, "Metallic", 0.75)
    set_socket(bsdf, "Roughness", 0.32)
    mats["dollar"] = mat_dollar

    # 10. Światła Emisyjne (Reflektory, Obrysówki Amber, Tylne Czerwone)
    def make_emissive(name, base_col, emit_col, strength):
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        b = m.node_tree.nodes["Principled BSDF"]
        set_socket(b, "Base Color", base_col)
        set_socket(b, "Roughness", 0.12)
        set_socket(b, ["Emission Color", "Emission"], emit_col)
        set_socket(b, "Emission Strength", strength)
        return m

    mats["light_white"] = make_emissive(
        "G$_Headlight_White", (0.9, 0.92, 0.95, 1.0), (1.0, 0.96, 0.88, 1.0), 6.0
    )
    mats["light_amber"] = make_emissive(
        "G$_Marker_Amber", (0.85, 0.32, 0.02, 1.0), (1.0, 0.38, 0.02, 1.0), 4.5
    )
    mats["light_red"] = make_emissive(
        "G$_Taillight_Red", (0.65, 0.02, 0.02, 1.0), (0.95, 0.03, 0.02, 1.0), 4.0
    )

    return mats


# ==============================================================================
# NISKOPOZIOMOWE PRYMITYWY GEOMETRYCZNE BMESH (100% WATERTIGHT MANIFOLD)
# ==============================================================================
def add_box(bm, center, size, mat_idx=0, smooth=False):
    """Dodaje zamknięty prostopadłościan ze zweryfikowanymi normalnymi zewnętrznymi."""
    cx, cy, cz = center
    hx, hy, hz = size[0] * 0.5, size[1] * 0.5, size[2] * 0.5

    coords = [
        (cx - hx, cy - hy, cz - hz),
        (cx + hx, cy - hy, cz - hz),
        (cx + hx, cy + hy, cz - hz),
        (cx - hx, cy + hy, cz - hz),
        (cx - hx, cy - hy, cz + hz),
        (cx + hx, cy - hy, cz + hz),
        (cx + hx, cy + hy, cz + hz),
        (cx - hx, cy + hy, cz + hz),
    ]
    v = [bm.verts.new(c) for c in coords]
    quads = [
        (v[0], v[3], v[2], v[1]),  # -Z
        (v[4], v[5], v[6], v[7]),  # +Z
        (v[0], v[1], v[5], v[4]),  # -Y
        (v[2], v[3], v[7], v[6]),  # +Y
        (v[1], v[2], v[6], v[5]),  # +X
        (v[3], v[0], v[4], v[7]),  # -X
    ]
    faces = []
    for q in quads:
        f = bm.faces.new(q)
        f.material_index = mat_idx
        f.smooth = smooth
        faces.append(f)
    return faces


def add_frustum(bm, p1, p2, r1, r2=None, segs=20, mat_idx=0, cap_ends=True, smooth_side=True):
    """Dodaje walec lub stożek ścięty wzdłuż dowolnego odcinka 3D p1 -> p2."""
    v1 = Vector(p1)
    v2 = Vector(p2)
    diff = v2 - v1
    if diff.length < 1e-6:
        return []
    if r2 is None:
        r2 = r1

    axis = diff.normalized()
    ref = Vector((0.0, 0.0, 1.0)) if abs(axis.z) < 0.9 else Vector((1.0, 0.0, 0.0))
    u = axis.cross(ref).normalized()
    v = axis.cross(u).normalized()  # (u, v, axis) tworzy układ prawoskrętny

    ring1, ring2 = [], []
    for i in range(segs):
        ang = 2.0 * math.pi * i / segs
        d = math.cos(ang) * u + math.sin(ang) * v
        ring1.append(bm.verts.new(v1 + r1 * d))
        ring2.append(bm.verts.new(v2 + r2 * d))

    faces = []
    for i in range(segs):
        j = (i + 1) % segs
        if r1 > 1e-6 and r2 > 1e-6:
            f = bm.faces.new((ring1[i], ring1[j], ring2[j], ring2[i]))
            f.material_index = mat_idx
            f.smooth = smooth_side
            faces.append(f)

    if cap_ends:
        if r1 > 1e-6:
            f_bot = bm.faces.new(list(reversed(ring1)))
            f_bot.material_index = mat_idx
            f_bot.smooth = False
            faces.append(f_bot)
        if r2 > 1e-6:
            f_top = bm.faces.new(ring2)
            f_top.material_index = mat_idx
            f_top.smooth = False
            faces.append(f_top)
    return faces


def add_curved_pipe(bm, points, radius, segs=16, mat_idx=0, cap_ends=True):
    """Buduje gładką rurę prowadzoną przez listę punktów 3D (np. bullbar, wydechy, lusterka)."""
    n = len(points)
    if n < 2:
        return []
    pts = [Vector(p) for p in points]

    tangents = []
    for i in range(n):
        if i == 0:
            t = (pts[1] - pts[0]).normalized()
        elif i == n - 1:
            t = (pts[-1] - pts[-2]).normalized()
        else:
            d1 = (pts[i] - pts[i - 1]).normalized()
            d2 = (pts[i + 1] - pts[i]).normalized()
            t = (d1 + d2)
            t = t.normalized() if t.length > 1e-5 else d1
        tangents.append(t)

    # Transport równoległy układu odniesienia (zapobiega skręcaniu siatki na kolankach)
    t0 = tangents[0]
    ref = Vector((0.0, 0.0, 1.0)) if abs(t0.z) < 0.9 else Vector((1.0, 0.0, 0.0))
    u = t0.cross(ref).normalized()
    v = t0.cross(u).normalized()

    rings = []
    for i in range(n):
        ti = tangents[i]
        if i > 0:
            rot = tangents[i - 1].rotation_difference(ti)
            u = (rot @ u).normalized()
            v = ti.cross(u).normalized()
        ring = []
        for s in range(segs):
            ang = 2.0 * math.pi * s / segs
            d = math.cos(ang) * u + math.sin(ang) * v
            ring.append(bm.verts.new(pts[i] + radius * d))
        rings.append(ring)

    faces = []
    for i in range(n - 1):
        for s in range(segs):
            sn = (s + 1) % segs
            f = bm.faces.new((rings[i][s], rings[i][sn], rings[i + 1][sn], rings[i + 1][s]))
            f.material_index = mat_idx
            f.smooth = True
            faces.append(f)

    if cap_ends:
        fb = bm.faces.new(list(reversed(rings[0])))
        fb.material_index = mat_idx
        fb.smooth = False
        ft = bm.faces.new(rings[-1])
        ft.material_index = mat_idx
        ft.smooth = False
        faces.extend([fb, ft])
    return faces


def add_lofted_solid(bm, sections, mat_idx=0, smooth=False, cap_start=True, cap_end=True, cap_end_mat=None):
    """Łączy sekwencję przekrojów poprzecznych (pętli 3D) w zamkniętą bryłę."""
    rings = [[bm.verts.new(p) for p in sec] for sec in sections]
    m = len(rings[0])
    created = []

    for s in range(len(rings) - 1):
        for i in range(m):
            j = (i + 1) % m
            try:
                f = bm.faces.new((rings[s][i], rings[s][j], rings[s + 1][j], rings[s + 1][i]))
                f.material_index = mat_idx
                f.smooth = smooth
                created.append(f)
            except ValueError:
                pass

    if cap_start:
        f0 = bm.faces.new(list(reversed(rings[0])))
        f0.material_index = mat_idx
        f0.smooth = False
        created.append(f0)

    if cap_end:
        fe = bm.faces.new(rings[-1])
        fe.material_index = mat_idx if cap_end_mat is None else cap_end_mat
        fe.smooth = False
        created.append(fe)

    if cap_start and cap_end and created:
        bmesh.ops.recalc_face_normals(bm, faces=created)
    return created


def add_rivet(bm, pos, normal, radius=0.015, height=0.010, segs=8, mat_idx=0):
    """Dodaje kopułkowy nit pancerny zorientowany wzdłuż wektora normalnego."""
    p = Vector(pos)
    n = Vector(normal).normalized()
    ref = Vector((0.0, 0.0, 1.0)) if abs(n.z) < 0.9 else Vector((1.0, 0.0, 0.0))
    u = n.cross(ref).normalized()
    v = n.cross(u).normalized()

    base_ring = []
    mid_ring = []
    for i in range(segs):
        ang = 2.0 * math.pi * i / segs
        d = math.cos(ang) * u + math.sin(ang) * v
        base_ring.append(bm.verts.new(p - 0.003 * n + radius * d))
        mid_ring.append(bm.verts.new(p + height * 0.62 * n + radius * 0.68 * d))
    apex = bm.verts.new(p + height * n)

    for i in range(segs):
        j = (i + 1) % segs
        f1 = bm.faces.new((base_ring[i], base_ring[j], mid_ring[j], mid_ring[i]))
        f2 = bm.faces.new((mid_ring[i], mid_ring[j], apex))
        f1.material_index = mat_idx
        f2.material_index = mat_idx
        f1.smooth = True
        f2.smooth = True


# ==============================================================================
# 1. PODWOZIE, RAMA NOŚNA I UKŁAD NAPĘDOWY 6x4
# ==============================================================================
def build_chassis_and_drivetrain(col, mats):
    bm = bmesh.new()
    # Indeksy materiałów: 0 = iron, 1 = chrome
    # Podłużnice główne ramy (C-channel) od Y=-3.95 do Y=+3.90
    for sx in (-1.0, 1.0):
        add_box(bm, (sx * 0.43, -0.02, 0.78), (0.09, 7.82, 0.20), mat_idx=0)
        # Górna i dolna półka ceownika
        add_box(bm, (sx * 0.40, -0.02, 0.87), (0.14, 7.82, 0.03), mat_idx=0)
        add_box(bm, (sx * 0.40, -0.02, 0.69), (0.14, 7.82, 0.03), mat_idx=0)

    # Poprzeczki ramy
    for y_cross in (-3.75, -2.55, -1.50, -0.55, 0.60, 1.55, 2.15, 2.75, 3.65):
        add_box(bm, (0.0, y_cross, 0.78), (0.78, 0.11, 0.16), mat_idx=0)

    # Miska olejowa silnika i skrzynia biegów
    add_box(bm, (0.0, -3.05, 0.66), (0.58, 1.05, 0.34), mat_idx=0)
    add_frustum(bm, (0.0, -2.52, 0.68), (0.0, -1.85, 0.66), 0.22, 0.15, segs=16, mat_idx=0)

    # Przednia belka osi skrętnej + resory piórowe (Y = -3.15)
    add_box(bm, (0.0, -3.15, 0.50), (1.84, 0.10, 0.10), mat_idx=0)
    for sx in (-1.0, 1.0):
        add_box(bm, (sx * 0.46, -3.15, 0.58), (0.09, 1.15, 0.07), mat_idx=0)
        add_frustum(bm, (sx * 0.86, -3.15, 0.52), (sx * 1.08, -3.15, 0.52), 0.12, 0.10, segs=16, mat_idx=0)

    # Tylny wózek tandemowy (Oś 1: Y=+1.55, Oś 2: Y=+2.75) + dyferencjały
    for y_ax in (1.55, 2.75):
        add_frustum(bm, (-0.98, y_ax, 0.52), (0.98, y_ax, 0.52), 0.085, 0.085, segs=18, mat_idx=0)
        # Obudowa dyferencjału ("pumpkin")
        add_frustum(bm, (0.0, y_ax - 0.19, 0.52), (0.0, y_ax + 0.19, 0.52), 0.17, 0.21, segs=20, mat_idx=0)
        add_frustum(bm, (-0.16, y_ax, 0.52), (0.16, y_ax, 0.52), 0.22, 0.22, segs=20, mat_idx=0)

    # Resory i drążki reakcyjne wózka tandemowego
    for sx in (-1.0, 1.0):
        add_box(bm, (sx * 0.48, 2.15, 0.61), (0.10, 1.55, 0.10), mat_idx=0)
        add_box(bm, (sx * 0.48, 2.15, 0.52), (0.13, 0.22, 0.18), mat_idx=0)

    # Wał napędowy z krzyżakami
    add_frustum(bm, (0.0, -1.85, 0.65), (0.0, 1.38, 0.53), 0.055, 0.055, segs=14, mat_idx=0)
    add_frustum(bm, (0.0, 1.72, 0.52), (0.0, 2.58, 0.52), 0.052, 0.052, segs=14, mat_idx=0)

    finalize_bmesh_object("Chassis_Drivetrain", bm, col, [mats["iron"], mats["chrome"]], bevel_width=0.005)


# ==============================================================================
# 2. KOŁA CIĘŻAROWE Z BIEŻNIKIEM (PRZEDNIE POJEDYNCZE + TYLNE BLIŹNIAKI)
# ==============================================================================
def build_treaded_tire_into_bm(bm, center_x, mat_rubber=0):
    """Buduje oponę ciężarową R=0.52m z profilowanym bokiem, rowkami i klockami bieżnika."""
    # Profil obrotowy wokół osi X (połowa przekroju symetryczna względem center_x)
    # (dx_od_srodka, promień_R)
    profile = [
        (-0.095, 0.280),
        (-0.118, 0.305),
        (-0.146, 0.388),  # Wypukłość ściany bocznej
        (-0.142, 0.468),
        (-0.124, 0.506),  # Bark opony
        (-0.082, 0.514),
        (-0.072, 0.497),  # Rowek obwodowy lewy
        (-0.052, 0.497),
        (-0.044, 0.516),  # Żebro środkowo-lewe
        (-0.012, 0.516),
        (-0.008, 0.497),  # Rowek centralny
        (0.008, 0.497),
        (0.012, 0.516),
        (0.044, 0.516),
        (0.052, 0.497),   # Rowek obwodowy prawy
        (0.072, 0.497),
        (0.082, 0.514),
        (0.124, 0.506),   # Bark opony
        (0.142, 0.468),
        (0.146, 0.388),
        (0.118, 0.305),
        (0.095, 0.280),
    ]

    segs = 48
    rings = []
    for dx, r in profile:
        ring = []
        for s in range(segs):
            ang = 2.0 * math.pi * s / segs
            ring.append(bm.verts.new((center_x + dx, r * math.cos(ang), r * math.sin(ang))))
        rings.append(ring)

    n_prof = len(rings)
    for p in range(n_prof):
        pn = (p + 1) % n_prof
        for s in range(segs):
            sn = (s + 1) % segs
            f = bm.faces.new((rings[p][s], rings[pn][s], rings[pn][sn], rings[p][sn]))
            f.material_index = mat_rubber
            f.smooth = True

    # 36 radialnych klocków bieżnika na obu barkach opony
    n_lugs = 36
    lug_span = (2.0 * math.pi / n_lugs) * 0.34
    for side_s in (-1.0, 1.0):
        x_in = center_x + side_s * 0.078
        x_out = center_x + side_s * 0.130
        if x_in > x_out:
            x_in, x_out = x_out, x_in
        for k in range(n_lugs):
            a_mid = 2.0 * math.pi * (k + (0.5 if side_s > 0 else 0.0)) / n_lugs
            a0, a1 = a_mid - lug_span, a_mid + lug_span
            r_in, r_out = 0.502, 0.523

            sec0 = [
                (x_in, r_in * math.cos(a0), r_in * math.sin(a0)),
                (x_in, r_out * math.cos(a0), r_out * math.sin(a0)),
                (x_in, r_out * math.cos(a1), r_out * math.sin(a1)),
                (x_in, r_in * math.cos(a1), r_in * math.sin(a1)),
            ]
            sec1 = [
                (x_out, r_in * math.cos(a0), r_in * math.sin(a0)),
                (x_out, (r_out - 0.008) * math.cos(a0), (r_out - 0.008) * math.sin(a0)),
                (x_out, (r_out - 0.008) * math.cos(a1), (r_out - 0.008) * math.sin(a1)),
                (x_out, r_in * math.cos(a1), r_in * math.sin(a1)),
            ]
            add_lofted_solid(bm, [sec0, sec1], mat_idx=mat_rubber, smooth=False)


def build_wheels(col, mats):
    wheel_mats = [mats["rubber"], mats["iron"], mats["chrome"]]

    # --- A. KOŁO PRZEDNIE (wypukła tarcza stalowa + 10 szpilek + otwory chłodzące) ---
    bm_f = bmesh.new()
    build_treaded_tire_into_bm(bm_f, 0.0, mat_rubber=0)

    # Bęben felgi i wypukła tarcza (strona zewnętrzna = +X)
    add_frustum(bm_f, (-0.11, 0, 0), (0.10, 0, 0), 0.286, 0.286, segs=36, mat_idx=1)
    add_frustum(bm_f, (0.08, 0, 0), (0.125, 0, 0), 0.286, 0.260, segs=36, mat_idx=1)
    add_frustum(bm_f, (0.09, 0, 0), (0.145, 0, 0), 0.255, 0.175, segs=36, mat_idx=1)
    # Centralna piasta z kołpakiem smarowym
    add_frustum(bm_f, (0.05, 0, 0), (0.175, 0, 0), 0.115, 0.105, segs=24, mat_idx=1)
    add_frustum(bm_f, (0.175, 0, 0), (0.195, 0, 0), 0.082, 0.068, segs=20, mat_idx=2)

    # 10 nakrętek kół (chrom) + 10 ciemnych wnęk wentylacyjnych
    for i in range(10):
        ang = 2.0 * math.pi * i / 10.0
        ly, lz = 0.150 * math.cos(ang), 0.150 * math.sin(ang)
        add_frustum(bm_f, (0.135, ly, lz), (0.162, ly, lz), 0.014, 0.013, segs=6, mat_idx=2, smooth_side=False)

        ang_h = ang + math.pi / 10.0
        hy, hz = 0.218 * math.cos(ang_h), 0.218 * math.sin(ang_h)
        add_frustum(bm_f, (0.115, hy, hz), (0.138, hy, hz), 0.024, 0.020, segs=10, mat_idx=0)

    bm_f.normal_update()
    front_mesh = bpy.data.meshes.new("Wheel_Front_Steer_Mesh")
    bm_f.to_mesh(front_mesh)
    bm_f.free()
    for m in wheel_mats:
        front_mesh.materials.append(m)

    # --- B. KOŁO TYLNE BLIŹNIACZE (2 opony + głęboka wklęsła felga + wysunięta piasta planetarna) ---
    bm_r = bmesh.new()
    build_treaded_tire_into_bm(bm_r, -0.166, mat_rubber=0)  # Opona wewnętrzna
    build_treaded_tire_into_bm(bm_r, +0.166, mat_rubber=0)  # Opona zewnętrzna

    # Bęben łączący bliźniaki i głęboko wklęsły rant zewnętrzny (+X)
    add_frustum(bm_r, (-0.26, 0, 0), (0.275, 0, 0), 0.285, 0.285, segs=36, mat_idx=1)
    add_frustum(bm_r, (0.255, 0, 0), (0.288, 0, 0), 0.292, 0.272, segs=36, mat_idx=1)
    # Wklęsły talerz schodzący do głębi piasty
    add_frustum(bm_r, (0.06, 0, 0), (0.270, 0, 0), 0.165, 0.272, segs=36, mat_idx=1, cap_ends=False)
    add_frustum(bm_r, (0.04, 0, 0), (0.075, 0, 0), 0.175, 0.175, segs=28, mat_idx=1)
    # Masywna wystająca piasta zwolnicy osi napędowej
    add_frustum(bm_r, (0.06, 0, 0), (0.265, 0, 0), 0.108, 0.098, segs=24, mat_idx=1)
    add_frustum(bm_r, (0.265, 0, 0), (0.282, 0, 0), 0.094, 0.082, segs=24, mat_idx=2)

    for i in range(10):
        ang = 2.0 * math.pi * i / 10.0
        # Szpilki piasty w głębi
        ly, lz = 0.138 * math.cos(ang), 0.138 * math.sin(ang)
        add_frustum(bm_r, (0.070, ly, lz), (0.098, ly, lz), 0.014, 0.013, segs=6, mat_idx=2, smooth_side=False)
        # Śruby dekla zwolnicy
        cy, cz = 0.064 * math.cos(ang), 0.064 * math.sin(ang)
        add_frustum(bm_r, (0.278, cy, cz), (0.290, cy, cz), 0.008, 0.008, segs=6, mat_idx=1, smooth_side=False)

    bm_r.normal_update()
    rear_mesh = bpy.data.meshes.new("Wheel_Rear_Dual_Mesh")
    bm_r.to_mesh(rear_mesh)
    bm_r.free()
    for m in wheel_mats:
        rear_mesh.materials.append(m)

    # Rozmieszczenie instancji (obrót o 180 st. po stronie -X zachowuje dodatnią skalę)
    placements = [
        ("Wheel_FL", front_mesh, (+1.05, -3.15, 0.52), 0.0),
        ("Wheel_FR", front_mesh, (-1.05, -3.15, 0.52), math.pi),
        ("Wheel_RL1", rear_mesh, (+0.895, +1.55, 0.52), 0.0),
        ("Wheel_RR1", rear_mesh, (-0.895, +1.55, 0.52), math.pi),
        ("Wheel_RL2", rear_mesh, (+0.895, +2.75, 0.52), 0.0),
        ("Wheel_RR2", rear_mesh, (-0.895, +2.75, 0.52), math.pi),
    ]
    for name, mesh_data, loc, rot_z in placements:
        obj = bpy.data.objects.new(name, mesh_data)
        obj.location = loc
        obj.rotation_euler = (0.0, 0.0, rot_z)
        col.objects.link(obj)


# ==============================================================================
# 3. MASKA, BŁOTNIKI, GRILL, ZDERZAK, BULLBAR, KABINA, LUSTERKA, WYDECHY I BAKI
# ==============================================================================
def build_cab_and_front(col, mats, rivet_bm):
    # Lista materiałów dla modułu frontowego/kabiny:
    # 0=blue, 1=chrome, 2=iron, 3=glass, 4=mirror, 5=light_white, 6=light_amber, 7=rubber
    m_list = [
        mats["blue"], mats["chrome"], mats["iron"], mats["glass"],
        mats["mirror"], mats["light_white"], mats["light_amber"], mats["rubber"]
    ]
    bm = bmesh.new()

    # --- A. ZWĘŻANA MASKA SILNIKA (Y = -3.82 do -2.24) ---
    hood_sections = []
    n_steps = 7
    for k in range(n_steps):
        t = k / (n_steps - 1)
        y = -3.82 + t * (-2.24 - (-3.82))
        hw = 0.67 + 0.31 * (t ** 0.88)
        z_bot = 1.00
        z_sh = 1.60 + 0.13 * t
        sec = [
            (-hw, y, z_bot),
            (-hw, y, z_sh - 0.05),
            (-hw * 0.90, y, z_sh + 0.03),
            (-0.045, y, z_sh + 0.085),
            (0.0, y, z_sh + 0.105),
            (0.045, y, z_sh + 0.085),
            (hw * 0.90, y, z_sh + 0.03),
            (hw, y, z_sh - 0.05),
            (hw, y, z_bot),
        ]
        hood_sections.append(sec)
    add_lofted_solid(bm, hood_sections, mat_idx=0, smooth=False)

    # Chromowana listwa grzbietowa maski
    spine_secs = []
    for k in range(n_steps):
        t = k / (n_steps - 1)
        y = -3.83 + t * (-2.25 - (-3.83))
        z_top = 1.60 + 0.13 * t + 0.106
        spine_secs.append([
            (-0.024, y, z_top - 0.015),
            (-0.018, y, z_top + 0.012),
            (0.018, y, z_top + 0.012),
            (0.024, y, z_top - 0.015),
        ])
    add_lofted_solid(bm, spine_secs, mat_idx=1, smooth=False)

    # Boczne żaluzje wentylacyjne maski (7 szczelin na stronę)
    for sx in (-1.0, 1.0):
        for i in range(7):
            y_lv = -3.02 + i * 0.082
            t_lv = (y_lv - (-3.82)) / (-2.24 - (-3.82))
            hw_lv = 0.67 + 0.31 * (t_lv ** 0.88)
            add_box(bm, (sx * (hw_lv + 0.008), y_lv, 1.44), (0.022, 0.042, 0.18), mat_idx=2)

    # --- B. WYPROFILOWANE PRZEDNIE BŁOTNIKI Z KASETONAMI REFLEKTORÓW ---
    for sx in (-1.0, 1.0):
        fender_secs = []
        n_arc = 16
        for k in range(n_arc):
            u = k / (n_arc - 1)
            theta = math.radians(164.0 - u * 152.0)
            y_in = -3.15 + 0.64 * math.cos(theta)
            z_in = 0.52 + 0.64 * math.sin(theta)

            if k == 0:
                y_in = -3.82
                z_in = 0.94
                z_out = 1.30
                y_out = -3.82
            elif k <= 3:
                # Przejście z płaskiego czoła reflektorów w łuk nadkola
                blend = k / 3.0
                y_out = -3.82 * (1.0 - blend) + (-3.15 + 0.74 * math.cos(theta)) * blend
                z_out = 1.30 * (1.0 - blend) + (0.52 + 0.74 * math.sin(theta)) * blend
                z_in = max(z_in, 0.94 * (1.0 - blend) + z_in * blend)
            else:
                y_out = -3.15 + 0.73 * math.cos(theta)
                z_out = 0.52 + 0.73 * math.sin(theta)

            t_h = max(0.0, min(1.0, (y_out - (-3.82)) / (-2.24 - (-3.82))))
            x_in = 0.63 + 0.30 * (t_h ** 0.88)
            x_out = 1.21

            if sx > 0:
                sec = [
                    (x_in, y_in, z_in),
                    (x_out, y_in, z_in),
                    (x_out, y_out, z_out - 0.025),
                    (x_out - 0.03, y_out, z_out),
                    (x_in, y_out, z_out + 0.02),
                ]
            else:
                sec = [
                    (-x_in, y_out, z_out + 0.02),
                    (-(x_out - 0.03), y_out, z_out),
                    (-x_out, y_out, z_out - 0.025),
                    (-x_out, y_in, z_in),
                    (-x_in, y_in, z_in),
                ]
            fender_secs.append(sec)
        add_lofted_solid(bm, fender_secs, mat_idx=0, smooth=False)

        # Kierunkowskaz na szczycie błotnika
        add_box(bm, (sx * 0.98, -3.22, 1.28), (0.09, 0.14, 0.07), mat_idx=1)
        add_box(bm, (sx * 0.98, -3.29, 1.285), (0.07, 0.02, 0.05), mat_idx=6)

        # Podwójne reflektory przednie w ramce + boczna obrysówka
        add_box(bm, (sx * 0.94, -3.825, 1.12), (0.48, 0.04, 0.24), mat_idx=2)
        add_box(bm, (sx * 0.94, -3.835, 1.12), (0.44, 0.03, 0.20), mat_idx=1)
        for dx_hl in (-0.095, 0.095):
            xh = sx * (0.92 + dx_hl)
            add_frustum(bm, (xh, -3.82, 1.12), (xh, -3.855, 1.12), 0.076, 0.072, segs=20, mat_idx=1)
            add_frustum(bm, (xh, -3.845, 1.12), (xh, -3.862, 1.12), 0.064, 0.060, segs=20, mat_idx=5)
        # Zewnętrzny kierunkowskaz przy reflektorach
        add_box(bm, (sx * 1.145, -3.845, 1.12), (0.045, 0.03, 0.14), mat_idx=6)

    # --- C. ATRAPA CHŁODNICY (GRILL Z PIONOWYMI ŻEBRAMI I HERBEM) ---
    add_box(bm, (0.0, -3.825, 1.32), (1.30, 0.06, 0.62), mat_idx=1)  # Chromowana rama
    add_box(bm, (0.0, -3.810, 1.31), (1.14, 0.06, 0.50), mat_idx=2)  # Ciemne tło chłodnicy
    # Górna korona grilla + tarcza herbu
    add_box(bm, (0.0, -3.835, 1.63), (1.10, 0.07, 0.08), mat_idx=1)
    add_box(bm, (0.0, -3.865, 1.62), (0.11, 0.04, 0.13), mat_idx=1)
    # 11 pionowych szczebli grilla
    for i in range(-5, 6):
        w_bar = 0.042 if i == 0 else 0.024
        add_box(bm, (i * 0.102, -3.845, 1.31), (w_bar, 0.035, 0.49), mat_idx=1)

    # --- D. CIĘŻKI ZDERZAK PRZEDNI + ORUROWANIE BULLBAR ---
    add_box(bm, (0.0, -3.93, 0.81), (2.46, 0.22, 0.26), mat_idx=2)
    add_box(bm, (0.0, -4.045, 0.81), (2.38, 0.03, 0.22), mat_idx=1)
    # Szekle holownicze na zderzaku
    for sx in (-1.0, 1.0):
        add_box(bm, (sx * 0.64, -4.06, 0.78), (0.09, 0.08, 0.11), mat_idx=2)
        add_curved_pipe(bm, [
            (sx * 0.64 - 0.035, -4.07, 0.76),
            (sx * 0.64 - 0.045, -4.13, 0.71),
            (sx * 0.64, -4.15, 0.69),
            (sx * 0.64 + 0.045, -4.13, 0.71),
            (sx * 0.64 + 0.035, -4.07, 0.76),
        ], 0.016, segs=10, mat_idx=1)

    # Pionowe słupy taranu (Push Uprights)
    for sx in (-1.0, 1.0):
        add_box(bm, (sx * 0.64, -4.10, 1.13), (0.085, 0.11, 0.86), mat_idx=1)
        add_box(bm, (sx * 0.64, -4.16, 1.13), (0.065, 0.025, 0.80), mat_idx=7)
        for zr in (0.74, 0.96, 1.24, 1.50):
            add_rivet(rivet_bm, (sx * 0.685, -4.10, zr), (sx, 0, 0), mat_idx=1)

    # Poprzeczki rurowe chroniące grill
    for zb in (0.98, 1.24, 1.51):
        add_frustum(bm, (-0.64, -4.11, zb), (0.64, -4.11, zb), 0.028, 0.028, segs=16, mat_idx=1)

    # Boczne skrzydła rurowe chroniące reflektory
    for sx in (-1.0, 1.0):
        for zb in (0.98, 1.28):
            add_curved_pipe(bm, [
                (sx * 0.64, -4.11, zb),
                (sx * 1.14, -4.10, zb),
                (sx * 1.22, -4.04, zb),
                (sx * 1.23, -3.84, zb),
            ], 0.024, segs=14, mat_idx=1)
        # Pionowy łącznik narożny klatki reflektorów
        add_frustum(bm, (sx * 1.21, -4.05, 0.98), (sx * 1.21, -4.05, 1.28), 0.020, 0.020, segs=12, mat_idx=1)

    # --- E. PANCERNA KABINA (DAY-CAB, Y = -2.26 do -0.96) ---
    cab_secs = [
        [(-1.06, -2.26, 0.92), (1.06, -2.26, 0.92), (1.06, -0.96, 0.92), (-1.06, -0.96, 0.92)],
        [(-1.06, -2.26, 1.78), (1.06, -2.26, 1.78), (1.06, -0.96, 1.78), (-1.06, -0.96, 1.78)],
        [(-1.00, -2.02, 2.52), (1.00, -2.02, 2.52), (1.00, -0.96, 2.52), (-1.00, -0.96, 2.52)],
        [(-0.90, -1.96, 2.60), (0.90, -1.96, 2.60), (0.90, -1.01, 2.60), (-0.90, -1.01, 2.60)],
    ]
    add_lofted_solid(bm, cab_secs, mat_idx=0, smooth=False)

    # Dzielona szyba czołowa + pancerne kraty ochronne (nachylone równolegle do słupków A)
    ws_p0 = Vector((0.0, -2.24, 1.83))
    ws_p1 = Vector((0.0, -2.035, 2.47))
    ws_up = (ws_p1 - ws_p0).normalized()
    ws_len = (ws_p1 - ws_p0).length
    ws_mid = (ws_p0 + ws_p1) * 0.5
    ws_norm = Vector((0.0, -1.0, 0.0)).cross(Vector((1.0, 0.0, 0.0)))  # pomocniczy
    ws_norm = Vector((1.0, 0.0, 0.0)).cross(ws_up).normalized()  # wychodzi ku -Y/+Z: (0, -0.952, 0.305)
    if ws_norm.y > 0:
        ws_norm = -ws_norm

    for sx in (-1.0, 1.0):
        x_in, x_out = 0.055, 0.91
        xm = sx * (x_in + x_out) * 0.5
        xw = (x_out - x_in)

        # Tafla ciemnego szkła pancernego osadzona na płaszczyźnie czołowej
        g_c = ws_mid + Vector((xm, 0.0, 0.0)) + ws_norm * 0.008
        rx = Vector((xw * 0.5, 0.0, 0.0))
        ru = ws_up * (ws_len * 0.46)
        g_sec0 = [g_c - rx - ru - ws_norm * 0.015, g_c + rx - ru - ws_norm * 0.015,
                  g_c + rx + ru - ws_norm * 0.015, g_c - rx + ru - ws_norm * 0.015]
        g_sec1 = [p + ws_norm * 0.022 for p in g_sec0]
        add_lofted_solid(bm, [g_sec0, g_sec1], mat_idx=3)

        # Zewnętrzna stalowa krata ochronna szyby (ramka + 5 prętów pionowych + 3 poziome)
        cage_c = ws_mid + Vector((xm, 0.0, 0.0)) + ws_norm * 0.042
        for fv in (-1.0, 1.0):
            p_a = cage_c - rx + ru * fv
            p_b = cage_c + rx + ru * fv
            add_frustum(bm, p_a, p_b, 0.013, 0.013, segs=10, mat_idx=2)
            # Wsporniki dystansowe do karoserii
            add_frustum(bm, p_a - ws_norm * 0.045, p_a, 0.012, 0.012, segs=8, mat_idx=2)
            add_frustum(bm, p_b - ws_norm * 0.045, p_b, 0.012, 0.012, segs=8, mat_idx=2)

        for i_bar in range(7):
            fx = -1.0 + 2.0 * i_bar / 6.0
            r_bar = 0.013 if i_bar in (0, 6) else 0.0085
            add_frustum(bm, cage_c + rx * fx - ru, cage_c + rx * fx + ru, r_bar, r_bar, segs=8, mat_idx=2)

        for j_bar in (-0.36, 0.0, 0.36):
            add_frustum(bm, cage_c - rx + ru * j_bar, cage_c + rx + ru * j_bar, 0.0085, 0.0085, segs=8, mat_idx=2)

    # Drzwi boczne kabiny, szyby boczne z kratami i klamki
    for sx in (-1.0, 1.0):
        # Ramka płyty drzwiowej i klamka
        add_box(bm, (sx * 1.062, -1.58, 1.38), (0.018, 0.88, 0.72), mat_idx=0)
        add_box(bm, (sx * 1.072, -1.24, 1.25), (0.025, 0.13, 0.09), mat_idx=2)
        add_box(bm, (sx * 1.084, -1.24, 1.25), (0.018, 0.08, 0.03), mat_idx=1)

        # Boczne okno pancerne + krata (nachylone wraz z bokiem kabiny)
        sw_p0 = Vector((sx * 1.055, -1.56, 1.84))
        sw_p1 = Vector((sx * 1.005, -1.56, 2.43))
        sw_up = (sw_p1 - sw_p0).normalized()
        sw_len = (sw_p1 - sw_p0).length
        sw_mid = (sw_p0 + sw_p1) * 0.5
        sw_norm = Vector((sx, 0.0, 0.08)).normalized()
        ry = Vector((0.0, 0.34, 0.0))
        ru_s = sw_up * (sw_len * 0.46)

        s_sec0 = [sw_mid - ry - ru_s - sw_norm * 0.01, sw_mid + ry - ru_s - sw_norm * 0.01,
                  sw_mid + ry + ru_s - sw_norm * 0.01, sw_mid - ry + ru_s - sw_norm * 0.01]
        s_sec1 = [p + sw_norm * 0.022 for p in s_sec0]
        add_lofted_solid(bm, [s_sec0, s_sec1], mat_idx=3)

        sc_c = sw_mid + sw_norm * 0.036
        for i_b in range(5):
            fy = -1.0 + 2.0 * i_b / 4.0
            rb = 0.011 if i_b in (0, 4) else 0.0075
            add_frustum(bm, sc_c + ry * fy - ru_s, sc_c + ry * fy + ru_s, rb, rb, segs=8, mat_idx=2)
        for j_b in (-1.0, -0.33, 0.33, 1.0):
            rb = 0.011 if abs(j_b) > 0.9 else 0.0075
            add_frustum(bm, sc_c - ry + ru_s * j_b, sc_c + ry + ru_s * j_b, rb, rb, segs=8, mat_idx=2)

    # Daszek przeciwsłoneczny nad szybą, 5 świateł obrysowych i 2 trąbki pneumatyczne
    visor_secs = [
        [(-1.01, -2.01, 2.53), (1.01, -2.01, 2.53), (1.01, -2.01, 2.56), (-1.01, -2.01, 2.56)],
        [(-0.97, -2.23, 2.48), (0.97, -2.23, 2.48), (0.97, -2.23, 2.51), (-0.97, -2.23, 2.51)],
    ]
    add_lofted_solid(bm, visor_secs, mat_idx=0)

    for xm_light in (-0.56, -0.28, 0.0, 0.28, 0.56):
        add_frustum(bm, (xm_light, -1.86, 2.615), (xm_light, -1.96, 2.615), 0.032, 0.026, segs=12, mat_idx=1)
        add_frustum(bm, (xm_light, -1.96, 2.615), (xm_light, -1.99, 2.615), 0.025, 0.018, segs=12, mat_idx=6)

    for sx in (-1.0, 1.0):
        # Chromowane trąbki pneumatyczne na dachu
        add_frustum(bm, (sx * 0.80, -1.35, 2.62), (sx * 0.80, -1.85, 2.63), 0.022, 0.055, segs=16, mat_idx=1)
        add_box(bm, (sx * 0.80, -1.42, 2.59), (0.04, 0.06, 0.06), mat_idx=2)

    # Lusterka boczne na pałąkach C-loop (West Coast Mirrors)
    for sx in (-1.0, 1.0):
        # Górny i dolny pałąk rurowy
        add_curved_pipe(bm, [
            (sx * 1.00, -1.95, 2.42),
            (sx * 1.34, -1.95, 2.40),
            (sx * 1.35, -1.95, 1.72),
            (sx * 1.05, -1.95, 1.70),
        ], 0.013, segs=10, mat_idx=1)
        # Zastrzał stabilizujący
        add_frustum(bm, (sx * 1.05, -1.62, 1.74), (sx * 1.34, -1.95, 1.78), 0.011, 0.011, segs=8, mat_idx=1)
        # Obudowa głównego lustra + dolne lusterko martwego pola
        add_box(bm, (sx * 1.35, -1.96, 2.13), (0.17, 0.05, 0.42), mat_idx=2)
        add_box(bm, (sx * 1.35, -1.932, 2.13), (0.145, 0.015, 0.39), mat_idx=4)
        add_box(bm, (sx * 1.35, -1.96, 1.83), (0.14, 0.05, 0.12), mat_idx=2)
        add_box(bm, (sx * 1.35, -1.932, 1.83), (0.115, 0.015, 0.095), mat_idx=4)

    # --- F. CYLINDRYCZNE ZBIORNIKI PALIWA ZE STOPNIAMI + PODWÓJNE KOMINY WYDECHOWE ---
    for sx in (-1.0, 1.0):
        # Zbiornik paliwa pod kabiną
        add_frustum(bm, (sx * 0.90, -2.18, 0.72), (sx * 0.90, -2.12, 0.72), 0.22, 0.26, segs=24, mat_idx=1)
        add_frustum(bm, (sx * 0.90, -2.12, 0.72), (sx * 0.90, -1.12, 0.72), 0.26, 0.26, segs=24, mat_idx=1)
        add_frustum(bm, (sx * 0.90, -1.12, 0.72), (sx * 0.90, -1.06, 0.72), 0.26, 0.22, segs=24, mat_idx=1)
        # 3 obejmy mocujące zbiornik + korek wlewu
        for yt in (-1.96, -1.62, -1.28):
            add_frustum(bm, (sx * 0.90, yt - 0.025, 0.72), (sx * 0.90, yt + 0.025, 0.72), 0.268, 0.268, segs=24, mat_idx=2)
        add_frustum(bm, (sx * 0.96, -1.80, 0.95), (sx * 0.99, -1.80, 1.01), 0.042, 0.046, segs=14, mat_idx=1)
        # Stopnie wejściowe do kabiny zintegrowane ze zbiornikiem
        add_box(bm, (sx * 1.14, -1.62, 0.56), (0.14, 0.76, 0.035), mat_idx=1)
        add_box(bm, (sx * 1.12, -1.62, 0.85), (0.12, 0.72, 0.035), mat_idx=1)

        # Pionowy komin wydechowy między kabiną a skarbcem (Y = -0.82, X = ±1.10)
        xe = sx * 1.10
        add_curved_pipe(bm, [
            (sx * 0.55, -0.82, 0.65),
            (sx * 0.98, -0.82, 0.68),
            (xe, -0.82, 0.84),
            (xe, -0.82, 1.02),
        ], 0.055, segs=14, mat_idx=2)
        # Perforowana osłona termiczna (Heat Shield) z pierścieniami chłodzącymi
        add_frustum(bm, (xe, -0.82, 1.00), (xe, -0.82, 2.56), 0.092, 0.092, segs=22, mat_idx=1)
        for z_ring in [1.05 + 0.14 * r for r in range(11)]:
            add_frustum(bm, (xe, -0.82, z_ring), (xe, -0.82, z_ring + 0.025), 0.096, 0.096, segs=22, mat_idx=2)
        # Obejma mocująca komin do kabiny
        add_box(bm, (sx * 1.00, -0.88, 2.25), (0.20, 0.12, 0.05), mat_idx=2)
        # Górna rura wydechowa z wygiętą końcówką (Turnout Stack)
        add_curved_pipe(bm, [
            (xe, -0.82, 2.56),
            (xe, -0.82, 3.06),
            (xe + sx * 0.02, -0.80, 3.19),
            (xe + sx * 0.07, -0.73, 3.27),
            (xe + sx * 0.13, -0.66, 3.31),
        ], 0.058, segs=16, mat_idx=1)

    finalize_bmesh_object("Cab_Hood_Front_Assembly", bm, col, m_list, bevel_width=0.006)


# ==============================================================================
# 4. PANCERNE NADWOZIE SKARBCA, ŻEBRA, PODWÓJNE WŁAZY DACHOWE I TYLNE DRZWI SEJFU
# ==============================================================================
def build_armored_vault(col, mats, rivet_bm):
    # Materiały skarbca:
    # 0=blue, 1=silver, 2=chrome, 3=iron, 4=glass, 5=light_red, 6=light_amber, 7=light_white, 8=rubber
    v_mats = [
        mats["blue"], mats["silver"], mats["chrome"], mats["iron"],
        mats["glass"], mats["light_red"], mats["light_amber"], mats["light_white"], mats["rubber"]
    ]
    bm = bmesh.new()

    # --- A. GŁÓWNY KORPUS SKARBCA Z 4-STRONNIE FAZOWANYM DACHEM I SREBRNYM POKŁADEM ---
    # Y = -0.68 do +3.85 | X = ±1.23 | Przełamanie barku: Z = 2.60 -> Z = 2.96
    upper_vault_secs = [
        [(-1.23, -0.68, 1.26), (1.23, -0.68, 1.26), (1.23, 3.85, 1.26), (-1.23, 3.85, 1.26)],
        [(-1.23, -0.68, 2.60), (1.23, -0.68, 2.60), (1.23, 3.85, 2.60), (-1.23, 3.85, 2.60)],
        [(-0.90, -0.42, 2.96), (0.90, -0.42, 2.96), (0.90, 3.60, 2.96), (-0.90, 3.60, 2.96)],
        [(-0.83, -0.35, 2.96), (0.83, -0.35, 2.96), (0.83, 3.53, 2.96), (-0.83, 3.53, 2.96)],
        [(-0.83, -0.35, 2.925), (0.83, -0.35, 2.925), (0.83, 3.53, 2.925), (-0.83, 3.53, 2.925)],
    ]
    add_lofted_solid(bm, upper_vault_secs, mat_idx=0, smooth=False, cap_end_mat=1)

    # Dolna partia nadwozia (Skirts) z wyciętym tunelem na tandemowe koła tylne
    # Przedni fartuch (Y = -0.68 do +0.90)
    add_box(bm, (0.0, 0.11, 1.01), (2.46, 1.58, 0.52), mat_idx=0)
    # Centralny rdzeń wnęki nadkoli (Y = +0.90 do +3.38)
    add_box(bm, (0.0, 2.14, 1.07), (1.02, 2.50, 0.40), mat_idx=3)
    # Tylny fartuch za kołami (Y = +3.38 do +3.85)
    add_box(bm, (0.0, 3.615, 1.01), (2.46, 0.47, 0.52), mat_idx=0)

    # Boczne schowki pancerne pod listwą odbojową, obrysówki, obramowania nadkoli i chlapacze
    for sx in (-1.0, 1.0):
        # Drzwiczki schowka dolnego przed tylnymi kołami
        add_box(bm, (sx * 1.234, 0.15, 1.01), (0.016, 0.72, 0.32), mat_idx=0)
        add_box(bm, (sx * 1.244, 0.40, 1.01), (0.018, 0.08, 0.06), mat_idx=3)
        # Dolne obrysówki LED (przód amber, tył czerwona/amber)
        add_box(bm, (sx * 1.238, -0.50, 0.84), (0.018, 0.09, 0.045), mat_idx=6)
        add_box(bm, (sx * 1.238, 3.65, 0.84), (0.018, 0.09, 0.045), mat_idx=6)

        # Pełna pozioma listwa odbojowa (Rub-Rail) wzdłuż Z = 1.26
        add_box(bm, (sx * 1.242, 1.585, 1.26), (0.032, 4.53, 0.085), mat_idx=0)
        for yr in [-0.58 + 0.24 * idx for idx in range(19)]:
            add_rivet(rivet_bm, (sx * 1.258, yr, 1.26), (sx, 0, 0), radius=0.012, mat_idx=0)

        # Wzmocniona rama nadkola tandemowego + gumowy chlapacz
        add_box(bm, (sx * 1.242, 0.88, 0.99), (0.036, 0.08, 0.50), mat_idx=0)
        add_box(bm, (sx * 1.242, 3.40, 0.99), (0.036, 0.08, 0.50), mat_idx=0)
        add_box(bm, (sx * 1.246, 2.14, 1.23), (0.040, 2.60, 0.07), mat_idx=0)
        add_box(bm, (sx * 0.90, 3.39, 0.46), (0.62, 0.025, 0.58), mat_idx=8)

    # --- B. 4 GŁÓWNE ŻEBRA KONSTRUKCYJNE ZACHODZĄCE NA DACH (+ RAMY SKRAJNE) ---
    rib_y_positions = [0.22, 1.16, 2.10, 3.04]
    chamfer_norm_pos = Vector((0.36, 0.0, 0.33)).normalized()

    for yr in rib_y_positions:
        wy = 0.095  # Połowa szerokości żebra (łącznie 19 cm)
        for sx in (-1.0, 1.0):
            # Przekrój 2D żebra opasującego ścianę pionową, fazę 45 st. i zakładkę dachu
            pts_xz = [
                (1.225, 1.29),
                (1.262, 1.29),
                (1.262, 2.615),
                (0.914, 2.990),
                (0.715, 2.990),
                (0.715, 2.922),
                (0.835, 2.922),
                (0.835, 2.955),
                (0.900, 2.955),
                (1.225, 2.600),
            ]
            if sx > 0:
                sec_a = [(x, yr - wy, z) for x, z in pts_xz]
                sec_b = [(x, yr + wy, z) for x, z in pts_xz]
            else:
                sec_a = [(-x, yr - wy, z) for x, z in reversed(pts_xz)]
                sec_b = [(-x, yr + wy, z) for x, z in reversed(pts_xz)]
            add_lofted_solid(bm, [sec_a, sec_b], mat_idx=0, smooth=False)

            # Podwójne rzędy nitów 3D na każdym żebrze (ściana + faza + zakładka na dachu)
            for dy_riv in (-0.056, 0.056):
                for z_wall in [1.38 + 0.145 * idx for idx in range(9)]:
                    add_rivet(rivet_bm, (sx * 1.262, yr + dy_riv, z_wall), (sx, 0, 0), mat_idx=0)
                for f_ch in (0.22, 0.50, 0.78):
                    xc = 1.262 * (1.0 - f_ch) + 0.914 * f_ch
                    zc = 2.615 * (1.0 - f_ch) + 2.990 * f_ch
                    cn = (sx * chamfer_norm_pos.x, 0.0, chamfer_norm_pos.z)
                    add_rivet(rivet_bm, (sx * xc, yr + dy_riv, zc), cn, mat_idx=0)
                for xr_tab in (0.855, 0.765):
                    add_rivet(rivet_bm, (sx * xr_tab, yr + dy_riv, 2.990), (0, 0, 1), mat_idx=0)

    # Przednia i tylna opaska narożna skarbca z nitami
    for y_end in (-0.61, 3.78):
        for sx in (-1.0, 1.0):
            add_box(bm, (sx * 1.242, y_end, 1.94), (0.026, 0.13, 1.32), mat_idx=0)
            for zw in [1.38 + 0.16 * idx for idx in range(8)]:
                add_rivet(rivet_bm, (sx * 1.255, y_end, zw), (sx, 0, 0), mat_idx=0)

    # --- C. BOCZNE OTWORY STRZELNICZE (GUNPORTS) + TABLICA POD NAPIS BANK VAN ---
    gunport_y = [-0.19, 0.69, 1.63, 2.57]
    for sx in (-1.0, 1.0):
        for yg in gunport_y:
            add_box(bm, (sx * 1.240, yg, 2.36), (0.028, 0.28, 0.14), mat_idx=0)
            add_box(bm, (sx * 1.248, yg, 2.36), (0.020, 0.22, 0.085), mat_idx=3)
            add_box(bm, (sx * 1.253, yg, 2.36), (0.014, 0.19, 0.062), mat_idx=4)

        # Licowana płyta pancerna pod napis "BANK VAN / ARMORED TRANSPORT" (rozpięta nad żebrem 3)
        add_box(bm, (sx * 1.266, 2.10, 1.83), (0.016, 1.56, 0.50), mat_idx=0)
        for yr_pl in (1.36, 2.84):
            for zp in (1.63, 1.83, 2.03):
                add_rivet(rivet_bm, (sx * 1.274, yr_pl, zp), (sx, 0, 0), radius=0.011, mat_idx=0)

    # --- D. DWA OKRĄGŁE WŁAZY PANCERNE NA SREBRNYM DACHU (IKONA GTA 2) ---
    for yh in (0.82, 2.42):
        # Zewnętrzny kołnierz przykręcany śrubami
        add_frustum(bm, (0.0, yh, 2.922), (0.0, yh, 2.985), 0.53, 0.51, segs=36, mat_idx=1)
        # Zagłębienie pierścieniowe i wypukła kopuła pokrywy włazu
        add_frustum(bm, (0.0, yh, 2.985), (0.0, yh, 2.955), 0.40, 0.38, segs=32, mat_idx=3)
        add_frustum(bm, (0.0, yh, 2.955), (0.0, yh, 3.035), 0.35, 0.31, segs=32, mat_idx=1)
        add_frustum(bm, (0.0, yh, 3.035), (0.0, yh, 3.075), 0.16, 0.13, segs=24, mat_idx=2)
        # Blok masywnego zawiasu od strony czołowej (-Y) każdego włazu
        add_box(bm, (0.0, yh - 0.48, 2.99), (0.30, 0.18, 0.12), mat_idx=1)
        add_frustum(bm, (-0.18, yh - 0.53, 3.02), (0.18, yh - 0.53, 3.02), 0.028, 0.028, segs=14, mat_idx=2)
        # Uchwyt rygla na pokrywie + 12 śrub na obwodzie kołnierza
        add_curved_pipe(bm, [
            (-0.11, yh + 0.12, 3.03),
            (-0.11, yh + 0.15, 3.085),
            (0.11, yh + 0.15, 3.085),
            (0.11, yh + 0.12, 3.03),
        ], 0.014, segs=10, mat_idx=2)
        for ib in range(12):
            ab = 2.0 * math.pi * ib / 12.0
            bx, by = 0.46 * math.cos(ab), yh + 0.46 * math.sin(ab)
            add_frustum(bm, (bx, by, 2.982), (bx, by, 3.002), 0.016, 0.015, segs=6, mat_idx=2, smooth_side=False)

    # --- E. TYLNE DWUSKRZYDŁOWE DRZWI SKARBCA, KOŁO SEJFOWE, ŚWIATŁA I ZDERZAK (Y = +3.85) ---
    # Ościeżnica drzwi tylnych
    add_box(bm, (0.0, 3.855, 1.92), (1.96, 0.04, 1.56), mat_idx=3)
    # Lewe (+X) i prawe (-X) skrzydło drzwi sejfu
    for sx in (-1.0, 1.0):
        add_box(bm, (sx * 0.48, 3.882, 1.92), (0.91, 0.055, 1.48), mat_idx=0)

        # 3 masywne zawiasy zewnętrzne na stronę
        for zh in (1.36, 1.92, 2.48):
            add_box(bm, (sx * 0.96, 3.895, zh), (0.12, 0.05, 0.09), mat_idx=3)
            add_frustum(bm, (sx * 1.01, 3.915, zh - 0.07), (sx * 1.01, 3.915, zh + 0.07), 0.024, 0.024, segs=12, mat_idx=2)

        # Wizjer pancerny z pionowymi kratkami w każdym skrzydle drzwi
        add_box(bm, (sx * 0.48, 3.912, 2.26), (0.34, 0.03, 0.19), mat_idx=0)
        add_box(bm, (sx * 0.48, 3.922, 2.26), (0.27, 0.02, 0.125), mat_idx=4)
        for ib in (-0.08, -0.027, 0.027, 0.08):
            add_frustum(bm, (sx * 0.48 + ib, 3.932, 2.20), (sx * 0.48 + ib, 3.932, 2.32), 0.006, 0.006, segs=8, mat_idx=3)

        # Pionowe pręty ryglujące przy środkowej szczelinie drzwi
        xr_bar = sx * 0.075
        add_frustum(bm, (xr_bar, 3.935, 1.15), (xr_bar, 3.935, 2.69), 0.017, 0.017, segs=12, mat_idx=2)
        for zk in (1.20, 1.92, 2.64):
            add_box(bm, (xr_bar, 3.918, zk), (0.06, 0.045, 0.055), mat_idx=3)

        # Górne narożne światło obrysowe tylne
        add_box(bm, (sx * 1.08, 3.865, 2.52), (0.14, 0.04, 0.08), mat_idx=3)
        add_box(bm, (sx * 1.08, 3.882, 2.52), (0.10, 0.02, 0.05), mat_idx=5)

        # Dolny kaseton tylnych świateł w klatce ochronnej (Stop + Kierunek + Cofania)
        add_box(bm, (sx * 0.84, 3.865, 1.01), (0.42, 0.05, 0.18), mat_idx=3)
        add_box(bm, (sx * 0.94, 3.885, 1.01), (0.13, 0.025, 0.11), mat_idx=6)
        add_box(bm, (sx * 0.80, 3.885, 1.01), (0.13, 0.025, 0.11), mat_idx=5)
        add_box(bm, (sx * 0.69, 3.885, 1.01), (0.07, 0.025, 0.11), mat_idx=7)
        for zb_g in (0.95, 1.01, 1.07):
            add_frustum(bm, (sx * 0.63, 3.905, zb_g), (sx * 1.04, 3.905, zb_g), 0.005, 0.005, segs=8, mat_idx=3)

    # 5-ramienne koło sejfowe (Spinner Wheel) na lewym skrzydle drzwi (+X = lewa strona patrząc od tyłu)
    wx, wy, wz = 0.48, 3.955, 1.82
    add_frustum(bm, (wx, 3.90, wz), (wx, wy + 0.02, wz), 0.042, 0.034, segs=16, mat_idx=2)
    wheel_ring_pts = []
    for s in range(25):
        a = 2.0 * math.pi * s / 24.0
        wheel_ring_pts.append((wx + 0.155 * math.cos(a), wy, wz + 0.155 * math.sin(a)))
    add_curved_pipe(bm, wheel_ring_pts, 0.013, segs=10, mat_idx=2, cap_ends=False)
    for sp in range(5):
        asp = 2.0 * math.pi * sp / 5.0 - math.pi / 2.0
        px, pz = wx + 0.185 * math.cos(asp), wz + 0.185 * math.sin(asp)
        add_frustum(bm, (wx, wy, wz), (px, wy, pz), 0.010, 0.009, segs=10, mat_idx=2)
        add_frustum(bm, (px, wy - 0.01, pz), (px, wy + 0.022, pz), 0.016, 0.014, segs=10, mat_idx=2)

    # Dźwignia rygla na prawym skrzydle drzwi (-X)
    add_frustum(bm, (-0.18, 3.945, 1.82), (-0.42, 3.945, 1.82), 0.014, 0.014, segs=10, mat_idx=2)
    add_box(bm, (-0.48, 3.92, 1.62), (0.20, 0.04, 0.07), mat_idx=3)

    # Tylna wnęka tablicy rejestracyjnej + stalowy zderzak ze stopniem i odbojami gumowymi
    add_box(bm, (0.0, 3.865, 1.01), (0.56, 0.04, 0.17), mat_idx=3)
    add_box(bm, (0.0, 3.93, 0.80), (2.46, 0.18, 0.18), mat_idx=3)
    add_box(bm, (0.0, 3.95, 0.895), (2.42, 0.14, 0.02), mat_idx=2)
    for sx in (-1.0, 1.0):
        add_box(bm, (sx * 1.12, 4.035, 0.80), (0.14, 0.05, 0.16), mat_idx=8)

    finalize_bmesh_object("Armored_Vault_Body", bm, col, v_mats, bevel_width=0.006)


# ==============================================================================
# 5. TYPOGRAFIA 3D ("G$ BANK VAN", "ARMORED TRANSPORT", "$", "G$ SECURITY")
# ==============================================================================
def add_oriented_3d_text(name, body, loc, right_vec, up_vec, normal_vec, size, extrude, mat, col):
    """Tworzy wytłoczony napis 3D idealnie zorientowany za pomocą macierzy ortonormalnej (bez odbić lustrzanych)."""
    curve = bpy.data.curves.new(name=name + "_Curve", type='FONT')
    curve.body = body
    curve.size = size
    curve.extrude = extrude
    curve.bevel_depth = 0.0025
    curve.bevel_resolution = 1
    curve.align_x = 'CENTER'
    curve.align_y = 'CENTER'
    curve.materials.append(mat)

    obj = bpy.data.objects.new(name, curve)
    r = Vector(right_vec).normalized()
    u = Vector(up_vec).normalized()
    n = Vector(normal_vec).normalized()
    p = Vector(loc)

    obj.matrix_world = Matrix((
        (r.x, u.x, n.x, p.x),
        (r.y, u.y, n.y, p.y),
        (r.z, u.z, n.z, p.z),
        (0.0, 0.0, 0.0, 1.0),
    ))
    col.objects.link(obj)
    return obj


def build_typography_and_rivets(col, mats, rivet_bm):
    # Wypalenie wszystkich zebranych nitów (ponad 550 szt.) w jeden lekki obiekt siatkowy
    finalize_bmesh_object("Armor_Rivets_InstancedMesh", rivet_bm, col, [mats["blue"], mats["chrome"]])

    # Oznaczenia na obu burtach skarbca (+X: czyta się ku +Y | -X: czyta się ku -Y)
    sides = [
        ("L", +1.0, (0, 1, 0), (0, 0, 1), (1, 0, 0)),
        ("R", -1.0, (0, -1, 0), (0, 0, 1), (-1, 0, 0)),
    ]
    for tag, sx, r_dir, u_dir, n_dir in sides:
        add_oriented_3d_text(
            f"Decal_{tag}_GS", "G$",
            (sx * 1.236, 0.69, 1.85), r_dir, u_dir, n_dir,
            size=0.33, extrude=0.012, mat=mats["text"], col=col
        )
        add_oriented_3d_text(
            f"Decal_{tag}_BankVan", "BANK VAN",
            (sx * 1.278, 2.10, 1.90), r_dir, u_dir, n_dir,
            size=0.27, extrude=0.012, mat=mats["text"], col=col
        )
        add_oriented_3d_text(
            f"Decal_{tag}_Sub", "ARMORED TRANSPORT",
            (sx * 1.278, 2.10, 1.68), r_dir, u_dir, n_dir,
            size=0.105, extrude=0.009, mat=mats["text"], col=col
        )
        add_oriented_3d_text(
            f"Decal_{tag}_Dollar", "$",
            (sx * 1.236, 3.44, 1.84), r_dir, u_dir, n_dir,
            size=0.44, extrude=0.014, mat=mats["dollar"], col=col
        )

    # Tylne oznaczenia po bokach drzwi skarbca (patrząc od +Y ku -Y: prawo ekranu to -X)
    rear_r = (-1, 0, 0)
    rear_u = (0, 0, 1)
    rear_n = (0, 1, 0)
    add_oriented_3d_text(
        "Decal_Rear_GS", "G$",
        (1.09, 3.858, 1.98), rear_r, rear_u, rear_n,
        size=0.17, extrude=0.008, mat=mats["text"], col=col
    )
    add_oriented_3d_text(
        "Decal_Rear_Sec", "SECURITY",
        (1.09, 3.858, 1.84), rear_r, rear_u, rear_n,
        size=0.052, extrude=0.006, mat=mats["text"], col=col
    )
    add_oriented_3d_text(
        "Decal_Rear_Bank", "BANK\nVAN",
        (-1.09, 3.858, 1.92), rear_r, rear_u, rear_n,
        size=0.095, extrude=0.008, mat=mats["text"], col=col
    )


# ==============================================================================
# 6. OŚWIETLENIE STUDYJNE I ZESTAW 5 KAMER (PERSPEKTYWA + RZUTY TECHNICZNE + GTA2)
# ==============================================================================
def add_camera(name, loc, target, col, lens=50.0, ortho_scale=None, top_down_gta2=False):
    cam_data = bpy.data.cameras.new(name)
    if ortho_scale is not None:
        cam_data.type = 'ORTHO'
        cam_data.ortho_scale = ortho_scale
    else:
        cam_data.type = 'PERSP'
        cam_data.lens = lens

    cam_obj = bpy.data.objects.new(name, cam_data)
    p = Vector(loc)

    if top_down_gta2:
        # Dokładna orientacja sprite'a GTA 2: przód (-Y) po lewej, skarbiec (+Y) po prawej
        r = Vector((0.0, 1.0, 0.0))
        u = Vector((-1.0, 0.0, 0.0))
        b = Vector((0.0, 0.0, 1.0))
    else:
        fwd = (Vector(target) - p).normalized()
        world_up = Vector((0.0, 0.0, 1.0))
        r = fwd.cross(world_up).normalized()
        u = r.cross(fwd).normalized()
        b = -fwd

    cam_obj.matrix_world = Matrix((
        (r.x, u.x, b.x, p.x),
        (r.y, u.y, b.y, p.y),
        (r.z, u.z, b.z, p.z),
        (0.0, 0.0, 0.0, 1.0),
    ))
    col.objects.link(cam_obj)
    return cam_obj


def build_studio_and_cameras(col):
    # Matowe podłoże studyjne pod kołami (Z = 0.0)
    bm_fl = bmesh.new()
    add_box(bm_fl, (0.0, 0.0, -0.02), (26.0, 26.0, 0.04), mat_idx=0)
    mat_floor = bpy.data.materials.new("Studio_Floor_Mat")
    mat_floor.use_nodes = True
    bsdf = mat_floor.node_tree.nodes["Principled BSDF"]
    set_socket(bsdf, "Base Color", (0.20, 0.22, 0.25, 1.0))
    set_socket(bsdf, "Roughness", 0.72)
    finalize_bmesh_object("Studio_Floor", bm_fl, col, [mat_floor])

    # 3-punktowe oświetlenie Area Lights
    lights_spec = [
        ("Light_Key_Main", (6.5, -6.8, 6.2), (0.0, -0.2, 1.5), 1400.0, 5.0, (1.0, 0.98, 0.95)),
        ("Light_Fill_Cool", (-7.0, -4.5, 3.8), (0.0, 0.0, 1.4), 650.0, 6.0, (0.85, 0.92, 1.0)),
        ("Light_Rim_Back", (-4.5, 7.5, 5.5), (0.0, 1.2, 1.8), 1100.0, 4.5, (0.95, 0.97, 1.0)),
    ]
    for l_name, l_pos, l_tgt, energy, l_size, l_col in lights_spec:
        ld = bpy.data.lights.new(name=l_name, type='AREA')
        ld.energy = energy
        ld.size = l_size
        ld.color = l_col
        lo = bpy.data.objects.new(l_name, ld)
        p = Vector(l_pos)
        fwd = (Vector(l_tgt) - p).normalized()
        r = fwd.cross(Vector((0, 0, 1))).normalized()
        u = r.cross(fwd).normalized()
        b = -fwd
        lo.matrix_world = Matrix((
            (r.x, u.x, b.x, p.x),
            (r.y, u.y, b.y, p.y),
            (r.z, u.z, b.z, p.z),
            (0.0, 0.0, 0.0, 1.0),
        ))
        col.objects.link(lo)

    # Zestaw 5 kamer odpowiadających rzutom z arkusza wizualizacyjnego
    cam_hero = add_camera(
        "CAM_01_Perspective_3_4", (6.4, -7.8, 3.25), (0.0, -0.15, 1.55), col, lens=52.0
    )
    add_camera(
        "CAM_02_Side_Elevation", (12.0, -0.10, 1.65), (0.0, -0.10, 1.65), col, ortho_scale=9.2
    )
    add_camera(
        "CAM_03_Top_Down_GTA2", (0.0, -0.10, 14.0), (0.0, -0.10, 0.0), col, ortho_scale=9.0, top_down_gta2=True
    )
    add_camera(
        "CAM_04_Front_View", (0.0, -12.0, 1.68), (0.0, 0.0, 1.68), col, ortho_scale=4.4
    )
    add_camera(
        "CAM_05_Rear_View", (0.0, 12.0, 1.68), (0.0, 0.0, 1.68), col, ortho_scale=4.4
    )

    bpy.context.scene.camera = cam_hero

    # Ustawienia silnika i świata
    scene = bpy.context.scene
    scene.render.resolution_x = 1920
    scene.render.resolution_y = 1080

    avail_engines = scene.render.bl_rna.properties["engine"].enum_items.keys()
    if "CYCLES" in avail_engines:
        scene.render.engine = "CYCLES"
        if hasattr(scene, "cycles"):
            scene.cycles.samples = 128

    if scene.world is None:
        scene.world = bpy.data.worlds.new("G$_Studio_World")
    scene.world.use_nodes = True
    bg = scene.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.16, 0.18, 0.21, 1.0)
        bg.inputs[1].default_value = 0.85


# ==============================================================================
# GŁÓWNA FUNKCJA BUDUJĄCA MODEL 1:1
# ==============================================================================
def create_gta2_gs_bank_van():
    if CLEAR_EXISTING_SCENE:
        clear_scene()

    root_col = ensure_collection("G$_Bank_Van_GTA2")
    col_chassis = ensure_collection("01_Chassis_Drivetrain", root_col)
    col_cab = ensure_collection("02_Cab_Hood_Front", root_col)
    col_vault = ensure_collection("03_Armored_Vault", root_col)
    col_wheels = ensure_collection("04_Wheels_Tires", root_col)
    col_details = ensure_collection("05_Details_Typography", root_col)

    mats = build_materials()
    rivet_bm = bmesh.new()

    build_chassis_and_drivetrain(col_chassis, mats)
    build_wheels(col_wheels, mats)
    build_cab_and_front(col_cab, mats, rivet_bm)
    build_armored_vault(col_vault, mats, rivet_bm)
    build_typography_and_rivets(col_details, mats, rivet_bm)

    if CREATE_STUDIO_SETUP:
        col_studio = ensure_collection("06_Studio_Cameras_Lights", root_col)
        build_studio_and_cameras(col_studio)

    print("G$ Bank Van (GTA 2) wygenerowany pomyslnie w skali 1:1!")


if __name__ == "__main__":
    create_gta2_gs_bank_van()
