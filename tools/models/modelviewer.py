#!/usr/bin/env python3
"""Interactive 3D model (GLB) viewer with no external dependencies.

Run:

    python3 tools/models/modelviewer.py
    python3 tools/models/modelviewer.py --port 8765 --no-open

The HTTP server serves a page with a self-contained WebGL mini renderer (plain JS, no CDN) plus the files under
`assets/models`. In the browser: a searchable model list, orbit/zoom/pan, a grid of every model in a group, a
wireframe mode, paint colours, an NPC height marker (the ped model scaled to ~0.36 units, the height a character
stands at in the street) and an outline of the car sprite's plan.
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import _gamedata
import argparse
import json
import os
import struct
import sys
import threading
import time
import urllib.parse
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))  # the reG2-3D folder
DEFAULT_MODELS = os.path.join(ROOT, "assets", "models")
DEFAULT_SPECS = os.path.join(ROOT, "tools", "specs")
PIXELS_PER_CELL = 64.0
NPC_HEIGHT = 0.359  # 0.422 model ped height * 0.85 look scale used by frame3d.cpp

# The models come from the repository's source tree (`assets/models`), never from a built release copy: a model is
# edited in assets and the release trees are only build outputs.
MODEL_ROOT = os.path.join(ROOT, "assets", "models")


def game_data_roots():
    """The reG2 game folders: environment overrides (`$GTA2_DIR`, `$RECOMPLAUNCHER_DATA`, `$REG2_3D_ADDONS`)
    and the per-user folder the first-start setup installs into; no folder next to the repository is assumed."""
    roots = []
    for name in ("REG2_3D_ADDONS",):
        value = os.environ.get(name)
        if value:
            roots.append(value)
    roots.extend(_gamedata.game_roots())
    for release in ("release-linux", "release-windows"):
        roots.append(os.path.join(ROOT, "release", release))
    seen = set()
    out = []
    for root in roots:
        for candidate in (root, os.path.join(root, "data")):
            path = os.path.abspath(candidate)
            if path not in seen:
                seen.add(path)
                out.append(path)
    return out


def atlas_roots():
    """Folders that may hold the sprite atlas packed from the game's own dump (`car_body.json` + its pages): the
    reG2 install/data folders first (`<data>/addons/atlases`, `<data>/atlases`, `<reG2>/addons/atlases`, ...), then
    the source tree and the temporary dump folders."""
    folders = []
    for root in game_data_roots():
        folders += [
            os.path.join(root, "addons", "atlases"),
            os.path.join(root, "atlases"),
            os.path.join(root, "assets", "atlases"),
            root,
        ]
    folders += [os.path.join(ROOT, "assets", "atlases"), "/tmp/atlases"]
    seen = set()
    out = []
    for path in folders:
        if path not in seen:
            seen.add(path)
            out.append(path)
    return out

GROUP_LABELS = [
    ("cars", "Cars"),
    ("peds", "Peds"),
    ("vegetation", "Vegetation"),
    ("objects", "Objects"),
    ("weapons", "Weapons"),
]


def first_existing(candidates, probe):
    """The first candidate path that passes `probe`, or None."""
    for path in candidates:
        if probe(path):
            return os.path.abspath(path)
    return None


def default_models_root():
    return os.path.abspath(MODEL_ROOT)


def find_atlas(folder=None):
    """The folder of the sprite atlas packed from the game's own dump (`car_body.json` + its pages)."""
    if folder:
        folder = os.path.abspath(folder)
        return folder if os.path.isfile(os.path.join(folder, "car_body.json")) else None
    return first_existing(atlas_roots(), lambda path: os.path.isfile(os.path.join(path, "car_body.json")))


def load_sprites(folder):
    """sprite index -> the sprite's RGBA art, read from the atlas of the game's own sprites (tools/atlas/atlas.py)."""
    if not folder:
        return {}
    try:
        import atlas as atlas_tool
        return atlas_tool.load_atlas(folder)
    except Exception as error:  # a broken atlas must not stop the viewer: it only loses the sprite card
        print("model viewer: cannot read the sprite atlas in %s: %s" % (folder, error))
        return {}


def sprite_png(image, scale=4):
    """The sprite art as a PNG at `scale` times its own pixels (nearest, so the art stays square) for the page.
    The canvas margins and the drop shadow are cropped off the same way the car tools crop the art (`art_box`)."""
    if image is None:
        return None
    import io
    import atlas as atlas_tool
    from PIL import Image
    art, _w, _h = atlas_tool.art_box(image)
    out = art.resize((max(1, art.width) * scale, max(1, art.height) * scale), Image.NEAREST)
    buffer = io.BytesIO()
    out.save(buffer, format="PNG")
    return buffer.getvalue()


def glb_json(path):
    """Return (gltf_json, bin_offset) from a .glb, or (None, 0)."""
    with open(path, "rb") as handle:
        data = handle.read()
    if data[:4] != b"glTF":
        return None, 0
    offset = 12
    while offset + 8 <= len(data):
        length, kind = struct.unpack("<II", data[offset:offset + 8])
        if kind == 0x4E4F534A:
            return json.loads(data[offset + 8:offset + 8 + length]), 0
        offset += 8 + length
    return None, 0


def glb_info(path):
    """Bounds, triangle count and material names without decoding the binary chunk."""
    gltf, _bin = glb_json(path)
    if not gltf:
        return None
    mn = [1e9, 1e9, 1e9]
    mx = [-1e9, -1e9, -1e9]
    triangles = 0
    materials = []
    for mesh in gltf.get("meshes", []):
        for prim in mesh.get("primitives", []):
            pos = prim.get("attributes", {}).get("POSITION")
            if pos is not None and pos < len(gltf.get("accessors", [])):
                acc = gltf["accessors"][pos]
                if "min" in acc and "max" in acc:
                    for i in range(3):
                        mn[i] = min(mn[i], acc["min"][i])
                        mx[i] = max(mx[i], acc["max"][i])
            indices = prim.get("indices")
            if indices is not None and indices < len(gltf.get("accessors", [])):
                triangles += int(gltf["accessors"][indices]["count"]) // 3
            elif pos is not None:
                triangles += int(gltf["accessors"][pos]["count"]) // 3
            mat_index = prim.get("material")
            if mat_index is not None and mat_index < len(gltf.get("materials", [])):
                name = gltf["materials"][mat_index].get("name", "")
                if name and name not in materials:
                    materials.append(name)
    if mn[0] > mx[0]:
        return None
    return {"min": mn, "max": mx, "tris": triangles, "materials": materials}


def load_car_specs(specs_root):
    """Map `car_000` -> (name, type, style, sprite_width, sprite_length, profile_height)."""
    out = {}
    folder = os.path.join(specs_root, "cars")
    if not os.path.isdir(folder):
        return out
    for name in os.listdir(folder):
        if not (name.startswith("car_spec_") and name.endswith(".json")):
            continue
        try:
            with open(os.path.join(folder, name), "r", encoding="utf-8") as handle:
                spec = json.load(handle)
        except (OSError, ValueError):
            continue
        number = name[len("car_spec_"):-len(".json")]
        model_id = "car_" + number
        size_px = spec.get("size_px") or [0, 0]
        profile = spec.get("profile") or {}
        out[model_id] = {
            "name": spec.get("name") or model_id,
            "type": spec.get("type") or "",
            "style": spec.get("style") or "",
            "sprite": [float(size_px[0]) / PIXELS_PER_CELL, float(size_px[1]) / PIXELS_PER_CELL],
            "sprite_index": spec.get("sprite"),
            "profile_height": float(profile.get("height") or 0.0),
        }
    return out


def group_folders(models_root):
    """Every folder of the models tree that holds .glb files, the named groups first: a folder the table does not
    know (weapons, or a new one the builders add) is still listed instead of being dropped."""
    labels = dict(GROUP_LABELS)
    order = {name: index for index, (name, _label) in enumerate(GROUP_LABELS)}
    found = []
    for name in sorted(os.listdir(models_root)):
        folder = os.path.join(models_root, name)
        if not os.path.isdir(folder):
            continue
        if not any(entry.lower().endswith(".glb") for entry in os.listdir(folder)):
            continue
        found.append((name, labels.get(name, name.replace("_", " ").capitalize())))
    found.sort(key=lambda item: (order.get(item[0], len(order)), item[0]))
    return found


def livery_roots():
    """Folders that may hold the runtime livery sheets (tools/models/carsmith/lacquer.py --sheets writes `livery_<sprite>.rgba`):
    `$REG2_3D_LIVERY`, the per-user reG2 folder's `livery`, the release folders, assets/livery and /tmp/reg2-livery."""
    roots = []
    value = os.environ.get("REG2_3D_LIVERY")
    if value:
        roots.append(value)
    for base in _gamedata.per_user_game_dirs():
        roots.append(os.path.join(base, "livery"))
    roots += [os.path.join(ROOT, "release", "release-linux", "livery"),
              os.path.join(ROOT, "release", "release-windows", "livery"),
              os.path.join(ROOT, "assets", "livery"), "/tmp/reg2-livery"]
    out, seen = [], set()
    for root in roots:
        path = os.path.abspath(root)
        if path not in seen:
            seen.add(path)
            out.append(path)
    return out


def find_livery(folder=None):
    """The folder of the dumped runtime livery sheets: the one asked for, or the first of livery_roots() holding
    `livery_<sprite>.rgba` files. None where none was dumped."""
    candidates = [os.path.abspath(folder)] if folder else livery_roots()
    for path in candidates:
        if os.path.isdir(path) and any(name.startswith("livery_") and name.endswith(".rgba")
                                       for name in os.listdir(path)):
            return path
    return os.path.abspath(folder) if folder else None


def load_livery(folder):
    """sprite index -> the sheet's file name in `folder` (`livery_<sprite>.rgba`, or a `livery.json` manifest
    {"<sprite>": "<file>"} beside them)."""
    sheets = {}
    if not folder or not os.path.isdir(folder):
        return sheets
    manifest = os.path.join(folder, "livery.json")
    if os.path.isfile(manifest):
        try:
            with open(manifest, "r", encoding="utf-8") as handle:
                data = json.load(handle)
            for key, name in data.items():
                if str(key).isdigit() and os.path.isfile(os.path.join(folder, str(name))):
                    sheets[int(key)] = str(name)
        except (OSError, ValueError):
            pass
    for name in os.listdir(folder):
        if name.startswith("livery_") and name.endswith(".rgba"):
            stem = name[len("livery_"):-len(".rgba")].split("_")[0]
            if stem.isdigit():
                sheets.setdefault(int(stem), name)
    return sheets


def build_catalog(models_root, specs_root, sprite_indices=None):
    car_specs = load_car_specs(specs_root)
    sprite_indices = sprite_indices or set()
    groups = []
    models = []
    for group, label in group_folders(models_root):
        folder = os.path.join(models_root, group)
        items = []
        for filename in sorted(os.listdir(folder)):
            if not filename.endswith(".glb"):
                continue
            path = os.path.join(folder, filename)
            info = glb_info(path)
            if not info:
                continue
            model_id = os.path.splitext(filename)[0]
            size = [info["max"][i] - info["min"][i] for i in range(3)]
            if group == "cars" and model_id in car_specs:
                spec = car_specs[model_id]
                display = spec["name"]
                bits = [spec["type"], spec["style"]] if spec["style"] else [spec["type"]]
                sub = " · ".join(bit for bit in bits if bit)
                entry = {
                    "id": group + "/" + model_id,
                    "group": group,
                    "file": group + "/" + filename,
                    "number": int(model_id.split("_")[-1]) if model_id.split("_")[-1].isdigit() else 0,
                    "name": display,
                    "sub": sub,
                    "type": spec["type"],
                    "style": spec["style"],
                    "tris": info["tris"],
                    "size": size,
                    "min": info["min"],
                    "max": info["max"],
                    "sprite": spec["sprite"],
                    "spriteIndex": spec.get("sprite_index"),
                    "spriteImage": ("/sprite/%s/%s.png" % (group, model_id)
                                    if spec.get("sprite_index") in sprite_indices else None),
                }
            else:
                entry = {
                    "id": group + "/" + model_id,
                    "group": group,
                    "file": group + "/" + filename,
                    "number": int(model_id.split("_")[-1]) if model_id.split("_")[-1].isdigit() else 0,
                    "name": model_id,
                    "sub": group,
                    "type": group,
                    "style": "",
                    "tris": info["tris"],
                    "size": size,
                    "min": info["min"],
                    "max": info["max"],
                    "sprite": None,
                    "spriteIndex": None,
                    "spriteImage": None,
                }
            items.append(entry)
        items.sort(key=lambda item: (item["number"], item["name"]))
        if items:
            groups.append({"id": group, "label": label, "count": len(items)})
            models.extend(items)
    return {"groups": groups, "models": models, "npcHeight": NPC_HEIGHT}


HTML_PAGE = r'''<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>reG2-3D — model viewer</title>
<style>
  :root { color-scheme: dark; --bg:#111419; --panel:#181d25; --line:#2a323e; --text:#e6ebf2; --muted:#8d98a8; --accent:#ffb347; }
  * { box-sizing: border-box; }
  html, body { margin:0; height:100%; overflow:hidden; background:var(--bg); color:var(--text);
               font-family: ui-sans-serif, system-ui, "Segoe UI", Roboto, sans-serif; }
  #app { display:flex; height:100%; }
  #side { width:310px; min-width:240px; background:var(--panel); border-right:1px solid var(--line);
          display:flex; flex-direction:column; }
  #side h1 { font-size:14px; letter-spacing:.06em; margin:0; padding:14px 14px 10px; font-weight:700; }
  #side h1 span { color:var(--accent); }
  #groups { display:flex; flex-wrap:wrap; gap:6px; padding:0 12px 10px; }
  .chip { background:#222a35; border:1px solid var(--line); color:var(--muted); border-radius:999px;
          padding:4px 9px; font-size:12px; cursor:pointer; }
  .chip.active { color:#111; background:var(--accent); border-color:var(--accent); font-weight:600; }
  #search { margin:0 12px 8px; padding:8px 10px; border-radius:7px; border:1px solid var(--line);
            background:#131820; color:var(--text); outline:none; font-size:13px; }
  #search:focus { border-color:var(--accent); }
  #list { flex:1; overflow:auto; padding:0 8px 10px; }
  .item { padding:7px 9px; border-radius:7px; cursor:pointer; border:1px solid transparent; }
  .item:hover { background:#202732; }
  .item.active { background:#2a2417; border-color:#6e5522; }
  .item .name { font-size:13px; font-weight:600; }
  .item .meta { font-size:11px; color:var(--muted); margin-top:2px; white-space:nowrap; overflow:hidden; text-overflow:ellipsis; }
  #main { flex:1; position:relative; min-width:0; }
  canvas { display:block; width:100%; height:100%; touch-action:none; cursor:grab; }
  canvas:active { cursor:grabbing; }
  #info { position:absolute; left:14px; top:14px; max-width:min(430px, calc(100% - 28px));
          background:rgba(18,22,28,.86); border:1px solid var(--line); border-radius:10px; padding:10px 13px;
          backdrop-filter: blur(6px); pointer-events:none; }
  #info .title { font-size:17px; font-weight:700; }
  #info .sub { color:var(--accent); font-size:12px; text-transform:uppercase; letter-spacing:.06em; margin-top:2px; }
  #info .stats { font-size:12px; color:var(--muted); margin-top:7px; line-height:1.55; }
  #info .stats b { color:var(--text); font-weight:600; }
  #spritebox { display:none; align-items:flex-end; gap:9px; margin-top:9px; }
  #spritebox img { height:118px; width:auto; image-rendering:pixelated; background:#0c0f14;
                   border:1px solid var(--line); border-radius:6px; }
  #spritebox .cap { font-size:11px; color:var(--muted); line-height:1.4; }
  #toolbar { position:absolute; right:14px; top:14px; display:flex; flex-wrap:wrap; gap:7px; justify-content:flex-end; max-width:60%; }
  .btn { background:rgba(28,34,44,.9); border:1px solid var(--line); color:var(--text); border-radius:7px;
         padding:7px 10px; font-size:12px; cursor:pointer; }
  .btn:hover { border-color:#4a5668; }
  .btn.on { background:#33290f; border-color:var(--accent); color:var(--accent); }
  #paint { position:absolute; right:14px; bottom:46px; display:flex; gap:6px; align-items:center;
           background:rgba(18,22,28,.86); border:1px solid var(--line); border-radius:10px; padding:7px 9px; }
  #paint .label { font-size:11px; color:var(--muted); margin-right:2px; }
  .swatch { width:19px; height:19px; border-radius:50%; border:2px solid #39414d; cursor:pointer; padding:0; }
  .swatch.on { border-color:#fff; }
  #hint { position:absolute; left:14px; bottom:14px; font-size:11px; color:#8d98a8;
          background:rgba(18,22,28,.72); padding:5px 9px; border-radius:6px; pointer-events:none; }
  #loading { position:absolute; inset:0; display:none; align-items:center; justify-content:center;
             background:rgba(10,12,16,.55); font-size:14px; color:var(--text); pointer-events:none; }
  #error { position:absolute; left:50%; top:50%; transform:translate(-50%,-50%); background:#3b1d1d;
           border:1px solid #8b3a3a; padding:12px 16px; border-radius:8px; display:none; max-width:70%; }
  @media (max-width:760px) { #side { width:230px; } #info { display:none; } }
</style>
</head>
<body>
<div id="app">
  <aside id="side">
    <h1>reG2<span>-3D</span> · model viewer</h1>
    <div id="groups"></div>
    <input id="search" type="search" placeholder="Search model / type…" autocomplete="off">
    <div id="list"></div>
  </aside>
  <main id="main">
    <canvas id="view"></canvas>
    <div id="info"><div class="title">—</div><div class="sub"></div><div class="stats"></div>
      <div id="spritebox"><img id="spriteimg" alt="game sprite"><div class="cap">game sprite<br>(original art)</div></div>
    </div>
    <div id="toolbar">
      <button class="btn" id="btnGrid" title="Grid of every model in the group (G)">Grid</button>
      <button class="btn" id="btnAuto" title="Automatic rotation (A)">Auto</button>
      <button class="btn" id="btnWire" title="Wireframe (W)">Wire</button>
      <button class="btn" id="btnNpc" title="NPC figure beside the model (N)">NPC</button>
      <button class="btn" id="btnSprite" title="Sprite plan outline (S)">Sprite</button>
      <button class="btn" id="btnLivery" title="Livery sheet dumped from the running game (L)">Livery</button>
      <button class="btn" id="btnDoors" title="Open the doors (D)">Doors</button>
      <button class="btn" id="btnReset" title="Reset the camera (R)">Reset</button>
    </div>
    <div id="paint"><span class="label">Paint</span></div>
    <div id="hint">LMB rotate · RMB / Shift pan · wheel zoom · double click reset · ←/→ previous/next · D doors · L livery</div>
    <div id="loading">Loading…</div>
    <div id="error"></div>
  </main>
</div>
<script>
'use strict';

// ---------- small vector / matrix helpers ----------
const V3 = {
  sub: (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]],
  add: (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]],
  cross: (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]],
  dot: (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2],
  len: (a) => Math.hypot(a[0], a[1], a[2]),
  norm: (a) => { const l = Math.hypot(a[0], a[1], a[2]) || 1; return [a[0] / l, a[1] / l, a[2] / l]; },
};
const M4 = {
  identity() { return [1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1]; },
  mul(a, b) {
    const o = new Array(16);
    for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++)
      o[c * 4 + r] = a[r] * b[c * 4] + a[4 + r] * b[c * 4 + 1] + a[8 + r] * b[c * 4 + 2] + a[12 + r] * b[c * 4 + 3];
    return o;
  },
  translate(x, y, z) { const m = M4.identity(); m[12] = x; m[13] = y; m[14] = z; return m; },
  scale(s) { const m = M4.identity(); m[0] = m[5] = m[10] = s; return m; },
  scale3(x, y, z) { const m = M4.identity(); m[0] = x; m[5] = y; m[10] = z; return m; },
  perspective(fovy, aspect, near, far) {
    const f = 1 / Math.tan(fovy / 2), nf = 1 / (near - far), o = new Array(16).fill(0);
    o[0] = f / aspect; o[5] = f; o[10] = (far + near) * nf; o[11] = -1; o[14] = 2 * far * near * nf;
    return o;
  },
  lookAt(eye, target, up) {
    const z = V3.norm(V3.sub(eye, target));
    const x = V3.norm(V3.cross(up, z));
    const y = V3.cross(z, x);
    return [x[0], y[0], z[0], 0, x[1], y[1], z[1], 0, x[2], y[2], z[2], 0,
            -V3.dot(x, eye), -V3.dot(y, eye), -V3.dot(z, eye), 1];
  },
};

// ---------- GLB loading ----------
const PALETTE = {
  car_paint: [0.72, 0.16, 0.14], car_glass: [0.10, 0.13, 0.18], car_trim: [0.16, 0.16, 0.17],
  car_chrome: [0.78, 0.80, 0.84], car_lamp: [1.00, 0.94, 0.68], car_lamp_rear: [0.80, 0.10, 0.10],
  car_underbody: [0.10, 0.10, 0.10], car_tyre: [0.07, 0.07, 0.08], car_rim: [0.72, 0.72, 0.76],
  car_beacon_red: [0.92, 0.06, 0.05], car_beacon_blue: [0.08, 0.28, 0.95], car_beacon_amber: [1.00, 0.48, 0.04],
  car_side: [0.55, 0.12, 0.12],
  ped_shirt: [0.35, 0.45, 0.70], ped_pants: [0.28, 0.28, 0.34], ped_skin: [0.72, 0.53, 0.40],
  ped_hair: [0.16, 0.11, 0.08], ped_shoes: [0.20, 0.16, 0.12], ped_sleeve: [0.55, 0.30, 0.25],
  ped_lip: [0.48, 0.26, 0.22], ped_iris: [0.14, 0.10, 0.07], ped_pupil: [0.02, 0.02, 0.025],
  ped_buckle: [0.58, 0.47, 0.22],
  ped_sole: [0.09, 0.09, 0.10],
};

function paletteFor(name, fallback) {
  if (!name) return fallback || [0.65, 0.65, 0.65];
  if (PALETTE[name]) return PALETTE[name];
  if (name.startsWith('car_paint')) return PALETTE.car_paint;
  if (name.startsWith('car_glass')) return PALETTE.car_glass;
  if (name.startsWith('car_beacon_red')) return PALETTE.car_beacon_red;
  if (name.startsWith('car_beacon_blue')) return PALETTE.car_beacon_blue;
  if (name.startsWith('car_beacon_amber')) return PALETTE.car_beacon_amber;
  return fallback || [0.65, 0.65, 0.65];
}

function readAccessor(gltf, dv, binStart, index) {
  const acc = gltf.accessors[index];
  const bv = gltf.bufferViews[acc.bufferView];
  const comps = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[acc.type] || 1;
  const sizes = { 5120: 1, 5121: 1, 5122: 2, 5123: 2, 5125: 4, 5126: 4 };
  const csize = sizes[acc.componentType] || 4;
  const stride = bv.byteStride || comps * csize;
  const base = binStart + (bv.byteOffset || 0) + (acc.byteOffset || 0);
  const count = acc.count;
  if (acc.componentType === 5126) {
    const out = new Float32Array(count * comps);
    for (let i = 0; i < count; i++) for (let c = 0; c < comps; c++)
      out[i * comps + c] = dv.getFloat32(base + i * stride + c * 4, true);
    return out;
  }
  if (acc.componentType === 5123) {
    const out = new Uint16Array(count * comps);
    for (let i = 0; i < count; i++) for (let c = 0; c < comps; c++)
      out[i * comps + c] = dv.getUint16(base + i * stride + c * 2, true);
    return out;
  }
  if (acc.componentType === 5125) {
    const out = new Uint32Array(count * comps);
    for (let i = 0; i < count; i++) for (let c = 0; c < comps; c++)
      out[i * comps + c] = dv.getUint32(base + i * stride + c * 4, true);
    return out;
  }
  if (acc.componentType === 5121) {
    const out = new Uint8Array(count * comps);
    for (let i = 0; i < count; i++) for (let c = 0; c < comps; c++)
      out[i * comps + c] = dv.getUint8(base + i * stride + c);
    return out;
  }
  return new Uint16Array(count * comps);
}

async function parseGlb(url) {
  const response = await fetch(url);
  if (!response.ok) throw new Error('HTTP ' + response.status + ' dla ' + url);
  const buf = await response.arrayBuffer();
  const dv = new DataView(buf);
  if (dv.getUint32(0, true) !== 0x46546C67) throw new Error('To nie jest GLB: ' + url);
  let offset = 12, gltf = null, binStart = 0;
  while (offset + 8 <= buf.byteLength) {
    const length = dv.getUint32(offset, true);
    const kind = dv.getUint32(offset + 4, true);
    if (kind === 0x4E4F534A) {
      gltf = JSON.parse(new TextDecoder().decode(new Uint8Array(buf, offset + 8, length)));
    } else if (kind === 0x004E4942) {
      binStart = offset + 8;
    }
    offset += 8 + length;
  }
  if (!gltf || !binStart) throw new Error('Missing glTF/BIN chunk: ' + url);

  const pos = [], nrm = [], col = [], paint = [], uv = [], idx = [];
  let vertBase = 0;
  const materials = gltf.materials || [];
  // The door primitives: the renderer swings a mesh named `...door_<n>...` about its own hinge (models3d_draw.cpp),
  // so the viewer needs the same hinge and side per mesh, in the file's own (glTF) axes.
  const doorPrims = [];
  for (const mesh of gltf.meshes || []) {
    for (const prim of mesh.primitives || []) {
      const attrs = prim.attributes || {};
      if (attrs.POSITION === undefined) continue;
      const p = readAccessor(gltf, dv, binStart, attrs.POSITION);
      const vbase = vertBase;
      const n = attrs.NORMAL !== undefined ? readAccessor(gltf, dv, binStart, attrs.NORMAL)
                                           : new Float32Array((p.length / 3) * 3).fill(1);
      // The car's paint faces carry the atlas uv (tools/models/carsmith/uv.py) the runtime livery sheet answers;
      // the rest of the models' uv addresses ped detail tiles or nothing, and is only passed through.
      const tu = attrs.TEXCOORD_0 !== undefined ? readAccessor(gltf, dv, binStart, attrs.TEXCOORD_0) : null;
      const mat = prim.material !== undefined ? materials[prim.material] : null;
      const matName = mat && mat.name ? mat.name : '';
      const factor = mat && mat.pbrMetallicRoughness && mat.pbrMetallicRoughness.baseColorFactor
                   ? mat.pbrMetallicRoughness.baseColorFactor.slice(0, 3) : [0.65, 0.65, 0.65];
      const c = paletteFor(matName, factor);
      const isPaint = matName.startsWith('car_paint') ? 1 : 0;
      const vcount = p.length / 3;
      for (let i = 0; i < vcount; i++) {
        pos.push(p[i * 3], p[i * 3 + 1], p[i * 3 + 2]);
        nrm.push(n[i * 3], n[i * 3 + 1], n[i * 3 + 2]);
        col.push(c[0], c[1], c[2]);
        paint.push(isPaint);
        uv.push(tu ? tu[i * 2] : 0, tu ? tu[i * 2 + 1] : 0);
      }
      if (prim.indices !== undefined) {
        const ia = readAccessor(gltf, dv, binStart, prim.indices);
        for (let i = 0; i < ia.length; i++) idx.push(ia[i] + vertBase);
      } else {
        for (let i = 0; i < vcount; i++) idx.push(vertBase + i);
      }
      const doorMatch = /door_(\d)/.exec(matName);
      if (doorMatch) {
        const extras = (mat && mat.extras) || {};
        let x0 = Infinity, x1 = -Infinity, z0 = Infinity, z1 = -Infinity, y1 = -Infinity;
        for (let i = 0; i < vcount; i++) {
          const x = p[i * 3], y = p[i * 3 + 1], z = p[i * 3 + 2];
          if (x < x0) x0 = x; if (x > x1) x1 = x;
          if (z < z0) z0 = z; if (z > z1) z1 = z;
          if (y > y1) y1 = y;
        }
        const lift = extras.swing === 'up';
        // The hinge is the panel's outer edge: the end farther from the centre line (a rear leaf fills half the rear
        // wall and touches x = 0 on its inner side, so the sign of the mesh alone cannot say which side it is on).
        const hx = Math.abs(x0) > Math.abs(x1) ? x0 : x1;
        doorPrims.push({
          vbase, count: vcount, door: parseInt(doorMatch[1], 10), hx,
          hz: lift ? y1 : (extras.hinge === 'rear' ? z1 : z0), lift,
        });
      }
      vertBase += vcount;
    }
  }
  if (!pos.length) throw new Error('Model bez geometrii: ' + url);

  const mn = [Infinity, Infinity, Infinity], mx = [-Infinity, -Infinity, -Infinity];
  for (let i = 0; i < pos.length; i += 3) for (let k = 0; k < 3; k++) {
    if (pos[i + k] < mn[k]) mn[k] = pos[i + k];
    if (pos[i + k] > mx[k]) mx[k] = pos[i + k];
  }
  const edgeSet = new Set(), edges = [];
  for (let i = 0; i < idx.length; i += 3) {
    const tri = [idx[i], idx[i + 1], idx[i + 2]];
    for (let e = 0; e < 3; e++) {
      const a = tri[e], b = tri[(e + 1) % 3];
      if (a === b) continue;
      const key = a < b ? a * 65536 + b : b * 65536 + a;
      if (!edgeSet.has(key)) { edgeSet.add(key); edges.push(a, b); }
    }
  }
  // One hinge per door side: the painted panel and its window share it, or the glass slides off the panel as it
  // opens (models3d_draw.cpp unifies them the same way).
  const doorSlots = new Map();
  for (const d of doorPrims) {
    const key = d.door * 2 + (d.hx < 0 ? 0 : 1);
    const slot = doorSlots.get(key);
    if (!slot) { doorSlots.set(key, { hx: d.hx, hz: d.hz }); continue; }
    if (Math.abs(d.hx) > Math.abs(slot.hx)) slot.hx = d.hx;
    if (d.lift) { if (d.hz > slot.hz) slot.hz = d.hz; } else if (d.hz < slot.hz) slot.hz = d.hz;
  }
  const vertCount = vertBase;
  const doorIdx = new Float32Array(vertCount).fill(-1);
  const doorHinge = new Float32Array(vertCount * 2);
  const doorAxes = new Float32Array(vertCount * 3);
  for (const d of doorPrims) {
    const slot = doorSlots.get(d.door * 2 + (d.hx < 0 ? 0 : 1));
    const side = d.lift ? 1 : (slot.hx < 0 ? -1 : 1);
    for (let i = d.vbase; i < d.vbase + d.count; i++) {
      doorIdx[i] = d.door;
      doorHinge[i * 2] = slot.hx; doorHinge[i * 2 + 1] = slot.hz;
      doorAxes[i * 3] = d.lift ? 1 : 0; doorAxes[i * 3 + 1] = side;
    }
  }
  const use32 = vertBase > 65535;
  return {
    positions: new Float32Array(pos), normals: new Float32Array(nrm), colors: new Float32Array(col),
    paint: new Float32Array(paint), uv: new Float32Array(uv),
    indices: use32 ? new Uint32Array(idx) : new Uint16Array(idx),
    edges: use32 ? new Uint32Array(edges) : new Uint16Array(edges),
    doorIdx, doorHinge, doorAxes, doorCount: doorPrims.length,
    index32: use32, min: mn, max: mx, tris: idx.length / 3,
  };
}

function uploadModel(gl) {
  return (parsed) => {
    const pos = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, pos);
    gl.bufferData(gl.ARRAY_BUFFER, parsed.positions, gl.STATIC_DRAW);
    const nrm = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, nrm);
    gl.bufferData(gl.ARRAY_BUFFER, parsed.normals, gl.STATIC_DRAW);
    const col = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, col);
    gl.bufferData(gl.ARRAY_BUFFER, parsed.colors, gl.STATIC_DRAW);
    const paint = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, paint);
    gl.bufferData(gl.ARRAY_BUFFER, parsed.paint, gl.STATIC_DRAW);
    const uv = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, uv);
    gl.bufferData(gl.ARRAY_BUFFER, parsed.uv, gl.STATIC_DRAW);
    const doorIdx = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, doorIdx);
    gl.bufferData(gl.ARRAY_BUFFER, parsed.doorIdx, gl.STATIC_DRAW);
    const doorHinge = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, doorHinge);
    gl.bufferData(gl.ARRAY_BUFFER, parsed.doorHinge, gl.STATIC_DRAW);
    const doorAxes = gl.createBuffer(); gl.bindBuffer(gl.ARRAY_BUFFER, doorAxes);
    gl.bufferData(gl.ARRAY_BUFFER, parsed.doorAxes, gl.STATIC_DRAW);
    const idx = gl.createBuffer(); gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, idx);
    gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, parsed.indices, gl.STATIC_DRAW);
    const edges = gl.createBuffer(); gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, edges);
    gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, parsed.edges, gl.STATIC_DRAW);
    return { parsed, pos, nrm, col, paint, uv, doorIdx, doorHinge, doorAxes, idx, edges,
             doorCount: parsed.doorCount,
             count: parsed.indices.length, edgeCount: parsed.edges.length, index32: parsed.index32 };
  };
}

// ---------- app state ----------
const state = {
  catalog: null,
  group: 'cars',
  selectedId: null,
  mode: 'single',
  wireframe: false,
  autoRotate: false,
  showNpc: true,
  showSprite: false,
  doorOpen: 0.0,        // how far the doors are swung open, 0 shut .. 1 wide (animated towards doorTarget)
  doorTarget: 0.0,
  paint: [0.72, 0.16, 0.14],
  liveryOn: true,       // the car paint faces wear the runtime livery sheet (when one was dumped for the sprite)
  sheets: new Map(),    // url -> {tex, w, h} | null (the sheet texture of a sprite, built by the game)
  gpu: new Map(),       // id -> GPU mesh
  parsed: new Map(),    // id -> parsed CPU mesh
  ped: null,            // GPU mesh of the NPC reference
  pedParsed: null,
  sceneMin: [-1, 0, -1], sceneMax: [1, 1, 1],
  grid: [],             // {id, x, z, bounds}
  cam: { az: 145 * Math.PI / 180, el: 20 * Math.PI / 180, dist: 2.5, target: [0, 0.2, 0] },
  dragging: null,
  lastPointer: null,
  pointers: new Map(),
};

const canvas = document.getElementById('view');
let gl = null;
let modelProgram = null, lineProgram = null, modelUniforms = null, lineUniforms = null;
let floorGridBuf = null, floorGridVerts = 0, footprintBuf = null;

function initWebGL() {
  gl = canvas.getContext('webgl', { antialias: true, alpha: false }) ||
       canvas.getContext('experimental-webgl');
  if (!gl) throw new Error('No WebGL in this browser.');
  gl.getExtension('OES_element_index_uint');

  const vs = `
    attribute vec3 aPos;
    attribute vec3 aNormal;
    attribute vec3 aColor;
    attribute float aPaint;
    attribute float aDoorIdx;
    attribute vec2 aDoorHinge;
    attribute vec3 aDoorAxes;
    attribute vec2 aUv;
    uniform mat4 uViewProj;
    uniform mat4 uModel;
    uniform float uDoorOpen;
    varying vec3 vNormal;
    varying vec3 vColor;
    varying float vPaint;
    varying vec3 vWorld;
    varying vec2 vUv;
    void main() {
      vec3 local = aPos;
      vec3 localNrm = aNormal;
      // A door swings about its own hinge, the same two cases the game's model shader has: a side or rear door turns
      // about a vertical axis (x/z), a lift door about the roof line (x/y).
      if (aDoorIdx >= 0.0 && uDoorOpen > 0.0005) {
        float angle = uDoorOpen * aDoorAxes.y * 1.30;
        float dc = cos(angle), ds = sin(angle);
        if (aDoorAxes.x > 0.5) {
          float side = aDoorHinge.x < 0.0 ? -1.0 : 1.0;
          vec2 rel = vec2(local.x - aDoorHinge.x, local.y - aDoorHinge.y);
          local.x = aDoorHinge.x + rel.x * dc - side * rel.y * ds;
          local.y = aDoorHinge.y + rel.y * dc + side * rel.x * ds;
          localNrm = vec3(localNrm.x * dc - side * localNrm.y * ds,
                          localNrm.y * dc + side * localNrm.x * ds, localNrm.z);
        } else {
          vec2 rel = vec2(local.x, local.z) - aDoorHinge;
          local.x = aDoorHinge.x + rel.x * dc + rel.y * ds;
          local.z = aDoorHinge.y - rel.x * ds + rel.y * dc;
          localNrm = vec3(localNrm.x * dc + localNrm.z * ds, localNrm.y,
                          -localNrm.x * ds + localNrm.z * dc);
        }
      }
      vec4 world = uModel * vec4(local, 1.0);
      vWorld = world.xyz;
      vNormal = normalize(mat3(uModel) * localNrm);
      vColor = aColor;
      vPaint = aPaint;
      vUv = aUv;
      gl_Position = uViewProj * world;
    }`;
  const fs = `
    precision mediump float;
    uniform vec3 uPaintColor;
    uniform vec3 uCamPos;
    uniform sampler2D uSheet;
    uniform float uHasSheet;
    varying vec3 vNormal;
    varying vec3 vColor;
    varying float vPaint;
    varying vec3 vWorld;
    varying vec2 vUv;
    void main() {
      vec3 n = normalize(vNormal);
      vec3 base = mix(vColor, uPaintColor, vPaint);
      // The car's paint faces address the runtime sheet through their uv (the atlas the game builds per sprite:
      // plan, flank panels, ends, roof); everything else (glass, trim, lamps) keeps its palette colour.
      if (uHasSheet > 0.5 && vPaint > 0.5) {
        base = texture2D(uSheet, vUv).rgb;
      }
      vec3 l1 = normalize(vec3(0.40, 0.85, 0.55));
      vec3 l2 = normalize(vec3(-0.55, 0.45, -0.45));
      float d1 = max(dot(n, l1), 0.0);
      float d2 = max(dot(n, l2), 0.0);
      float hemi = 0.5 + 0.5 * n.y;
      vec3 v = normalize(uCamPos - vWorld);
      vec3 h = normalize(l1 + v);
      float spec = pow(max(dot(n, h), 0.0), 28.0) * 0.22;
      vec3 col = base * (0.24 + 0.70 * d1 + 0.26 * d2 + 0.18 * hemi) + vec3(spec);
      gl_FragColor = vec4(col, 1.0);
    }`;
  modelProgram = makeProgram(vs, fs);
  modelUniforms = {
    aPos: gl.getAttribLocation(modelProgram, 'aPos'),
    aNormal: gl.getAttribLocation(modelProgram, 'aNormal'),
    aColor: gl.getAttribLocation(modelProgram, 'aColor'),
    aPaint: gl.getAttribLocation(modelProgram, 'aPaint'),
    aDoorIdx: gl.getAttribLocation(modelProgram, 'aDoorIdx'),
    aDoorHinge: gl.getAttribLocation(modelProgram, 'aDoorHinge'),
    aDoorAxes: gl.getAttribLocation(modelProgram, 'aDoorAxes'),
    aUv: gl.getAttribLocation(modelProgram, 'aUv'),
    uViewProj: gl.getUniformLocation(modelProgram, 'uViewProj'),
    uModel: gl.getUniformLocation(modelProgram, 'uModel'),
    uDoorOpen: gl.getUniformLocation(modelProgram, 'uDoorOpen'),
    uPaintColor: gl.getUniformLocation(modelProgram, 'uPaintColor'),
    uCamPos: gl.getUniformLocation(modelProgram, 'uCamPos'),
    uSheet: gl.getUniformLocation(modelProgram, 'uSheet'),
    uHasSheet: gl.getUniformLocation(modelProgram, 'uHasSheet'),
  };

  const lvs = `
    attribute vec3 aPos;
    uniform mat4 uViewProj;
    uniform mat4 uModel;
    void main() { gl_Position = uViewProj * uModel * vec4(aPos, 1.0); }`;
  const lfs = `
    precision mediump float;
    uniform vec4 uColor;
    void main() { gl_FragColor = uColor; }`;
  lineProgram = makeProgram(lvs, lfs);
  lineUniforms = {
    aPos: gl.getAttribLocation(lineProgram, 'aPos'),
    uViewProj: gl.getUniformLocation(lineProgram, 'uViewProj'),
    uModel: gl.getUniformLocation(lineProgram, 'uModel'),
    uColor: gl.getUniformLocation(lineProgram, 'uColor'),
  };

  // Unit floor grid (-1..1) scaled to the scene; 10 subdivisions per axis + axes.
  const grid = [];
  for (let i = -5; i <= 5; i++) {
    const t = i / 5;
    grid.push(-1, 0, t, 1, 0, t);
    grid.push(t, 0, -1, t, 0, 1);
  }
  floorGridBuf = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, floorGridBuf);
  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(grid), gl.STATIC_DRAW);
  floorGridVerts = grid.length / 3;

  // Unit sprite footprint rectangle, scaled per car in drawFootprint.
  const rect = [
    -0.5, 0, -0.5, 0.5, 0, -0.5, 0.5, 0, -0.5, 0.5, 0, 0.5,
    0.5, 0, 0.5, -0.5, 0, 0.5, -0.5, 0, 0.5, -0.5, 0, -0.5,
  ];
  footprintBuf = gl.createBuffer();
  gl.bindBuffer(gl.ARRAY_BUFFER, footprintBuf);
  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(rect), gl.STATIC_DRAW);
  resizeCanvas();
}

function makeProgram(vsSource, fsSource) {
  function shader(type, source) {
    const s = gl.createShader(type);
    gl.shaderSource(s, source);
    gl.compileShader(s);
    if (!gl.getShaderParameter(s, gl.COMPILE_STATUS)) {
      throw new Error('Shader: ' + gl.getShaderInfoLog(s));
    }
    return s;
  }
  const p = gl.createProgram();
  gl.attachShader(p, shader(gl.VERTEX_SHADER, vsSource));
  gl.attachShader(p, shader(gl.FRAGMENT_SHADER, fsSource));
  gl.linkProgram(p);
  if (!gl.getProgramParameter(p, gl.LINK_STATUS)) {
    throw new Error('Program: ' + gl.getProgramInfoLog(p));
  }
  return p;
}

function resizeCanvas() {
  const dpr = Math.min(window.devicePixelRatio || 1, 2);
  const w = Math.max(1, Math.floor(canvas.clientWidth * dpr));
  const h = Math.max(1, Math.floor(canvas.clientHeight * dpr));
  if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
}

function bindAttrib(loc, buffer, size) {
  if (loc < 0) return;
  gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
  gl.enableVertexAttribArray(loc);
  gl.vertexAttribPointer(loc, size, gl.FLOAT, false, 0, 0);
}

function drawGpuModel(mesh, modelMat, viewProj, eye, sheet) {
  if (!mesh) return;
  gl.useProgram(modelProgram);
  gl.uniformMatrix4fv(modelUniforms.uViewProj, false, viewProj);
  gl.uniformMatrix4fv(modelUniforms.uModel, false, modelMat);
  gl.uniform3fv(modelUniforms.uPaintColor, state.paint);
  gl.uniform3fv(modelUniforms.uCamPos, eye);
  gl.uniform1f(modelUniforms.uDoorOpen, mesh.doorCount ? state.doorOpen : 0.0);
  if (sheet && state.liveryOn) {
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, sheet.tex);
    gl.uniform1i(modelUniforms.uSheet, 0);
    gl.uniform1f(modelUniforms.uHasSheet, 1.0);
  } else {
    gl.uniform1f(modelUniforms.uHasSheet, 0.0);
  }
  bindAttrib(modelUniforms.aPos, mesh.pos, 3);
  bindAttrib(modelUniforms.aNormal, mesh.nrm, 3);
  bindAttrib(modelUniforms.aColor, mesh.col, 3);
  bindAttrib(modelUniforms.aPaint, mesh.paint, 1);
  bindAttrib(modelUniforms.aUv, mesh.uv, 2);
  bindAttrib(modelUniforms.aDoorIdx, mesh.doorIdx, 1);
  bindAttrib(modelUniforms.aDoorHinge, mesh.doorHinge, 2);
  bindAttrib(modelUniforms.aDoorAxes, mesh.doorAxes, 3);
  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, mesh.idx);
  gl.drawElements(gl.TRIANGLES, mesh.count, mesh.index32 ? gl.UNSIGNED_INT : gl.UNSIGNED_SHORT, 0);
}

function drawGpuWire(mesh, modelMat, viewProj) {
  if (!mesh || !mesh.edgeCount) return;
  gl.useProgram(lineProgram);
  gl.uniformMatrix4fv(lineUniforms.uViewProj, false, viewProj);
  gl.uniformMatrix4fv(lineUniforms.uModel, false, modelMat);
  gl.uniform4f(lineUniforms.uColor, 0.92, 0.95, 1.0, 0.55);
  bindAttrib(lineUniforms.aPos, mesh.pos, 3);
  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, mesh.edges);
  gl.drawElements(gl.LINES, mesh.edgeCount, mesh.index32 ? gl.UNSIGNED_INT : gl.UNSIGNED_SHORT, 0);
}

function drawFloor(viewProj, extent) {
  gl.useProgram(lineProgram);
  gl.uniformMatrix4fv(lineUniforms.uViewProj, false, viewProj);
  gl.uniformMatrix4fv(lineUniforms.uModel, false, M4.scale(extent));
  gl.uniform4f(lineUniforms.uColor, 0.24, 0.28, 0.34, 1.0);
  bindAttrib(lineUniforms.aPos, floorGridBuf, 3);
  gl.drawArrays(gl.LINES, 0, floorGridVerts);
}

function drawFootprint(model, viewProj, offset) {
  if (!model || !model.sprite) return;
  const [w, l] = model.sprite;
  const modelMat = M4.mul(M4.translate(offset[0], offset[1] + 0.006, offset[2]), M4.scale3(w, 1, l));
  gl.useProgram(lineProgram);
  gl.uniformMatrix4fv(lineUniforms.uViewProj, false, viewProj);
  gl.uniformMatrix4fv(lineUniforms.uModel, false, modelMat);
  gl.uniform4f(lineUniforms.uColor, 1.0, 0.78, 0.20, 1.0);
  bindAttrib(lineUniforms.aPos, footprintBuf, 3);
  gl.drawArrays(gl.LINES, 0, 8);
}

function currentModel() {
  if (!state.catalog) return null;
  return state.catalog.models.find((m) => m.id === state.selectedId) || null;
}

function setSceneBounds(mn, mx) {
  state.sceneMin = mn.slice();
  state.sceneMax = mx.slice();
  const center = [(mn[0] + mx[0]) / 2, (mn[1] + mx[1]) / 2, (mn[2] + mx[2]) / 2];
  const radius = Math.max(0.15, V3.len([mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2]]) / 2);
  state.cam.target = center;
  state.cam.dist = radius / Math.sin((38 * Math.PI / 180) / 2) * 1.12;
}

function fitSingle(model) {
  state.mode = 'single';
  const mn = model.min.slice(), mx = model.max.slice();
  if (state.showNpc) {
    mx[0] = Math.max(mx[0], mx[0] + 0.16 + 0.08);
    mn[1] = Math.min(mn[1], 0);
  }
  setSceneBounds(mn, mx);
  if (state.showNpc) {
    // Keep the car centred: the NPC stands at its right side, so bias the camera slightly left.
    state.cam.target[0] -= 0.04;
  }
  state.cam.az = 145 * Math.PI / 180;
  state.cam.el = 20 * Math.PI / 180;
  updateInfo();
  updateHash();
}

async function ensureGpu(id) {
  if (state.gpu.has(id)) return state.gpu.get(id);
  const entry = state.catalog.models.find((m) => m.id === id);
  if (!entry) return null;
  const parsed = await parseGlb('/models/' + entry.file);
  state.parsed.set(id, parsed);
  const gpu = uploadModel(gl)(parsed);
  state.gpu.set(id, gpu);
  return gpu;
}

// The livery sheet of one car: its lacquer colours as the game reads them (tools/models/carsmith/lacquer.py --sheets wrote it
// from `REG2_3D_CARSHEETDBG`). Decoded here into a plain RGBA texture — the file is "RGBA", width, height as uint32
// LE, then uint32 pixels 0xAABBGGRR, i.e. the game's own sheet bytes.
async function ensureSheet(model) {
  if (!model || !model.livery) return null;
  if (state.sheets.has(model.livery)) return state.sheets.get(model.livery);
  let entry = null;
  try {
    const res = await fetch(model.livery);
    const buf = res.ok ? await res.arrayBuffer() : null;
    if (buf && buf.byteLength > 12) {
      const dv = new DataView(buf);
      const magic = String.fromCharCode(dv.getUint8(0), dv.getUint8(1), dv.getUint8(2), dv.getUint8(3));
      const w = dv.getUint32(4, true), h = dv.getUint32(8, true);
      if (magic === 'RGBA' && w > 0 && h > 0 && buf.byteLength >= 12 + w * h * 4) {
        const px = new Uint8Array(w * h * 4);
        for (let i = 0; i < w * h; i++) {
          const v = dv.getUint32(12 + i * 4, true);
          px[i * 4] = v & 255; px[i * 4 + 1] = (v >> 8) & 255;
          px[i * 4 + 2] = (v >> 16) & 255; px[i * 4 + 3] = (v >> 24) & 255;
        }
        const tex = gl.createTexture();
        gl.bindTexture(gl.TEXTURE_2D, tex);
        gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, px);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
        entry = { tex, w, h };
      }
    }
  } catch (err) { entry = null; }
  state.sheets.set(model.livery, entry);
  return entry;
}

async function ensurePed() {
  if (state.ped) return state.ped;
  const pedEntry = state.catalog.models.find((m) => m.id === 'peds/ped_000') ||
                   state.catalog.models.find((m) => m.group === 'peds');
  if (!pedEntry) return null;
  const parsed = await parseGlb('/models/' + pedEntry.file);
  state.pedParsed = parsed;
  state.ped = uploadModel(gl)(parsed);
  return state.ped;
}

function selectModel(id, keepMode) {
  const model = state.catalog.models.find((m) => m.id === id);
  if (!model) return;
  gridRequest++;
  const loading = document.getElementById('loading');
  if (loading) loading.style.display = 'none';
  state.selectedId = id;
  state.group = model.group;
  if (!keepMode) state.mode = 'single';
  renderGroups();
  renderList();
  setActiveButton();
  if (state.mode === 'single') {
    ensureGpu(id).then(() => {
      if (state.selectedId === id && state.mode === 'single') fitSingle(model);
      else updateInfo();
      return ensureSheet(model);
    }).then(() => {
      if (state.selectedId === id) updateInfo();
    }).catch(showError);
  } else {
    updateInfo();
  }
}

let gridRequest = 0;
async function enterGrid() {
  const request = ++gridRequest;
  state.mode = 'grid';
  updateToolbar();
  const models = filteredModels();
  const loading = document.getElementById('loading');
  loading.style.display = 'flex';
  let done = 0;
  loading.textContent = 'Loading grid… 0/' + models.length;
  state.grid = [];
  try {
    const chunk = 8;
    for (let i = 0; i < models.length; i += chunk) {
      if (request !== gridRequest) return;
      const batch = models.slice(i, i + chunk);
      await Promise.all(batch.map((m) => ensureGpu(m.id)));
      await Promise.all(batch.map((m) => ensureSheet(m)));
      done += batch.length;
      loading.textContent = 'Loading grid… ' + done + '/' + models.length;
    }
    if (request !== gridRequest || state.mode !== 'grid') return;
    layoutGrid(models);
    fitGrid();
  } catch (err) { showError(err); }
  loading.style.display = 'none';
  updateInfo();
  updateHash();
}

function layoutGrid(models) {
  if (state.mode !== 'grid') return;
  // Pack models in rows left-to-right, 1:1 scale, front towards -Z.
  const gap = state.group === 'cars' ? 0.28 : 0.18;
  const maxRow = state.group === 'cars' ? 5.8 : 3.0;
  const items = models.map((m) => {
    const sz = state.parsed.get(m.id) ? [state.parsed.get(m.id).max[0] - state.parsed.get(m.id).min[0],
                                          state.parsed.get(m.id).max[2] - state.parsed.get(m.id).min[2]]
                                      : [m.size[0], m.size[2]];
    return { id: m.id, w: sz[0], d: sz[1] };
  });
  const rows = [];
  let row = [], rowW = 0;
  for (const it of items) {
    if (row.length && rowW + gap + it.w > maxRow) { rows.push({ items: row, width: rowW }); row = []; rowW = 0; }
    row.push(it); rowW += (row.length > 1 ? gap : 0) + it.w;
  }
  if (row.length) rows.push({ items: row, width: rowW });
  const placements = [];
  let zCursor = 0;
  let minX = Infinity, maxX = -Infinity, minZ = Infinity, maxZ = -Infinity;
  for (const r of rows) {
    const depth = Math.max(...r.items.map((it) => it.d), 0.1);
    let xCursor = -r.width / 2;
    for (const it of r.items) {
      const x = xCursor + it.w / 2, z = zCursor + depth / 2;
      placements.push({ id: it.id, x, z, w: it.w, d: it.d });
      minX = Math.min(minX, x - it.w / 2); maxX = Math.max(maxX, x + it.w / 2);
      minZ = Math.min(minZ, z - it.d / 2); maxZ = Math.max(maxZ, z + it.d / 2);
      xCursor += it.w + gap;
    }
    zCursor += depth + gap;
  }
  const cx = (minX + maxX) / 2, cz = (minZ + maxZ) / 2;
  for (const p of placements) { p.x -= cx; p.z -= cz; }
  state.grid = placements;
  // update scene bounds
  let mn = [Infinity, Infinity, Infinity], mx = [-Infinity, -Infinity, -Infinity];
  for (const p of placements) {
    const m = state.parsed.get(p.id);
    if (!m) continue;
    mn[0] = Math.min(mn[0], p.x + m.min[0]); mx[0] = Math.max(mx[0], p.x + m.max[0]);
    mn[1] = Math.min(mn[1], m.min[1]); mx[1] = Math.max(mx[1], m.max[1]);
    mn[2] = Math.min(mn[2], p.z + m.min[2]); mx[2] = Math.max(mx[2], p.z + m.max[2]);
  }
  if (isFinite(mn[0])) {
    setSceneBounds(mn, mx);
    state.cam.az = 160 * Math.PI / 180;
    state.cam.el = 36 * Math.PI / 180;
  }
}

function fitGrid() {
  if (state.mode === 'grid') {
    state.cam.az = 160 * Math.PI / 180;
    state.cam.el = 36 * Math.PI / 180;
    updateInfo();
  }
}

// ---------- rendering ----------
function render() {
  resizeCanvas();
  const w = canvas.width, h = canvas.height;
  gl.viewport(0, 0, w, h);
  gl.clearColor(0.07, 0.085, 0.105, 1.0);
  gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
  gl.enable(gl.DEPTH_TEST);
  gl.depthFunc(gl.LEQUAL);
  gl.disable(gl.BLEND);
  gl.disable(gl.CULL_FACE);

  const aspect = w / Math.max(1, h);
  const proj = M4.perspective(38 * Math.PI / 180, aspect, 0.02, 200.0);
  const cam = state.cam;
  const eye = [
    cam.target[0] + Math.sin(cam.az) * Math.cos(cam.el) * cam.dist,
    cam.target[1] + Math.sin(cam.el) * cam.dist,
    cam.target[2] + Math.cos(cam.az) * Math.cos(cam.el) * cam.dist,
  ];
  const view = M4.lookAt(eye, cam.target, [0, 1, 0]);
  const viewProj = M4.mul(proj, view);

  let extent = Math.max(1.0, Math.max(state.sceneMax[0] - state.sceneMin[0], state.sceneMax[2] - state.sceneMin[2]) * 0.75);
  drawFloor(viewProj, extent);

  if (state.mode === 'single') {
    const model = currentModel();
    if (model) {
      const mesh = state.gpu.get(model.id);
      if (mesh) {
        const modelMat = M4.identity();
        drawGpuModel(mesh, modelMat, viewProj, eye, model.livery ? state.sheets.get(model.livery) : null);
        if (state.wireframe) {
          gl.enable(gl.BLEND);
          gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
          drawGpuWire(mesh, modelMat, viewProj);
          gl.disable(gl.BLEND);
        }
        if (state.showSprite && model.sprite) drawFootprint(model, viewProj, [0, 0, 0]);
        if (state.showNpc && state.ped && state.pedParsed) {
          const ph = Math.max(0.01, state.pedParsed.max[1] - state.pedParsed.min[1]);
          const scale = (state.catalog.npcHeight || 0.359) / ph;
          const px = model.max[0] + 0.16 + 0.08;
          const py = -state.pedParsed.min[1] * scale;
          const npcMat = M4.mul(M4.translate(px, py, 0), M4.scale(scale));
          drawGpuModel(state.ped, npcMat, viewProj, eye);
        }
      }
    }
  } else {
    for (const p of state.grid) {
      const mesh = state.gpu.get(p.id);
      if (!mesh) continue;
      const modelMat = M4.translate(p.x, 0, p.z);
      const entry = state.catalog.models.find((m) => m.id === p.id);
      drawGpuModel(mesh, modelMat, viewProj, eye, entry && entry.livery ? state.sheets.get(entry.livery) : null);
      if (state.wireframe) {
        gl.enable(gl.BLEND);
        gl.blendFunc(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA);
        drawGpuWire(mesh, modelMat, viewProj);
        gl.disable(gl.BLEND);
      }
      if (state.showSprite && entry && entry.sprite) drawFootprint(entry, viewProj, [p.x, 0, p.z]);
    }
  }
}

function animate(now) {
  if (state.autoRotate) state.cam.az += 0.005;
  state.doorOpen += (state.doorTarget - state.doorOpen) * 0.16;
  if (Math.abs(state.doorTarget - state.doorOpen) < 0.002) state.doorOpen = state.doorTarget;
  render();
  requestAnimationFrame(animate);
}

// ---------- UI ----------
let listEl, groupsEl, searchEl;
const PAINT_COLOURS = [
  ['red', [0.72, 0.16, 0.14]], ['blue', [0.14, 0.30, 0.62]], ['green', [0.16, 0.48, 0.24]],
  ['yellow', [0.82, 0.66, 0.12]], ['orange', [0.80, 0.36, 0.10]], ['white', [0.82, 0.82, 0.84]],
  ['black', [0.08, 0.08, 0.09]], ['grey', [0.42, 0.44, 0.48]],
];

function filteredModels() {
  if (!state.catalog) return [];
  const q = (searchEl ? searchEl.value : '').trim().toLowerCase();
  return state.catalog.models.filter((m) => {
    if (m.group !== state.group) return false;
    if (!q) return true;
    return (m.id + ' ' + m.name + ' ' + m.sub).toLowerCase().includes(q);
  });
}

function renderGroups() {
  groupsEl.innerHTML = '';
  for (const g of state.catalog.groups) {
    const b = document.createElement('button');
    b.className = 'chip' + (g.id === state.group ? ' active' : '');
    b.textContent = g.label + ' ' + g.count;
    b.onclick = () => {
      state.group = g.id;
      const first = filteredModels()[0];
      renderGroups();
      renderList();
      if (state.mode === 'grid') enterGrid();
      else if (first) selectModel(first.id);
      else { updateInfo(); }
    };
    groupsEl.appendChild(b);
  }
}

function renderList() {
  const models = filteredModels();
  listEl.innerHTML = '';
  for (const m of models) {
    const div = document.createElement('div');
    div.className = 'item' + (m.id === state.selectedId ? ' active' : '');
    const name = document.createElement('div'); name.className = 'name'; name.textContent = m.name;
    const meta = document.createElement('div'); meta.className = 'meta';
    const h = m.size[1].toFixed(2);
    meta.textContent = m.id.split('/')[1] + ' · ' + h + ' wys. · ' + m.tris + ' tri';
    div.appendChild(name); div.appendChild(meta);
    div.onclick = () => selectModel(m.id);
    listEl.appendChild(div);
  }
  if (!models.length) {
    const empty = document.createElement('div');
    empty.className = 'meta'; empty.style.padding = '10px'; empty.textContent = 'No models.';
    listEl.appendChild(empty);
  }
}

function setActiveButton() {
  document.getElementById('btnGrid').classList.toggle('on', state.mode === 'grid');
  document.getElementById('btnAuto').classList.toggle('on', state.autoRotate);
  document.getElementById('btnWire').classList.toggle('on', state.wireframe);
  document.getElementById('btnNpc').classList.toggle('on', state.showNpc);
  document.getElementById('btnSprite').classList.toggle('on', state.showSprite);
  document.getElementById('btnLivery').classList.toggle('on', state.liveryOn);
  document.getElementById('btnDoors').classList.toggle('on', state.doorTarget > 0.5);
}

function updateToolbar() { setActiveButton(); }

function updateInfo() {
  const title = document.querySelector('#info .title');
  const sub = document.querySelector('#info .sub');
  const stats = document.querySelector('#info .stats');
  const spriteBox = document.getElementById('spritebox');
  const spriteImg = document.getElementById('spriteimg');
  if (state.mode === 'grid') {
    title.textContent = 'Grid · ' + state.grid.length + ' models';
    sub.textContent = (state.catalog.groups.find((g) => g.id === state.group) || {}).label || '';
    stats.innerHTML = 'Click a model in the list to go back to the single view.<br>' +
      'Scale 1:1, the models face the camera.';
    if (spriteBox) spriteBox.style.display = 'none';
    return;
  }
  const m = currentModel();
  if (!m) {
    title.textContent = '—'; sub.textContent = ''; stats.textContent = '';
    if (spriteBox) spriteBox.style.display = 'none';
    return;
  }
  if (spriteBox) {
    if (m.spriteImage) {
      spriteBox.style.display = 'flex';
      if (spriteImg.getAttribute('src') !== m.spriteImage) spriteImg.src = m.spriteImage;
    } else {
      spriteBox.style.display = 'none';
      spriteImg.removeAttribute('src');
    }
  }
  title.textContent = m.name;
  sub.textContent = (m.type || '') + (m.style ? ' · ' + m.style : '');
  const [w, h, l] = m.size;
  const ratio = (h / (state.catalog.npcHeight || 0.359) * 100).toFixed(0);
  stats.innerHTML =
    '<b>' + w.toFixed(2) + '</b> w × <b>' + h.toFixed(2) + '</b> h × <b>' + l.toFixed(2) + '</b> l' +
    ' &nbsp;·&nbsp; <b>' + m.tris + '</b> triangles<br>' +
    'Height = <b>' + ratio + '%</b> of the NPC height (' + (state.catalog.npcHeight || 0.359).toFixed(2) + ')' +
    (m.sprite ? '<br>Sprite plan: <b>' + m.sprite[0].toFixed(2) + ' × ' + m.sprite[1].toFixed(2) + '</b>' : '') +
    (m.livery ? (() => {
      const sheet = state.sheets.get(m.livery);
      if (!sheet) return '<br>Livery sheet: ' + (state.sheets.has(m.livery) ? 'not readable' : 'loading…');
      return '<br>Livery sheet: <b>' + sheet.w + ' × ' + sheet.h + '</b>' + (state.liveryOn ? '' : ' (off)');
    })() : '<br>Livery sheet: <i>none — run tools/models/carsmith/lacquer.py --sheets</i>');
}

function updateHash() {
  if (!state.selectedId && state.mode !== 'grid') return;
  const h = state.mode === 'grid' ? 'grid=' + encodeURIComponent(state.group)
                                   : 'model=' + encodeURIComponent(state.selectedId);
  history.replaceState(null, '', '#' + h);
}

function showError(err) {
  const box = document.getElementById('error');
  box.textContent = 'Error: ' + (err && err.message ? err.message : err);
  box.style.display = 'block';
  console.error(err);
}

function applyHash() {
  const hash = location.hash.replace(/^#/, '');
  const params = new URLSearchParams(hash);
  const id = params.get('model');
  if (id && state.catalog.models.some((m) => m.id === id)) { selectModel(id); return true; }
  const gridGroup = params.get('grid');
  if (gridGroup && state.catalog.groups.some((g) => g.id === gridGroup)) {
    state.group = gridGroup; renderGroups(); renderList(); enterGrid(); return true;
  }
  return false;
}

function startDrag(e) {
  if (e.button === 1 || e.button === 2 || (e.button === 0 && e.shiftKey)) state.dragPan = true;
  else state.dragPan = false;
  state.dragging = true;
  state.lastPointer = { x: e.clientX, y: e.clientY };
  canvas.setPointerCapture && canvas.setPointerCapture(e.pointerId);
}
function moveDrag(e) {
  if (!state.dragging || !state.lastPointer) return;
  const dx = e.clientX - state.lastPointer.x, dy = e.clientY - state.lastPointer.y;
  state.lastPointer = { x: e.clientX, y: e.clientY };
  if (state.dragPan) {
    const cam = state.cam;
    const eye = [
      cam.target[0] + Math.sin(cam.az) * Math.cos(cam.el) * cam.dist,
      cam.target[1] + Math.sin(cam.el) * cam.dist,
      cam.target[2] + Math.cos(cam.az) * Math.cos(cam.el) * cam.dist,
    ];
    const fwd = V3.norm(V3.sub(cam.target, eye));
    const right = V3.norm(V3.cross(fwd, [0, 1, 0]));
    const up = V3.cross(right, fwd);
    const k = cam.dist * 0.0018;
    for (let i = 0; i < 3; i++) cam.target[i] += (-right[i] * dx + up[i] * dy) * k;
  } else {
    state.cam.az -= dx * 0.008;
    state.cam.el = Math.max(-0.25, Math.min(1.45, state.cam.el + dy * 0.008));
  }
}
function endDrag(e) {
  state.dragging = false; state.lastPointer = null;
}

function wireEvents() {
  canvas.addEventListener('contextmenu', (e) => e.preventDefault());
  canvas.addEventListener('pointerdown', startDrag);
  canvas.addEventListener('pointermove', moveDrag);
  canvas.addEventListener('pointerup', endDrag);
  canvas.addEventListener('pointercancel', endDrag);
  canvas.addEventListener('wheel', (e) => {
    e.preventDefault();
    state.cam.dist = Math.max(0.08, Math.min(80, state.cam.dist * Math.exp(e.deltaY * 0.0012)));
  }, { passive: false });
  canvas.addEventListener('dblclick', () => {
    if (state.mode === 'single') { const m = currentModel(); if (m) fitSingle(m); }
    else fitGrid();
  });
  window.addEventListener('resize', resizeCanvas);

  document.getElementById('btnGrid').onclick = () => {
    if (state.mode === 'grid') {
      const first = filteredModels()[0];
      if (first) selectModel(first.id);
    } else enterGrid();
  };
  document.getElementById('btnAuto').onclick = () => { state.autoRotate = !state.autoRotate; setActiveButton(); };
  document.getElementById('btnWire').onclick = () => { state.wireframe = !state.wireframe; setActiveButton(); };
  document.getElementById('btnNpc').onclick = () => {
    state.showNpc = !state.showNpc; setActiveButton();
  };
  document.getElementById('btnSprite').onclick = () => { state.showSprite = !state.showSprite; setActiveButton(); };
  document.getElementById('btnLivery').onclick = () => {
    state.liveryOn = !state.liveryOn; setActiveButton(); updateInfo();
  };
  document.getElementById('btnDoors').onclick = () => {
    state.doorTarget = state.doorTarget > 0.5 ? 0.0 : 1.0;
    setActiveButton();
  };
  document.getElementById('btnReset').onclick = () => {
    if (state.mode === 'single') { const m = currentModel(); if (m) fitSingle(m); }
    else fitGrid();
  };
  window.addEventListener('keydown', (e) => {
    if (e.target === searchEl) return;
    const key = e.key.toLowerCase();
    if (key === 'g') document.getElementById('btnGrid').click();
    else if (key === 'a') document.getElementById('btnAuto').click();
    else if (key === 'w') document.getElementById('btnWire').click();
    else if (key === 'n') document.getElementById('btnNpc').click();
    else if (key === 's') document.getElementById('btnSprite').click();
    else if (key === 'l') document.getElementById('btnLivery').click();
    else if (key === 'd') document.getElementById('btnDoors').click();
    else if (key === 'r') document.getElementById('btnReset').click();
    else if (e.key === 'ArrowRight' || e.key === 'ArrowLeft') {
      const models = filteredModels();
      if (!models.length) return;
      let idx = models.findIndex((m) => m.id === state.selectedId);
      idx = idx < 0 ? 0 : (idx + (e.key === 'ArrowRight' ? 1 : -1) + models.length) % models.length;
      selectModel(models[idx].id);
      e.preventDefault();
    }
  });
  searchEl.addEventListener('input', () => { renderList(); if (state.mode === 'grid') enterGrid(); });
}

function buildPaintSwatches() {
  const bar = document.getElementById('paint');
  for (const [label, colour] of PAINT_COLOURS) {
    const b = document.createElement('button');
    b.className = 'swatch' + (colour.every((v, i) => Math.abs(v - state.paint[i]) < 1e-6) ? ' on' : '');
    b.title = label;
    b.style.background = 'rgb(' + colour.map((v) => Math.round(v * 255)).join(',') + ')';
    b.onclick = () => {
      state.paint = colour;
      document.querySelectorAll('.swatch').forEach((el) => el.classList.remove('on'));
      b.classList.add('on');
    };
    bar.appendChild(b);
  }
}

async function boot() {
  try {
    initWebGL();
    listEl = document.getElementById('list');
    groupsEl = document.getElementById('groups');
    searchEl = document.getElementById('search');
    const response = await fetch('/api/models');
    if (!response.ok) throw new Error('Could not fetch the model list.');
    state.catalog = await response.json();
    buildPaintSwatches();
    wireEvents();
    renderGroups();
    renderList();
    setActiveButton();
    ensurePed().catch(() => {});
    if (!applyHash()) {
      const first = filteredModels()[0];
      if (first) selectModel(first.id);
    }
    requestAnimationFrame(animate);
  } catch (err) { showError(err); }
}

boot();
</script>
</body>
</html>
'''


class ViewerHandler(BaseHTTPRequestHandler):
    server_version = "reG2-ModelViewer/1.0"

    def log_message(self, fmt, *args):
        # Keep the terminal readable: only errors are worth printing after startup.
        pass

    def send_bytes(self, status, body, content_type):
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        try:
            self.wfile.write(body)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def do_GET(self):
        parsed = urllib.parse.urlparse(self.path)
        path = parsed.path
        if path in ("/", "/index.html"):
            self.send_bytes(200, HTML_PAGE.encode("utf-8"), "text/html; charset=utf-8")
            return
        if path == "/api/models":
            # Re-scan the livery folder per request: a dump that finishes while the viewer is open shows up on the
            # next reload instead of needing a restart.
            if getattr(self.server, "refreshLivery", None):
                self.server.refreshLivery()
            body = json.dumps(self.server.catalog, ensure_ascii=False).encode("utf-8")
            self.send_bytes(200, body, "application/json; charset=utf-8")
            return
        if path.startswith("/sprite/") and path.endswith(".png"):
            model_id = urllib.parse.unquote(path[len("/sprite/"):-len(".png")])
            body = self.server.spritePng(model_id) if self.server.spritePng else None
            if not body:
                self.send_bytes(404, b"not found", "text/plain")
                return
            self.send_bytes(200, body, "image/png")
            return
        if path.startswith("/livery/") and path.endswith(".rgba"):
            root = self.server.livery_root
            name = urllib.parse.unquote(path[len("/livery/"):])
            if not root or os.path.basename(name) != name:
                self.send_bytes(404, b"not found", "text/plain")
                return
            full = os.path.join(root, name)
            try:
                with open(full, "rb") as handle:
                    body = handle.read()
            except OSError:
                self.send_bytes(404, b"not found", "text/plain")
                return
            self.send_bytes(200, body, "application/octet-stream")
            return
        if path.startswith("/models/"):
            relative = urllib.parse.unquote(path[len("/models/"):])
            root = os.path.realpath(self.server.models_root)
            full = os.path.realpath(os.path.join(root, relative))
            if not (full == root or full.startswith(root + os.sep)) or not full.lower().endswith(".glb"):
                self.send_bytes(404, b"not found", "text/plain")
                return
            try:
                with open(full, "rb") as handle:
                    body = handle.read()
            except OSError:
                self.send_bytes(404, b"not found", "text/plain")
                return
            self.send_bytes(200, body, "model/gltf-binary")
            return
        self.send_bytes(404, b"not found", "text/plain")


def bind_server(host, port):
    last = None
    for candidate in range(port, port + 20):
        try:
            httpd = ThreadingHTTPServer((host, candidate), ViewerHandler)
            return httpd, candidate
        except OSError as exc:
            last = exc
    raise SystemExit("Cannot bind a port in %d..%d: %s" % (port, port + 19, last))


def main():
    parser = argparse.ArgumentParser(description="Interactive GLB model viewer for reG2-3D")
    parser.add_argument("--models", default="",
                        help="folder of the models (default: the source tree's assets/models)")
    parser.add_argument("--specs", default=DEFAULT_SPECS, help="folder of the specs (tools/specs)")
    parser.add_argument("--atlases", default="",
                        help="folder of the sprite atlas packed from the game's dump (car_body.json + pages); "
                             "found automatically in $GTA2_DIR/$RECOMPLAUNCHER_DATA or the per-user reG2 folder "
                             "(addons/atlases, ...), assets/atlases or /tmp/atlases")
    parser.add_argument("--livery", default="",
                        help="folder of the runtime livery sheets dumped by tools/models/carsmith/lacquer.py --sheets "
                             "(livery_<sprite>.rgba); found automatically in $REG2_3D_LIVERY, the per-user reG2 "
                             "folder's livery, release/*/livery, assets/livery or /tmp/reg2-livery")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--no-open", action="store_true", help="do not open the browser automatically")
    args = parser.parse_args()

    models_root = os.path.abspath(args.models) if args.models else default_models_root()
    specs_root = os.path.abspath(args.specs)
    if not os.path.isdir(models_root):
        raise SystemExit("No such models folder: " + models_root)
    atlas_root = find_atlas(args.atlases or None)
    if args.atlases and not atlas_root:
        raise SystemExit("No sprite atlas (car_body.json) in: " + os.path.abspath(args.atlases))
    sprites = load_sprites(atlas_root) if atlas_root else {}
    catalog = build_catalog(models_root, specs_root, set(sprites))
    if not catalog["models"]:
        raise SystemExit("No .glb models found under " + models_root)
    livery_root = find_livery(args.livery or None)
    if args.livery and not livery_root:
        raise SystemExit("No livery sheets in: " + os.path.abspath(args.livery))
    def refresh_livery():
        """Attach (or clear) each car's livery sheet url from the folder as it is now."""
        sheets = load_livery(livery_root)
        for entry in catalog["models"]:
            index = entry.get("spriteIndex")
            if index is not None and index in sheets:
                entry["livery"] = "/livery/" + urllib.parse.quote(sheets[index])
            else:
                entry.pop("livery", None)
        return len(sheets)

    livery_count = refresh_livery()

    sprite_pngs = {}

    def sprite_for(model_id):
        if model_id not in sprite_pngs:
            entry = next((m for m in catalog["models"] if m["id"] == model_id), None)
            index = entry.get("spriteIndex") if entry else None
            sprite_pngs[model_id] = sprite_png(sprites.get(index)) if index is not None else None
        return sprite_pngs[model_id]

    httpd, port = bind_server(args.host, args.port)
    httpd.models_root = models_root
    httpd.catalog = catalog
    httpd.spritePng = sprite_for
    httpd.livery_root = livery_root
    httpd.refreshLivery = refresh_livery
    url = "http://%s:%d/" % (args.host, port)
    total = len(catalog["models"])
    print("reG2-3D model viewer: %d models in %d groups" % (total, len(catalog["groups"])))
    print("Models: %s" % models_root)
    if atlas_root:
        print("Sprites: %s (%d sprites from the game data)" % (atlas_root, len(sprites)))
    else:
        print("Sprites: no atlas found (pass --atlases <folder with car_body.json> to show the game's sprites)")
    if livery_root:
        print("Livery sheets: %s (%d sprites; press L in the viewer to toggle)" % (livery_root, livery_count))
    else:
        print("Livery sheets: none (run tools/models/carsmith/lacquer.py --sheets <folder>, then pass --livery <folder> "
              "or set REG2_3D_LIVERY to it)")
    print("Open: %s   (Ctrl+C stops)" % url)
    sys.stdout.flush()

    if not args.no_open:
        def open_browser():
            time.sleep(0.35)
            try:
                webbrowser.open(url)
            except Exception:
                pass
        threading.Thread(target=open_browser, daemon=True).start()

    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        print("\nClosing the viewer.")
    finally:
        httpd.server_close()


if __name__ == "__main__":
    main()
