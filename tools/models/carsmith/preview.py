"""Contact sheet of car models in Blender, in their lacquer colours.

    python3 tools/models/carsmith/preview.py out.png build/carsmith/car_001.glb ... [--livery DIR] [--views f,s,r,t]
        [--size 480] [--open] [--clay]

--livery takes the folder `lacquer.py --sheets` wrote; without it the paint is a plain colour.
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))

BLENDER = r'''
import bpy, sys, json, math, struct
import numpy as np
from mathutils import Vector
job = json.loads(sys.argv[sys.argv.index("--") + 1])
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=job["glb"])
sc = bpy.context.scene
meshes = [o for o in sc.objects if o.type == "MESH"]
img = None
if job["sheet"]:
    raw = open(job["sheet"], "rb").read()
    w, h = struct.unpack("<II", raw[4:12])
    px = np.frombuffer(raw, np.uint8, w * h * 4, 12).reshape(h, w, 4)[::-1].astype(np.float32) / 255
    img = bpy.data.images.new("sheet", w, h)
    img.pixels.foreach_set(px.ravel())
    img.pack()
COL = {"emblem": (.9, .7, .05), "canvas": (.038, .051, .027), "paint": (.45, .10, .06), "glass": (.012, .015, .02), "trim": (.02, .02, .022), "chrome": (.75, .76, .78), "lamp_rear": (.5, .01, .01),
       "lamp": (.95, .88, .6), "tyre": (.018, .018, .02), "rim": (.55, .55, .57), "bumper": (.03, .03, .032), "beacon_red": (.8, .02, .02),
       "beacon_blue": (.02, .08, .8), "beacon_amber": (.9, .3, .02), "roofsign": (.95, .8, .4)}
for m in bpy.data.materials:
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    b = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(b.outputs[0], out.inputs[0])
    n = m.name
    key = next((k for k in ("emblem", "canvas", "lamp_rear", "beacon_red", "beacon_blue", "beacon_amber", "roofsign", "lamp", "glass", "trim", "chrome", "tyre", "bumper", "rim", "paint") if k in n), "paint")
    c = COL[key] if not job["clay"] else {"glass": (.03,.05,.08), "paint": (.6,.6,.6)}.get(key, COL[key])
    b.inputs["Base Color"].default_value = (*c, 1)
    if key == "emblem" and job["clay"]:     # the place for a gang's emblem is not part of the shape
        b.inputs["Alpha"].default_value = 0
    b.inputs["Roughness"].default_value = {"paint": .28, "canvas": .95, "glass": .05, "chrome": .12, "rim": .25, "lamp": .1, "lamp_rear": .15}.get(key, .6)
    b.inputs["Metallic"].default_value = {"chrome": 1, "rim": .8}.get(key, 0)
    if key == "paint":
        b.inputs["Coat Weight"].default_value = .6
    if key in ("lamp", "roofsign") or "beacon" in key:
        b.inputs["Emission Color"].default_value = (*c, 1); b.inputs["Emission Strength"].default_value = .35
    if img and not job["clay"] and key in ("paint", "glass"):
        t = nt.nodes.new("ShaderNodeTexImage"); t.image = img; t.extension = "EXTEND"
        uv = nt.nodes.new("ShaderNodeUVMap"); nt.links.new(uv.outputs[0], t.inputs[0])
        sep = nt.nodes.new("ShaderNodeSeparateXYZ"); nt.links.new(uv.outputs[0], sep.inputs[0])
        cmp = nt.nodes.new("ShaderNodeMath"); cmp.operation = "GREATER_THAN"; cmp.inputs[1].default_value = -.5
        nt.links.new(sep.outputs[0], cmp.inputs[0])
        mix = nt.nodes.new("ShaderNodeMix"); mix.data_type = "RGBA"
        nt.links.new(cmp.outputs[0], mix.inputs[0]); mix.inputs[6].default_value = (*c, 1)
        nt.links.new(t.outputs[0], mix.inputs[7]); nt.links.new(mix.outputs[2], b.inputs["Base Color"])
for m in bpy.data.materials:        # build.py --damaged: the tone of the dents
    if m.node_tree and not any(k in m.name for k in ("glass", "lamp")) and any("Color" in o.data.color_attributes or len(o.data.color_attributes) for o in meshes):
        nt = m.node_tree; b = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"); s = b.inputs["Base Color"]
        at = nt.nodes.new("ShaderNodeVertexColor"); at.layer_name = meshes[0].data.color_attributes[0].name
        mix = nt.nodes.new("ShaderNodeMix"); mix.data_type = "RGBA"; mix.blend_type = "MULTIPLY"; mix.inputs[0].default_value = 1
        if s.is_linked: nt.links.new(s.links[0].from_socket, mix.inputs[6])
        else: mix.inputs[6].default_value = s.default_value
        nt.links.new(at.outputs[0], mix.inputs[7]); nt.links.new(mix.outputs[2], s)
if job["open"]:
    # Swing the doors the way the renderer does: about the panel's own front (or rear) outer edge.
    for o in meshes:
        me = o.data
        co = np.empty(len(me.vertices) * 3); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3)
        groups = {}
        for p in me.polygons:
            n = me.materials[p.material_index].name
            if "door_" in n:
                groups.setdefault(n.split("door_")[1][:2], (set(), set()))
                groups[n.split("door_")[1][:2]][0].update(p.vertices); groups[n.split("door_")[1][:2]][1].add(me.materials[p.material_index])
        for k, (vs, ms) in groups.items():
            vs = np.array(sorted(vs)); c = co[vs]
            ex = {}
            for m in ms:
                ex.update({q: m[q] for q in m.keys() if isinstance(m[q], (str, float, int))})
            s = 1 if abs(c[:, 0].max()) > abs(c[:, 0].min()) else -1
            hx = c[:, 0].max() if s > 0 else c[:, 0].min()
            hy = c[:, 1].min() if ex.get("hinge") == "rear" else c[:, 1].max()
            a = math.radians(ex.get("angle", 70)) * (1 if ex.get("hinge") != "rear" else -1) * s
            if ex.get("motion") == "slide": c[:, 1] -= ex.get("slide", 0); c[:, 0] += .02 * s
            elif ex.get("swing") == "up":
                hz = c[:, 2].max(); a = math.radians(ex.get("angle", 74)) * s; x, z = c[:, 0].copy(), c[:, 2] - hz; hx2 = s * ex["hinge_x"] if "hinge_x" in ex else hx
                x -= hx2; c[:, 0] = hx2 + x * math.cos(a) - z * math.sin(a); c[:, 2] = hz + x * math.sin(a) + z * math.cos(a)
            else:
                x, y = c[:, 0] - hx, c[:, 1] - hy
                c[:, 0] = hx + x * math.cos(a) - y * math.sin(a); c[:, 1] = hy + x * math.sin(a) + y * math.cos(a)
            co[vs] = c
        me.vertices.foreach_set("co", co.ravel()); me.update()
pts = np.array([o.matrix_world @ v.co for o in meshes for v in o.data.vertices])
mn, mx = pts.min(0), pts.max(0)
ctr = Vector((mn + mx) / 2); ext = float((mx - mn).max())
world = bpy.data.worlds.new("w"); sc.world = world; world.use_nodes = True
nt = world.node_tree; bg = nt.nodes["Background"]
tc = nt.nodes.new("ShaderNodeTexCoord"); sp = nt.nodes.new("ShaderNodeSeparateXYZ"); cr = nt.nodes.new("ShaderNodeValToRGB")
nt.links.new(tc.outputs["Generated"], sp.inputs[0]); nt.links.new(sp.outputs[2], cr.inputs[0]); nt.links.new(cr.outputs[0], bg.inputs[0])
cr.color_ramp.elements[0].position = .0; cr.color_ramp.elements[0].color = (.20, .19, .18, 1)
cr.color_ramp.elements[1].position = .55; cr.color_ramp.elements[1].color = (.95, 1.0, 1.1, 1)
e = cr.color_ramp.elements.new(.03); e.color = (.62, .66, .72, 1)
bg.inputs[1].default_value = .75
sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN")); sc.collection.objects.link(sun)
sun.data.energy = 3; sun.data.angle = .1; sun.rotation_euler = (math.radians(48), 0, math.radians(-150))
bpy.ops.mesh.primitive_plane_add(size=40, location=(0, 0, 0)); fl = bpy.context.object
fm = bpy.data.materials.new("floor"); fm.use_nodes = True; fm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.22, .23, .25, 1); fm.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = .9
fl.data.materials.append(fm)
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); sc.collection.objects.link(cam); sc.camera = cam
sc.render.engine = "CYCLES"; sc.cycles.samples = job["samples"]; sc.cycles.use_denoising = True; sc.cycles.device = "CPU"
sc.render.threads_mode = "FIXED"; sc.render.threads = job["threads"]
sc.view_settings.view_transform = "Standard"
V = {"f": (215, 20), "s": (180, 4), "r": (35, 22), "t": (180, 89.9), "n": (270, 6), "b": (90, 8), "g": (235, 38), "l": (150, 12)}
for i, v in enumerate(job["views"]):
    yaw, pitch = V[v]; yaw, pitch = math.radians(yaw), math.radians(pitch)
    # Blender y = -z of the model: the nose looks to +y.
    yaw = -yaw
    d = Vector((math.cos(yaw) * math.cos(pitch), math.sin(yaw) * math.cos(pitch), math.sin(pitch)))
    ortho = v in "tsnb"
    cam.data.type = "ORTHO" if ortho else "PERSP"
    cam.data.ortho_scale = ext * (1.06 if v in "ts" else .78); cam.data.lens = 70
    sc.render.resolution_x = job["size"]; sc.render.resolution_y = int(job["size"] * .62)
    cam.location = ctr + d * ext * (2.05 if not ortho else 4)
    q = d.to_track_quat("Z", "Y")
    cam.rotation_euler = q.to_euler()
    if v == "t":
        cam.rotation_euler = (0, 0, math.radians(90))
    sc.render.filepath = "%s_%d.png" % (job["out"], i)
    bpy.ops.render.render(write_still=True)
'''


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("out")
    ap.add_argument("glb", nargs="+")
    ap.add_argument("--livery", default="")
    ap.add_argument("--views", default="f,s,r,t")
    ap.add_argument("--size", type=int, default=480)
    ap.add_argument("--samples", type=int, default=16)
    ap.add_argument("--cols", type=int, default=0)
    ap.add_argument("--open", action="store_true")
    ap.add_argument("--clay", action="store_true")
    ap.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 4) // 4))
    a = ap.parse_args()
    from PIL import Image, ImageDraw
    views = a.views.split(",")
    with tempfile.TemporaryDirectory() as tmp:
        script = os.path.join(tmp, "render.py")
        open(script, "w").write(BLENDER)

        def one(k):
            glb = a.glb[k]
            num = os.path.splitext(os.path.basename(glb))[0].split("_")[1]
            sheet = ""
            if a.livery:
                sprite = json.load(open(os.path.join(ROOT, "tools/specs/cars/car_spec_%s.json" % num)))["sprite"]
                p = os.path.join(os.path.abspath(a.livery), "livery_%d.rgba" % sprite)
                sheet = p if os.path.isfile(p) else ""
            job = {"glb": os.path.abspath(glb), "out": os.path.join(tmp, "v%d" % k), "sheet": sheet, "views": views, "size": a.size,
                   "samples": a.samples, "open": a.open, "clay": a.clay, "threads": 4}
            r = subprocess.run(["blender", "-b", "--factory-startup", "--python-exit-code", "1", "--python", script, "--", json.dumps(job)],
                               capture_output=True, text=True)
            if r.returncode:
                sys.stderr.write(r.stdout[-1500:] + r.stderr[-1500:])
                raise SystemExit("render failed: " + glb)
        with ThreadPoolExecutor(a.jobs) as pool:
            list(pool.map(one, range(len(a.glb))))
        cols = a.cols or len(views)
        h = int(a.size * .62)
        n = len(a.glb) * len(views)
        sheet = Image.new("RGB", (cols * a.size, (n + cols - 1) // cols * h))
        for k, glb in enumerate(a.glb):
            for i in range(len(views)):
                c = k * len(views) + i
                im = Image.open(os.path.join(tmp, "v%d_%d.png" % (k, i))).convert("RGB")
                if i == 0:
                    ImageDraw.Draw(im).text((6, 4), os.path.basename(glb), fill=(255, 255, 255))
                sheet.paste(im, (c % cols * a.size, c // cols * h))
        sheet.save(a.out)


if __name__ == "__main__":
    main()
