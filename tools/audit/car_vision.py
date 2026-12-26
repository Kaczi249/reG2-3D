"""How close is a car model to its spec/sprite? Renders the orthographic side view in Blender and compares
the silhouette's station profile with car_spec_NNN.json (and, with --sprite, the sprite's silhouette).

    python3 tools/audit/car_vision.py --only car_035 [--sprite sprites/car_035.png] [--out /tmp/car35.png]
    python3 tools/audit/car_vision.py --only 35,86

Runs Blender headless on the built GLB (assets/models/cars/car_NNN.glb; --inscene builds from the generator
instead). Prints JSON per car: the rendered side silhouette (art_px, aspect, model_profile = half width per station
as a share of the art width). With --sprite it also reports profile_delta_pct (mean |model - sprite| per
station, % of the art width), score = 100 - 2*delta, both aspects and the size delta - the number to move.
"""
import argparse
import json
import os
import subprocess
import struct
import sys
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
BLENDER_SCRIPT = r'''
import bpy, sys
args = sys.argv[sys.argv.index("--") + 1:]
glb, spec_path, out = args[0], args[1], args[2]
spec = __import__("json").load(open(spec_path))
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=glb)
obs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
lo = [min((o.matrix_world @ v.co)[i] for o in obs for v in o.data.vertices) for i in range(3)]
hi = [max((o.matrix_world @ v.co)[i] for o in obs for v in o.data.vertices) for i in range(3)]
sc = bpy.context.scene
cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam")); sc.collection.objects.link(cam)
cam.data.type = "ORTHO"; cam.data.ortho_scale = max(hi[1] - lo[1], hi[2] - lo[2]) * 1.04
cy, cz = (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2
cam.location = (hi[0] + 5.0, cy, cz)
cam.rotation_euler = (1.5707963, 0.0, 1.5707963)
sc.camera = cam
sc.render.engine = "BLENDER_WORKBENCH"
sc.render.film_transparent = True
sc.render.resolution_x = 256; sc.render.resolution_y = 256
sc.render.image_settings.file_format = "PNG"; sc.render.image_settings.color_mode = "RGBA"
sc.render.filepath = out
bpy.ops.render.render(write_still=True)
'''


def _read_png_rgba(path):
    data = open(path, "rb").read()
    pos, chunks, idat, w, h, ctype = 8, [], b"", 0, 0, 0
    while pos < len(data):
        length, tag = struct.unpack(">I4s", data[pos:pos + 8]); body = data[pos + 8:pos + 8 + length]; pos += 12 + length
        if tag == b"IHDR":
            w, h, depth, ctype = struct.unpack(">IIBB", body[:10])
        elif tag == b"IDAT":
            idat += body
    raw = zlib.decompress(idat)
    bpp = {6: 4, 2: 3}.get(ctype, 4)
    stride = w * bpp; rows = []; prev = bytearray(stride)
    for y in range(h):
        f = raw[y * (stride + 1)]; line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0; b = prev[i]; c = prev[i - bpp] if i >= bpp else 0
            if f == 1: line[i] = (line[i] + a) & 255
            elif f == 2: line[i] = (line[i] + b) & 255
            elif f == 3: line[i] = (line[i] + ((a + b) >> 1)) & 255
            elif f == 4:
                pa = abs(b - c); pb = abs(a - c); pc = abs(a + b - 2 * c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(bytes(line)); prev = line
    return w, h, bpp, rows


def _mask(path, alpha_mode=True, tolerance=0.08):
    w, h, bpp, rows = _read_png_rgba(path)
    out = []
    for line in rows:
        row = []
        if alpha_mode and bpp == 4:
            row = [line[i * 4 + 3] > 128 for i in range(w)]
        else:
            corner = [line[0], line[1], line[2]] if bpp >= 3 else [line[0]] * 3
            for i in range(w):
                px = line[i * bpp:i * bpp + 3]
                row.append(max(abs(px[k] / 255.0 - corner[k] / 255.0) for k in range(3)) > tolerance)
        out.append(row)
    return w, h, out, rows


def _bbox(mask, w, h):
    ys = [y for y in range(h) if any(mask[y])]
    xs = [x for x in range(w) if any(mask[y][x] for y in range(h))]
    return (min(xs), min(ys), max(xs) + 1, max(ys) + 1) if xs and ys else None


def _profile(mask, box, stations):
    x0, y0, x1, y1 = box
    art_w, art_h = x1 - x0, y1 - y0
    prof = []
    for i in range(stations):
        row = y0 + int(round(i * (art_h - 1) / (stations - 1)))
        cols = [x for x in range(x0, x1) if mask[row][x]]
        half = ((max(cols) - min(cols) + 1) / 2.0) if cols else 0.0
        prof.append(round(half / max(1, art_w), 4))
    return prof, art_w, art_h


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--only", required=True, help="car numbers or names, e.g. 35 or car_035,car_086")
    ap.add_argument("--sprite", default="", help="optional sprite image for the silhouette IoU")
    ap.add_argument("--out", default="", help="where to write the render (default /tmp/car_vision_NNN.png)")
    ap.add_argument("--stations", type=int, default=12)
    args = ap.parse_args()
    numbers = []
    for part in args.only.split(","):
        part = part.strip().replace("car_", "")
        if part.isdigit(): numbers.append(part.zfill(3))
    results = {}
    for number in numbers:
        spec_path = os.path.join(ROOT, "assets/specs/cars/car_spec_%s.json" % number)
        glb = os.path.join(ROOT, "assets/models/cars/car_%s.glb" % number)
        out = args.out or "/tmp/car_vision_%s.png" % number
        if not os.path.isfile(spec_path) or not os.path.isfile(glb):
            results[number] = {"error": "missing spec or glb"}; continue
        script = "/tmp/reg2_car_vision_%s.py" % number
        open(script, "w").write(BLENDER_SCRIPT)
        r = subprocess.run(["blender", "-b", "--factory-startup", "--python-exit-code", "1", "--python", script, "--", glb, spec_path, out],
                           capture_output=True, text=True)
        if r.returncode != 0 or not os.path.isfile(out):
            results[number] = {"error": (r.stderr or r.stdout)[-300:]}; continue
        w, h, mask, _rows = _mask(out, alpha_mode=True)
        box = _bbox(mask, w, h)
        if box is None:
            results[number] = {"error": "empty render"}; continue
        model_profile, art_w, art_h = _profile(mask, box, args.stations)
        spec = json.load(open(spec_path))
        entry = {"render": out, "art_px": [art_w, art_h], "aspect": round(art_w / max(1, art_h), 3),
                 "model_profile": model_profile,
                 "spec_plan_half_widths_px": spec.get("station_half_widths_px") or []}
        if args.sprite and os.path.isfile(args.sprite):
            sw, sh, smask, _ = _mask(args.sprite, alpha_mode=False)
            sbox = _bbox(smask, sw, sh)
            if sbox:
                s_prof, s_w, s_h = _profile(smask, sbox, args.stations)
                d = [abs(a - b) * 100 for a, b in zip(model_profile, s_prof)]
                entry["profile_delta_pct"] = round(sum(d) / len(d), 1)
                entry["score"] = round(max(0.0, 100.0 - entry["profile_delta_pct"] * 2.0), 1)
                entry["sprite_aspect"] = round(s_w / max(1, s_h), 3)
                entry["model_aspect"] = round(art_w / max(1, art_h), 3)
        results[number] = entry
    print(json.dumps(results, indent=1))


if __name__ == "__main__":
    main()
