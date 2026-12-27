"""Export a hero (hand-authored, metres) car build script as a game-scale .glb the model viewer can open.

Run:  blender -b --factory-startup --python tools/models/hero/export_hero.py -- \
          tools/models/hero/taxi_xpress.py assets/models/hero/car_051_hero.glb

The hero scripts (the Gemini Taxi Xpress reference, the port's `narzedzia/` builds) are authored in real metres
with procedural Principled-BSDF materials and a render studio.  This exporter:
  * runs the build script (`__main__`),
  * drops the studio (lights, cameras, the floor grid, the target empty),
  * flattens every material to a plain Principled BSDF colour (glTF cannot carry the procedural node trees),
  * rotates the car to the game's axes (contract in docs-3d/models-kb/ai-car-manual/00-contracts-and-axes.md:
    +x = the car's right, +y = up from the ground line, -z = the nose; the hero scripts build front = -Y, Z up),
  * scales it to the game footprint of the car (`--size W H L` in cells; default the Taxi Xpress 051 footprint
    0.5625 x 0.53 x 1.0, see assets/specs/cars/car_spec_051.json) and exports the .glb.

No measured car model or audit reads the result: `assets/models/hero/` is a separate viewer group and the game's
cars stay `assets/models/cars/car_NNN.glb` (build_car.py).
"""
import bpy
import os
import runpy
import sys

# Flat colours for the reference's materials (the values its node trees settle on; linear RGB).
HERO_COLOURS = {
    "TX_Taxi_Yellow": ((0.85, 0.46, 0.045), 0.05, 0.22),
    "TX_Checker_Stripe": ((0.62, 0.60, 0.56), 0.0, 0.24),
    "TX_Chrome": ((0.90, 0.91, 0.94), 1.0, 0.07),
    "TX_Dark_Steel": ((0.10, 0.10, 0.11), 1.0, 0.35),
    "TX_Rubber": ((0.02, 0.02, 0.022), 0.0, 0.85),
    "TX_Cabin_Glass": ((0.02, 0.03, 0.045), 0.0, 0.05),
    "TX_Headlight_Glow": ((1.00, 0.86, 0.58), 0.0, 0.10),
    "TX_Taillight_Glow": ((1.00, 0.07, 0.03), 0.0, 0.15),
    "TX_Sign_Glow": ((1.00, 0.80, 0.42), 0.0, 0.25),
    "TX_Sign_Text": ((0.11, 0.07, 0.02), 0.0, 0.45),
    "TX_Studio_Floor": ((0.03, 0.03, 0.035), 0.1, 0.30),
    # Z-Type (tools/models/hero/z_type.py)
    "ZT_Charcoal_Paint": ((0.030, 0.040, 0.046), 0.35, 0.15),
    "ZT_Chrome": ((0.88, 0.90, 0.92), 1.0, 0.05),
    "ZT_Brass_Gold": ((0.74, 0.58, 0.28), 0.92, 0.18),
    "ZT_Zaibatsu_Yellow": ((0.86, 0.66, 0.03), 0.05, 0.22),
    "ZT_Roof_Frame_Grey": ((0.24, 0.26, 0.27), 0.10, 0.25),
    "ZT_Roof_Inner_Dark": ((0.016, 0.020, 0.023), 0.20, 0.20),
    "ZT_Window_Glass": ((0.02, 0.03, 0.045), 0.0, 0.05),
    "ZT_Headlight_Glass": ((1.00, 0.97, 0.88), 0.0, 0.08),
    "ZT_Taillight_Ruby": ((0.72, 0.015, 0.015), 0.0, 0.08),
    "ZT_Tire_Rubber": ((0.02, 0.02, 0.022), 0.0, 0.74),
    "ZT_Dark_Matte": ((0.010, 0.011, 0.013), 0.1, 0.85),
    "ZT_Vintage_Leather": ((0.045, 0.032, 0.026), 0.0, 0.50),
    "ZT_Mahogany_Wood": ((0.18, 0.055, 0.020), 0.0, 0.18),
}
STUDIO_NAMES = ("Podloga_Studyjna", "Studio_Target")


def parse_args():
    argv = sys.argv
    rest = argv[argv.index("--") + 1:] if "--" in argv else []
    if len(rest) < 2:
        raise SystemExit("usage: ... -- <hero_script.py> <out.glb> [--size W H L] [--raw]")
    src, out = rest[0], rest[1]
    size = (0.5625, 0.53, 1.0)
    raw = "--raw" in rest
    if "--size" in rest:
        i = rest.index("--size")
        size = tuple(float(v) for v in rest[i + 1:i + 4])
    return src, out, size, raw


def drop_studio():
    """Lights, cameras, the floor and the Boolean cutters (hidden helper solids: they carry no material and
    would otherwise export as an untextured band behind the wheels)."""
    for o in list(bpy.data.objects):
        if o.type in ("LIGHT", "CAMERA") or o.name in STUDIO_NAMES or o.hide_render or o.name.startswith("Cutter"):
            bpy.data.objects.remove(o, do_unlink=True)
    for mat in list(bpy.data.materials):
        if mat.name == "TX_Studio_Floor":
            bpy.data.materials.remove(mat)


def flatten_materials():
    """Procedural node trees do not survive glTF: give every material a plain Principled BSDF with its colour."""
    for mat in bpy.data.materials:
        mat.use_nodes = True
        nt = mat.node_tree
        bsdf = next((n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"), None)
        if bsdf is None:
            nt.nodes.clear()
            bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
            out = nt.nodes.new("ShaderNodeOutputMaterial")
            nt.links.new(bsdf.outputs[0], out.inputs[0])
        for sock in ("Base Color", "Metallic", "Roughness", "Normal", "Alpha", "Emission Color", "Emission Strength"):
            if sock in bsdf.inputs:
                for link in list(bsdf.inputs[sock].links):
                    nt.links.remove(link)
        col, metal, rough = HERO_COLOURS.get(mat.name, ((0.65, 0.65, 0.65), 0.0, 0.5))
        bsdf.inputs["Base Color"].default_value = (col[0], col[1], col[2], 1.0)
        bsdf.inputs["Metallic"].default_value = metal
        bsdf.inputs["Roughness"].default_value = rough
        if "Alpha" in bsdf.inputs:
            bsdf.inputs["Alpha"].default_value = 1.0


def curves_to_meshes():
    """Convert the sign lettering (text/curve objects) and apply every modifier (Mirror, Subsurf, Boolean) so
    the vertex data is the final geometry: an unconverted curve kept its metre scale beside the scaled car, and
    the bounding box read before the Mirror was half the car wide."""
    for o in list(bpy.data.objects):
        if o.type not in ("MESH", "CURVE", "FONT", "SURFACE"):
            continue
        bpy.ops.object.select_all(action="DESELECT")
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        bpy.ops.object.convert(target="MESH")
        o.data = o.data.copy() if not o.data.is_editmode else o.data


def bbox_meshes():
    mn = [1e9] * 3
    mx = [-1e9] * 3
    for o in bpy.data.objects:
        if o.type != "MESH":
            continue
        for v in o.data.vertices:
            c = o.matrix_world @ v.co
            for k in range(3):
                mn[k] = min(mn[k], c[k])
                mx[k] = max(mx[k], c[k])
    return mn, mx


def to_game_axes_and_scale(size):
    """Hero: front -Y, Z up, +X = the car's left.  Game glb: +x right, +y up, -z front; glTF export maps
    (x, y, z)_blender -> (x, z, -y)_gltf.  So rotate 180 degrees about Z (front -Y -> +Y -> glTF -z) and scale
    the length/width/height to the game footprint."""
    mn, mx = bbox_meshes()
    # after the 180-degree turn: x -> -x, y -> -y; the extents are the same mirrored, and the bbox width along x is
    # (mx[0] - mn[0]), the length along y is (mx[1] - mn[1]), the height along z is (mx[2] - mn[2]).
    w, l, h = (mx[0] - mn[0]), (mx[1] - mn[1]), (mx[2] - mn[2])
    sx = size[0] / max(w, 1e-6)
    sy = size[2] / max(l, 1e-6)
    sz = size[1] / max(h, 1e-6)
    cx = 0.5 * (mn[0] + mx[0])
    cy = 0.5 * (mn[1] + mx[1])
    z0 = mn[2]
    for o in bpy.data.objects:
        if o.type != "MESH":
            continue
        mw = o.matrix_world.copy()
        for v in o.data.vertices:
            c = mw @ v.co
            x = -(c.x - cx) * sx
            y = -(c.y - cy) * sy
            z = (c.z - z0) * sz
            v.co = (x, y, z)
        o.matrix_world.identity()
        o.data.update()
    return sx, sy, sz


def main():
    src, out, size, raw = parse_args()
    if not os.path.isfile(src):
        raise SystemExit("hero script not found: %s" % src)
    runpy.run_path(src, run_name="__main__")
    drop_studio()
    curves_to_meshes()
    flatten_materials()
    if raw:
        print("hero: raw (metres) export, bbox", bbox_meshes())
    else:
        sx, sy, sz = to_game_axes_and_scale(size)
        print("hero: scaled to the game footprint", size, "factors %.4f %.4f %.4f" % (sx, sy, sz))
    bpy.context.view_layer.update()
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    tris = 0
    for o in bpy.data.objects:
        if o.type == "MESH":
            dg = bpy.context.evaluated_depsgraph_get()
            me = o.evaluated_get(dg).to_mesh()
            me.calc_loop_triangles()
            tris += len(me.loop_triangles)
    bpy.ops.export_scene.gltf(filepath=out, export_format="GLB", export_apply=True,
                              export_yup=True, use_selection=False)
    mn, mx = bbox_meshes()
    print("hero: wrote %s  (%d tris)  bbox x %.3f..%.3f y %.3f..%.3f z %.3f..%.3f"
          % (out, tris, mn[0], mx[0], mn[1], mx[1], mn[2], mx[2]))


main()
