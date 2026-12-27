"""Export a hero (hand-authored, metres) car build script as a game-scale .glb the model viewer can open.

Run:  blender -b --factory-startup --python tools/models/hero/export_hero.py -- \
          tools/models/hero/taxi_xpress.py tools/models/hero/glb/car_051_hero.glb --length 1.0

The hero scripts (the five Gemini references in this folder, the port's `narzedzia/` builds) are authored in real
metres with procedural Principled-BSDF materials and a render studio.  This exporter:
  * runs the build script (`__main__`),
  * drops the studio (lights, cameras, the floor grid, the target empty, hidden Boolean cutters),
  * flattens every material to a plain Principled BSDF colour (glTF cannot carry the procedural node trees),
  * rotates the car to the game's axes (contract in docs-3d/models-kb/ai-car-manual/00-contracts-and-axes.md:
    +x = the car's right, +y = up from the ground line, -z = the nose; the hero scripts build front = -Y, Z up),
  * scales it to the car's cell length, keeping the reference's own proportions (`--length L`), or stretches it
    to an exact game footprint (`--size W H L`; default the Taxi Xpress 051 footprint 0.5625 x 0.53 x 1.0, see
    tools/specs/cars/car_spec_051.json) and exports the .glb.

The five references do not share the sprite's plan aspect (docs-3d/models-kb/13-hero-car-pipeline.md §1.1: G4
Bank Van is 31 % narrower for its length than its sprite, Taxi Xpress 25 %, Z-Type 20 %, Van 6 %, Truck Cab +3 %),
so `--size` squeezes a reference out of shape; `--length` is the export the hero viewer group uses.

No measured car model or audit reads the result: `tools/models/hero/glb/` is a separate viewer group and the game's
cars stay `assets/models/cars/car_NNN.glb` (tools/models/carsmith).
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
    # G4 Bank Van (tools/models/hero/g4_bank_van.py) — the mid of each procedural ramp
    "G$_Armor_Blue": ((0.033, 0.080, 0.150), 0.38, 0.45),
    "G$_Vault_Silver": ((0.38, 0.41, 0.45), 0.82, 0.36),
    "G$_Industrial_Chrome": ((0.62, 0.65, 0.68), 0.96, 0.21),
    "G$_Dark_Steel": ((0.048, 0.052, 0.058), 0.78, 0.46),
    "G$_Tire_Rubber": ((0.016, 0.016, 0.018), 0.0, 0.80),
    "G$_Ballistic_Glass": ((0.008, 0.016, 0.024), 0.15, 0.04),
    "G$_Mirror_Surface": ((0.85, 0.88, 0.90), 1.0, 0.02),
    "G$_Decal_White": ((0.68, 0.71, 0.74), 0.15, 0.38),
    "G$_Decal_Dollar": ((0.45, 0.44, 0.36), 0.75, 0.32),
    "G$_Headlight_White": ((0.90, 0.92, 0.95), 0.0, 0.12),
    "G$_Marker_Amber": ((0.85, 0.32, 0.02), 0.0, 0.12),
    "G$_Taillight_Red": ((0.65, 0.02, 0.02), 0.0, 0.12),
    # Truck Cab and Van share the GTA2_* prefix; a name both use is the average of the two scripts' values
    "GTA2_OrangePaint": ((0.65, 0.23, 0.08), 0.08, 0.46),
    "GTA2_ChassisSteel": ((0.11, 0.10, 0.09), 0.72, 0.50),
    "GTA2_BumperSteel": ((0.36, 0.38, 0.40), 0.86, 0.38),
    "GTA2_BrushedAluminum": ((0.58, 0.60, 0.62), 0.92, 0.32),
    "GTA2_PerforatedMuffler": ((0.38, 0.38, 0.40), 0.88, 0.40),
    "GTA2_BlackRubber": ((0.035, 0.036, 0.038), 0.05, 0.62),
    "GTA2_CabGlass": ((0.05, 0.07, 0.08), 0.15, 0.05),
    "GTA2_InteriorDark": ((0.08, 0.08, 0.085), 0.10, 0.72),
    "GTA2_Headlight": ((0.95, 0.92, 0.85), 0.0, 0.08),
    "GTA2_AmberLight": ((0.95, 0.42, 0.02), 0.0, 0.14),
    "GTA2_RedLight": ((0.80, 0.04, 0.04), 0.0, 0.14),
    "GTA2_AirHoseRed": ((0.65, 0.08, 0.08), 0.0, 0.42),
    "GTA2_AirHoseBlue": ((0.08, 0.25, 0.68), 0.0, 0.42),
    "GTA2_Body_Paint": ((0.062, 0.215, 0.170), 0.42, 0.23),
    "GTA2_Chrome": ((0.86, 0.88, 0.90), 1.0, 0.09),
    "GTA2_Steel_Rim": ((0.23, 0.25, 0.26), 0.85, 0.30),
    "GTA2_Rubber_Seal": ((0.015, 0.016, 0.017), 0.0, 0.72),
    "GTA2_Tire_Rubber": ((0.035, 0.036, 0.040), 0.0, 0.74),
    "GTA2_Dark_Trim": ((0.012, 0.013, 0.014), 0.15, 0.45),
    "GTA2_Chassis": ((0.018, 0.018, 0.020), 0.25, 0.65),
    "GTA2_Interior_Vinyl": ((0.032, 0.036, 0.035), 0.05, 0.58),
    "GTA2_Glass_Tinted": ((0.025, 0.045, 0.042), 0.0, 0.03),
    "GTA2_Glass_Clear": ((0.88, 0.93, 0.95), 0.0, 0.03),
    "GTA2_Headlight_Glow": ((1.00, 0.96, 0.86), 0.20, 0.15),
    "GTA2_Light_Amber": ((0.80, 0.22, 0.01), 0.0, 0.14),
    "GTA2_Light_Red": ((0.62, 0.015, 0.015), 0.0, 0.14),
    "GTA2_Light_Reverse": ((0.85, 0.88, 0.90), 0.10, 0.20),
    "GTA2_Mirror_Glass": ((0.92, 0.95, 0.96), 1.0, 0.01),
    # studio floors (dropped before export; kept so a stray floor material is not the grey fallback)
    "Studio_Floor_Mat": ((0.20, 0.20, 0.21), 0.0, 0.50),
    "GTA2_Studio_Floor": ((0.20, 0.20, 0.21), 0.0, 0.50),
    "GTA2_StudioFloor": ((0.05, 0.05, 0.055), 0.0, 0.45),
}
STUDIO_NAMES = ("Podloga_Studyjna", "Studio_Target", "Studio_Floor", "GTA2_Studio_Floor", "GTA2_StudioFloor")


def parse_args():
    argv = sys.argv
    rest = argv[argv.index("--") + 1:] if "--" in argv else []
    if len(rest) < 2:
        raise SystemExit("usage: ... -- <hero_script.py> <out.glb> [--length L | --size W H L] [--raw]")
    src, out = rest[0], rest[1]
    size = (0.5625, 0.53, 1.0)
    raw = "--raw" in rest
    length = None
    if "--size" in rest:
        i = rest.index("--size")
        size = tuple(float(v) for v in rest[i + 1:i + 4])
    if "--length" in rest:
        length = float(rest[rest.index("--length") + 1])
    return src, out, size, raw, length


def drop_studio():
    """Lights, cameras, the floor, the studio collections and the Boolean cutters (hidden helper solids: they carry
    no material and would otherwise export as an untextured band behind the wheels)."""
    for o in list(bpy.data.objects):
        studio_col = any("studio" in c.name.lower() for c in o.users_collection)
        if (o.type in ("LIGHT", "CAMERA") or o.name in STUDIO_NAMES or o.hide_render or studio_col or
                o.name.startswith("Cutter") or o.name.startswith("Helper_")):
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


def to_game_axes_and_scale(size, length=None):
    """Hero: front -Y, Z up, +X = the car's left.  Game glb: +x right, +y up, -z front; glTF export maps
    (x, y, z)_blender -> (x, z, -y)_gltf.  So rotate 180 degrees about Z (front -Y -> +Y -> glTF -z) and scale
    the length/width/height to the game footprint, or (`length`) uniformly to the cell length."""
    mn, mx = bbox_meshes()
    # after the 180-degree turn: x -> -x, y -> -y; the extents are the same mirrored, and the bbox width along x is
    # (mx[0] - mn[0]), the length along y is (mx[1] - mn[1]), the height along z is (mx[2] - mn[2]).
    w, l, h = (mx[0] - mn[0]), (mx[1] - mn[1]), (mx[2] - mn[2])
    if length is not None:
        s = length / max(l, 1e-6)
        sx = sy = sz = s
    else:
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
    src, out, size, raw, length = parse_args()
    if not os.path.isfile(src):
        raise SystemExit("hero script not found: %s" % src)
    # An empty scene: under --factory-startup the default Cube survives a script that does not clear the scene
    # (truck_cab.py), and it was exported as a stray 2 m box under the car, lifting the whole model 1 m.
    bpy.ops.wm.read_factory_settings(use_empty=True)
    runpy.run_path(src, run_name="__main__")
    drop_studio()
    curves_to_meshes()
    flatten_materials()
    if raw:
        print("hero: raw (metres) export, bbox", bbox_meshes())
    elif length is not None:
        sx, sy, sz = to_game_axes_and_scale(size, length=length)
        print("hero: uniform scale to the cell length %.4f (proportions kept), factor %.4f" % (length, sx))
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
