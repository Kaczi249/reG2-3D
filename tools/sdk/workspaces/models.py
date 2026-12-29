"""The Models workspace: every .glb of assets/models, alone or as a grid of its group.

It shows what the browser page of tools/models/modelviewer.py shows, from the same catalogue: paint colours, the livery sheet
the game builds for a car, swinging doors, wireframe, a pedestrian for scale, the sprite's outline and its original art.
"""
import math
import os
import re

import numpy as np
import shiboken6
from PySide6 import QtCore, QtGui, QtOpenGL, QtWidgets
from PySide6.QtOpenGLWidgets import QOpenGLWidget

import modelviewer as catalogue  # tools/models
from mapeditor3d import make_program, set_uniform  # tools/editor3d
from workspaces import Workspace

GL_TRIANGLES, GL_LINES, GL_FLOAT, GL_UNSIGNED_INT = 0x0004, 0x0001, 0x1406, 0x1405
GL_DEPTH_TEST, GL_BLEND, GL_LEQUAL = 0x0B71, 0x0BE2, 0x0203
FOV = 38.0

PALETTE = {
    "car_paint": (0.72, 0.16, 0.14), "car_glass": (0.10, 0.13, 0.18), "car_trim": (0.16, 0.16, 0.17),
    "car_chrome": (0.78, 0.80, 0.84), "car_lamp": (1.00, 0.94, 0.68), "car_lamp_rear": (0.80, 0.10, 0.10),
    "car_underbody": (0.10, 0.10, 0.10), "car_tyre": (0.07, 0.07, 0.08), "car_rim": (0.72, 0.72, 0.76),
    "car_beacon_red": (0.92, 0.06, 0.05), "car_beacon_blue": (0.08, 0.28, 0.95), "car_beacon_amber": (1.00, 0.48, 0.04),
    "car_side": (0.55, 0.12, 0.12), "ped_shirt": (0.35, 0.45, 0.70), "ped_pants": (0.28, 0.28, 0.34),
    "ped_skin": (0.72, 0.53, 0.40), "ped_hair": (0.16, 0.11, 0.08), "ped_shoes": (0.20, 0.16, 0.12),
    "ped_sleeve": (0.55, 0.30, 0.25), "ped_lip": (0.48, 0.26, 0.22), "ped_iris": (0.14, 0.10, 0.07),
    "ped_pupil": (0.02, 0.02, 0.025), "ped_buckle": (0.58, 0.47, 0.22), "ped_sole": (0.09, 0.09, 0.10),
}
FAMILIES = ("car_paint", "car_glass", "car_beacon_red", "car_beacon_blue", "car_beacon_amber")
PAINTS = [("czerwony", (0.72, 0.16, 0.14)), ("niebieski", (0.14, 0.30, 0.62)), ("zielony", (0.16, 0.48, 0.24)),
          ("żółty", (0.82, 0.66, 0.12)), ("pomarańczowy", (0.80, 0.36, 0.10)), ("biały", (0.82, 0.82, 0.84)),
          ("czarny", (0.08, 0.08, 0.09)), ("szary", (0.42, 0.44, 0.48))]
GROUPS = {"cars": "Pojazdy", "peds": "Postacie", "vegetation": "Roślinność", "objects": "Obiekty", "weapons": "Broń"}

LAYOUT = [("aPos", 3), ("aNormal", 3), ("aColor", 3), ("aPaint", 1), ("aUv", 2), ("aDoor", 1), ("aHinge", 2), ("aSwing", 2)]
STRIDE = sum(n for _, n in LAYOUT)

VERT = """#version 330 core
in vec3 aPos; in vec3 aNormal; in vec3 aColor; in float aPaint; in vec2 aUv; in float aDoor; in vec2 aHinge; in vec2 aSwing;
uniform mat4 uViewProj; uniform mat4 uModel; uniform float uDoorOpen;
out vec3 vNormal; out vec3 vColor; out float vPaint; out vec3 vWorld; out vec2 vUv;
void main() {
  vec3 p = aPos, n = aNormal;
  // a door turns about its own hinge as in the game: a side or rear door about a vertical axis, a lift door about the roof line
  if (aDoor >= 0.0 && uDoorOpen > 0.0005) {
    float angle = uDoorOpen * aSwing.y * 1.30, c = cos(angle), s = sin(angle);
    if (aSwing.x > 0.5) {
      float side = aHinge.x < 0.0 ? -1.0 : 1.0;
      vec2 r = p.xy - aHinge;
      p.xy = aHinge + vec2(r.x * c - side * r.y * s, r.y * c + side * r.x * s);
      n = vec3(n.x * c - side * n.y * s, n.y * c + side * n.x * s, n.z);
    } else {
      vec2 r = p.xz - aHinge;
      p.xz = aHinge + vec2(r.x * c + r.y * s, -r.x * s + r.y * c);
      n = vec3(n.x * c + n.z * s, n.y, -n.x * s + n.z * c);
    }
  }
  vec4 world = uModel * vec4(p, 1.0);
  vWorld = world.xyz; vNormal = mat3(uModel) * n; vColor = aColor; vPaint = aPaint; vUv = aUv;
  gl_Position = uViewProj * world;
}"""
FRAG = """#version 330 core
uniform vec3 uPaint; uniform vec3 uEye; uniform sampler2D uSheet; uniform float uHasSheet;
in vec3 vNormal; in vec3 vColor; in float vPaint; in vec3 vWorld; in vec2 vUv;
out vec4 outColor;
void main() {
  vec3 n = normalize(vNormal), base = mix(vColor, uPaint, vPaint);
  if (uHasSheet > 0.5 && vPaint > 0.5) base = texture(uSheet, vUv).rgb;
  vec3 l1 = normalize(vec3(0.40, 0.85, 0.55)), l2 = normalize(vec3(-0.55, 0.45, -0.45));
  float spec = pow(max(dot(n, normalize(l1 + normalize(uEye - vWorld))), 0.0), 28.0) * 0.22;
  float light = 0.24 + 0.70 * max(dot(n, l1), 0.0) + 0.26 * max(dot(n, l2), 0.0) + 0.18 * (0.5 + 0.5 * n.y);
  outColor = vec4(base * light + vec3(spec), 1.0);
}"""
LINE_VERT = """#version 330 core
in vec3 aPos; uniform mat4 uViewProj; uniform mat4 uModel;
void main() { gl_Position = uViewProj * uModel * vec4(aPos, 1.0); }"""
LINE_FRAG = """#version 330 core
uniform vec4 uColor; out vec4 outColor;
void main() { outColor = uColor; }"""

_COMPONENTS = {5120: "i1", 5121: "u1", 5122: "<i2", 5123: "<u2", 5125: "<u4", 5126: "<f4"}
_WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def colour_of(name, factor):
    if name in PALETTE:
        return PALETTE[name]
    return next((PALETTE[f] for f in FAMILIES if name.startswith(f)), factor)


def accessor(gltf, blob, index):
    acc = gltf["accessors"][index]
    view = gltf["bufferViews"][acc["bufferView"]]
    dtype, width = np.dtype(_COMPONENTS[acc["componentType"]]), _WIDTH[acc["type"]]
    start = view.get("byteOffset", 0) + acc.get("byteOffset", 0)
    row = dtype.itemsize * width
    step = view.get("byteStride", row)
    if step == row:
        return np.frombuffer(blob, dtype, acc["count"] * width, start).reshape(-1, width)
    raw = np.frombuffer(blob, np.uint8, step * (acc["count"] - 1) + row, start)
    rows = np.lib.stride_tricks.as_strided(raw, (acc["count"], row), (step, 1))
    return rows.copy().view(dtype).reshape(-1, width)


def load_model(path):
    """-> (vertices as float32 rows of LAYOUT, triangle indices, number of door parts), in the file's own axes (y up)."""
    import json
    import struct
    data = open(path, "rb").read()
    if data[:4] != b"glTF":
        raise ValueError("to nie jest plik GLB: %s" % os.path.basename(path))
    at, gltf, blob = 12, None, b""
    while at + 8 <= len(data):
        size, kind = struct.unpack_from("<I4s", data, at)
        if kind == b"JSON":
            gltf = json.loads(data[at + 8:at + 8 + size])
        elif kind[:3] == b"BIN":
            blob = data[at + 8:at + 8 + size]
        at += 8 + size
    rows, tris, doors, base = [], [], [], 0
    materials = gltf.get("materials", [])
    for mesh in gltf.get("meshes", []):
        for prim in mesh.get("primitives", []):
            attrs = prim.get("attributes", {})
            if "POSITION" not in attrs:
                continue
            pos = accessor(gltf, blob, attrs["POSITION"]).astype(np.float32)
            v = np.zeros((len(pos), STRIDE), np.float32)
            v[:, 0:3] = pos
            v[:, 3:6] = accessor(gltf, blob, attrs["NORMAL"]) if "NORMAL" in attrs else (0, 1, 0)
            mat = materials[prim["material"]] if "material" in prim else {}
            name = mat.get("name", "")
            v[:, 6:9] = colour_of(name, mat.get("pbrMetallicRoughness", {}).get("baseColorFactor", [0.65] * 3)[:3])
            v[:, 9] = name.startswith("car_paint")
            if "TEXCOORD_0" in attrs:
                v[:, 10:12] = accessor(gltf, blob, attrs["TEXCOORD_0"])
            v[:, 12] = -1
            door = re.search(r"door_(\d)", name)
            if door:
                extras = mat.get("extras") or {}
                (x0, _, z0), (x1, y1, z1) = pos.min(0), pos.max(0)
                lift = extras.get("swing") == "up"
                doors.append(dict(v=v, door=int(door.group(1)), x=x0 if abs(x0) > abs(x1) else x1, lift=lift,
                                  z=y1 if lift else z1 if extras.get("hinge") == "rear" else z0))
            rows.append(v)
            index = accessor(gltf, blob, prim["indices"]).ravel() if "indices" in prim else np.arange(len(pos))
            tris.append(index.astype(np.uint32) + base)
            base += len(pos)
    if not rows:
        raise ValueError("model bez geometrii: %s" % os.path.basename(path))
    hinges = {}  # one per door and side: the panel and its window share it, or the glass slides off the panel
    for d in doors:
        h = hinges.setdefault((d["door"], d["x"] < 0), [d["x"], d["z"]])
        h[0] = d["x"] if abs(d["x"]) > abs(h[0]) else h[0]
        h[1] = max(h[1], d["z"]) if d["lift"] else min(h[1], d["z"])
    for d in doors:
        x, z = hinges[d["door"], d["x"] < 0]
        d["v"][:, 12] = d["door"]
        d["v"][:, 13:15] = x, z
        d["v"][:, 15:17] = d["lift"], 1 if d["lift"] or x >= 0 else -1
    return np.concatenate(rows), np.concatenate(tris), len(doors)


def edges_of(tris):
    pairs = np.sort(np.concatenate([tris.reshape(-1, 3)[:, [a, b]] for a, b in ((0, 1), (1, 2), (2, 0))]), axis=1)
    return np.unique(pairs[pairs[:, 0] != pairs[:, 1]], axis=0).astype(np.uint32)


def load_sheet(path):
    """A livery sheet the game dumped: "RGBA", width, height, pixels."""
    data = open(path, "rb").read()
    w, h = np.frombuffer(data, "<u4", 2, 4)
    if data[:4] != b"RGBA" or len(data) < 12 + int(w) * int(h) * 4:
        return None
    return QtGui.QImage(data[12:], int(w), int(h), int(w) * 4, QtGui.QImage.Format.Format_RGBA8888).copy()


def buffer(kind, array):
    out = QtOpenGL.QOpenGLBuffer(kind)
    out.create()
    out.bind()
    out.allocate(array.tobytes(), array.nbytes)
    out.release()
    return out


VERTEX, INDEX = QtOpenGL.QOpenGLBuffer.Type.VertexBuffer, QtOpenGL.QOpenGLBuffer.Type.IndexBuffer


class ModelScene(QOpenGLWidget):
    """The 3D picture: one model with its companions, or a grid of them."""

    failed = QtCore.Signal(str)

    def __init__(self, root, parent=None):
        super().__init__(parent)
        self.root = root
        self.cpu, self.gpu, self.sheets = {}, {}, {}  # file -> geometry; file -> buffers; path -> texture or None
        self.placed = []  # (catalogue entry, x, z)
        self.npc = None
        self.wire = self.outline = self.turning = False
        self.show_npc = self.livery = True
        self.doors = self.doors_to = 0.0
        self.paint = PAINTS[0][1]
        self.az, self.el, self.dist, self.target = math.radians(145), math.radians(20), 2.5, np.array([0, 0.2, 0.0])
        self.extent = 1.0
        self.single = True
        self._last = None
        self.prog = None
        self._context = None
        self.setMinimumSize(420, 360)
        self.setFocusPolicy(QtCore.Qt.FocusPolicy.StrongFocus)
        self.timer = QtCore.QTimer(self)
        self.timer.timeout.connect(self.step)

    # -- what to show --------------------------------------------------------------------------------------------------

    def geometry_of(self, entry):
        """The model's geometry; read again when the file has changed (a model that was just built)."""
        path = os.path.join(self.root, entry["file"])
        stamp = os.stat(path).st_mtime_ns
        if entry["file"] not in self.cpu or self.cpu[entry["file"]][0] != stamp:
            self.cpu[entry["file"]] = (stamp, *load_model(path))
        return self.cpu[entry["file"]]

    def show_entries(self, entries, gap=0.28):
        """One entry stands in the middle; several stand in rows, 1:1."""
        self.single = len(entries) == 1
        self.placed = []
        if self.single:
            self.placed = [(entries[0], 0.0, 0.0)]
        else:
            row = 1.7 * math.sqrt(sum((e["size"][0] + gap) * (e["size"][2] + gap) for e in entries))  # about as wide as the picture
            rows, line, wide = [], [], 0.0
            for e in entries:
                w = e["size"][0]
                if line and wide + gap + w > row:
                    rows.append((line, wide))
                    line, wide = [], 0.0
                wide += w + (gap if line else 0)
                line.append(e)
            if line:
                rows.append((line, wide))
            z = 0.0
            for line, wide in rows:
                deep, x = max(e["size"][2] for e in line), -wide / 2
                for e in line:
                    self.placed.append((e, x + e["size"][0] / 2, z + deep / 2))
                    x += e["size"][0] + gap
                z += deep + gap
            self.placed = [(e, x, zz - z / 2) for e, x, zz in self.placed]
        self.fit()

    def fit(self):
        if not self.placed:
            self.update()
            return
        low = np.min([np.array(e["min"]) + (x, 0, z) for e, x, z in self.placed], axis=0)
        high = np.max([np.array(e["max"]) + (x, 0, z) for e, x, z in self.placed], axis=0)
        self.extent = max(1.0, max(high[0] - low[0], high[2] - low[2]) * 0.75)
        if self.single and self.show_npc:
            high[0] += 0.24
        self.target = (low + high) / 2
        self.dist = max(0.15, float(np.linalg.norm(high - low)) / 2) / math.sin(math.radians(FOV) / 2) * 1.12
        self.az, self.el = (math.radians(145), math.radians(20)) if self.single else (math.radians(160), math.radians(36))
        self.update()

    def set_turning(self, on):
        self.turning = on
        self.run_timer()

    def set_doors(self, wide):
        self.doors_to = 1.0 if wide else 0.0
        self.run_timer()

    def run_timer(self):
        moving = self.turning or self.doors != self.doors_to
        if moving and not self.timer.isActive():
            self.timer.start(16)
        elif not moving:
            self.timer.stop()

    def step(self):
        if self.turning:
            self.az += 0.005
        self.doors += (self.doors_to - self.doors) * 0.16
        if abs(self.doors_to - self.doors) < 0.002:
            self.doors = self.doors_to
        self.run_timer()
        self.update()

    # -- OpenGL ----------------------------------------------------------------------------------------------------------

    def initializeGL(self):
        self.gpu, self.sheets = {}, {}  # a new context: the old one's buffers are gone
        self.prog = make_program(VERT, FRAG, [(name, i) for i, (name, _) in enumerate(LAYOUT)])
        self.lines = make_program(LINE_VERT, LINE_FRAG, [("aPos", 0)])
        self.vao = QtOpenGL.QOpenGLVertexArrayObject()
        self.vao.create()
        t = [i / 5 for i in range(-5, 6)]
        grid = [p for v in t for p in ((-1, 0, v), (1, 0, v), (v, 0, -1), (v, 0, 1))]
        self.floor = buffer(VERTEX, np.array(grid, np.float32))
        ring = [(-.5, 0, -.5), (.5, 0, -.5), (.5, 0, .5), (-.5, 0, .5)]
        self.ring = buffer(VERTEX, np.array([p for a, b in zip(ring, ring[1:] + ring[:1]) for p in (a, b)], np.float32))
        if self._context is not self.context():
            self._context = self.context()
            self._context.aboutToBeDestroyed.connect(self.release_gl)

    def release_gl(self):
        if self._context is None:
            return
        self.makeCurrent()
        for item in self.gpu.values():
            for key in ("vertices", "triangles", "edges"):
                if item[key] is not None:
                    item[key].destroy()
        for tex in self.sheets.values():
            if tex is not None:
                tex.destroy()
        self.floor.destroy()
        self.ring.destroy()
        self.vao.destroy()
        self.gpu, self.sheets, self.prog, self._context = {}, {}, None, None
        self.doneCurrent()

    def uploaded(self, entry):
        stamp, vertices, tris, doors = self.geometry_of(entry)
        item = self.gpu.get(entry["file"])
        if item is None or item["stamp"] != stamp:
            item = dict(stamp=stamp, vertices=buffer(VERTEX, vertices), triangles=buffer(INDEX, tris), count=len(tris),
                        edges=None, edge_count=0, doors=doors)
            self.gpu[entry["file"]] = item
        if self.wire and item["edges"] is None:
            pairs = edges_of(tris)
            item["edges"], item["edge_count"] = buffer(INDEX, pairs), pairs.size
        return item

    def sheet_of(self, entry):
        path = entry.get("liveryFile")
        if not path or not self.livery:
            return None
        if path not in self.sheets:
            image = load_sheet(path)
            tex = None
            if image is not None:
                tex = QtOpenGL.QOpenGLTexture(image)
                tex.setMinMagFilters(QtOpenGL.QOpenGLTexture.Filter.Linear, QtOpenGL.QOpenGLTexture.Filter.Linear)
                tex.setWrapMode(QtOpenGL.QOpenGLTexture.WrapMode.ClampToEdge)
            self.sheets[path] = tex
        return self.sheets[path]

    def eye(self):
        c = math.cos(self.el)
        return self.target + np.array([math.sin(self.az) * c, math.sin(self.el), math.cos(self.az) * c]) * self.dist

    def paintGL(self):
        f = self.context().functions()
        f.glClearColor(0.07, 0.085, 0.105, 1.0)
        f.glClear(0x4100)
        f.glEnable(GL_DEPTH_TEST)
        f.glDepthFunc(GL_LEQUAL)
        view = QtGui.QMatrix4x4()
        view.perspective(FOV, self.width() / max(1, self.height()), 0.02, 200.0)
        eye = [float(v) for v in self.eye()]
        view.lookAt(QtGui.QVector3D(*eye), QtGui.QVector3D(*[float(v) for v in self.target]), QtGui.QVector3D(0, 1, 0))
        self.vao.bind()
        place = QtGui.QMatrix4x4()
        place.scale(self.extent)
        self.draw_lines(f, view, place, self.floor, 44, (0.24, 0.28, 0.34, 1.0))
        broken = ""
        for entry, x, z in self.placed:
            try:
                item = self.uploaded(entry)
            except (OSError, ValueError, KeyError, IndexError) as error:
                broken = "%s: %s" % (entry["file"], error)
                continue
            place = QtGui.QMatrix4x4()
            place.translate(x, 0, z)
            self.draw_model(f, view, place, item, eye, self.sheet_of(entry))
            if self.wire:
                f.glEnable(GL_BLEND)
                f.glBlendFunc(0x0302, 0x0303)
                self.draw_lines(f, view, place, item["vertices"], item["edge_count"], (0.92, 0.95, 1.0, 0.55), item["edges"])
                f.glDisable(GL_BLEND)
            if self.outline and entry["sprite"]:
                place.translate(0, 0.006, 0)
                place.scale(entry["sprite"][0], 1, entry["sprite"][1])
                self.draw_lines(f, view, place, self.ring, 8, (1.0, 0.78, 0.20, 1.0))
        if self.single and self.show_npc and self.npc and self.placed:
            place = QtGui.QMatrix4x4()
            scale = catalogue.NPC_HEIGHT / max(0.01, self.npc["size"][1])
            place.translate(self.placed[0][0]["max"][0] + 0.24, -self.npc["min"][1] * scale, 0)
            place.scale(scale)
            self.draw_model(f, view, place, self.uploaded(self.npc), eye, None)
        self.vao.release()
        if broken:
            self.failed.emit(broken)

    def draw_model(self, f, view, place, item, eye, sheet):
        prog = self.prog
        prog.bind()
        set_uniform(prog, "uViewProj", view)
        set_uniform(prog, "uModel", place)
        set_uniform(prog, "uPaint", *self.paint)
        set_uniform(prog, "uEye", *eye)
        set_uniform(prog, "uDoorOpen", self.doors if item["doors"] else 0.0)
        set_uniform(prog, "uHasSheet", 1.0 if sheet else 0.0)
        if sheet:
            sheet.bind(0)
            set_uniform(prog, "uSheet", 0)
        item["vertices"].bind()
        at = 0
        for i, (_, n) in enumerate(LAYOUT):
            prog.enableAttributeArray(i)
            prog.setAttributeBuffer(i, GL_FLOAT, at * 4, n, STRIDE * 4)
            at += n
        item["triangles"].bind()
        f.glDrawElements(GL_TRIANGLES, item["count"], GL_UNSIGNED_INT, shiboken6.VoidPtr(0))
        for i in range(1, len(LAYOUT)):
            prog.disableAttributeArray(i)

    def draw_lines(self, f, view, place, vertices, count, colour, index=None):
        prog = self.lines
        prog.bind()
        set_uniform(prog, "uViewProj", view)
        set_uniform(prog, "uModel", place)
        set_uniform(prog, "uColor", *colour)
        vertices.bind()
        prog.enableAttributeArray(0)
        prog.setAttributeBuffer(0, GL_FLOAT, 0, 3, STRIDE * 4 if index else 12)
        if index:
            index.bind()
            f.glDrawElements(GL_LINES, count, GL_UNSIGNED_INT, shiboken6.VoidPtr(0))
        else:
            f.glDrawArrays(GL_LINES, 0, count)

    # -- the mouse -------------------------------------------------------------------------------------------------------

    def mousePressEvent(self, ev):
        self._last = ev.position()

    def mouseMoveEvent(self, ev):
        if self._last is None:
            return
        dx, dy = ev.position().x() - self._last.x(), ev.position().y() - self._last.y()
        self._last = ev.position()
        pan = ev.buttons() & (QtCore.Qt.MouseButton.RightButton | QtCore.Qt.MouseButton.MiddleButton) \
            or ev.modifiers() & QtCore.Qt.KeyboardModifier.ShiftModifier
        if pan:
            ahead = self.target - self.eye()
            ahead /= np.linalg.norm(ahead)
            right = np.cross(ahead, (0, 1, 0))
            right /= np.linalg.norm(right)
            self.target = self.target + (np.cross(right, ahead) * dy - right * dx) * self.dist * 0.0018
        else:
            self.az -= dx * 0.008
            self.el = max(-0.25, min(1.45, self.el + dy * 0.008))
        self.update()

    def mouseReleaseEvent(self, _ev):
        self._last = None

    def mouseDoubleClickEvent(self, _ev):
        self.fit()

    def wheelEvent(self, ev):
        self.dist = max(0.08, min(80.0, self.dist * math.exp(-ev.angleDelta().y() * 0.0012)))
        self.update()


class ModelsPanel(QtWidgets.QWidget):
    """The list, the toolbar and the picture; it stands alone too (the map editor opens it as a window)."""

    def __init__(self, parent=None):
        super().__init__(parent)
        root = catalogue.default_models_root()
        self.sprites = catalogue.load_sprites(catalogue.find_atlas())
        self.catalog = catalogue.build_catalog(root, catalogue.DEFAULT_SPECS, set(self.sprites))
        self.sheet_root = catalogue.find_livery()
        sheets = catalogue.load_livery(self.sheet_root)
        for m in self.catalog["models"]:
            if m["spriteIndex"] in sheets:
                m["liveryFile"] = os.path.join(self.sheet_root, sheets[m["spriteIndex"]])
        self.scene = ModelScene(root, self)
        self.scene.failed.connect(lambda text: self.info.setText(text))
        self.scene.npc = next((m for m in self.catalog["models"] if m["group"] == "peds"), None)
        self.grid = False

        side = QtWidgets.QWidget()
        side.setFixedWidth(290)
        column = QtWidgets.QVBoxLayout(side)
        column.setContentsMargins(6, 6, 0, 6)
        self.group = QtWidgets.QComboBox()
        for g in self.catalog["groups"]:
            self.group.addItem("%s (%d)" % (GROUPS.get(g["id"], g["label"]), g["count"]), g["id"])
        self.search = QtWidgets.QLineEdit()
        self.search.setPlaceholderText("Szukaj modelu lub typu…")
        self.search.setClearButtonEnabled(True)
        self.list = QtWidgets.QListWidget()
        self.info = QtWidgets.QLabel()
        self.info.setWordWrap(True)
        self.sprite = QtWidgets.QLabel()
        for w in (self.group, self.search):
            column.addWidget(w)
        column.addWidget(self.list, 1)
        column.addWidget(self.info)
        column.addWidget(self.sprite)

        tools = QtWidgets.QToolBar()
        self.actions_by_key = {}
        for key, text, tip, on, slot in (
                ("G", "Siatka", "Wszystkie modele grupy obok siebie", False, self.set_grid),
                ("A", "Obrót", "Model obraca się sam", False, self.scene.set_turning),
                ("W", "Krawędzie", "Siatka trójkątów", False, lambda v: self.option("wire", v)),
                ("N", "Postać", "Przechodzień dla skali", True, lambda v: self.option("show_npc", v)),
                ("S", "Obrys sprite'a", "Rzut oryginalnego sprite'a na ziemi", False, lambda v: self.option("outline", v)),
                ("L", "Lakier z gry", "Arkusz lakieru zrzucony z gry (tools/models/carsmith/lacquer.py --sheets)", True,
                 lambda v: self.option("livery", v)),
                ("D", "Drzwi", "Otwórz albo zamknij drzwi", False, self.scene.set_doors),
                ("R", "Kamera", "Ustaw kamerę od nowa", None, self.scene.fit)):
            action = QtGui.QAction("%s (%s)" % (text, key), self)
            action.setToolTip(tip)
            action.setShortcut(QtGui.QKeySequence(key))
            action.setShortcutContext(QtCore.Qt.ShortcutContext.WidgetWithChildrenShortcut)
            if on is None:
                action.triggered.connect(lambda _=False, s=slot: s())
            else:
                action.setCheckable(True)
                action.setChecked(on)
                action.toggled.connect(slot)
            tools.addAction(action)
            self.addAction(action)
            self.actions_by_key[key] = action
        tools.addSeparator()
        self.swatches = QtWidgets.QButtonGroup(self)
        for i, (name, rgb) in enumerate(PAINTS):
            b = QtWidgets.QToolButton()
            b.setCheckable(True)
            b.setChecked(i == 0)
            b.setToolTip("Lakier: %s" % name)
            pix = QtGui.QPixmap(16, 16)
            pix.fill(QtGui.QColor.fromRgbF(*rgb))
            b.setIcon(QtGui.QIcon(pix))
            b.clicked.connect(lambda _=False, c=rgb: self.option("paint", c))
            self.swatches.addButton(b)
            tools.addWidget(b)

        right = QtWidgets.QVBoxLayout()
        right.addWidget(tools)
        right.addWidget(self.scene, 1)
        row = QtWidgets.QHBoxLayout(self)
        row.setContentsMargins(0, 0, 0, 0)
        row.addWidget(side)
        row.addLayout(right, 1)
        self.group.currentIndexChanged.connect(self.refill)
        self.search.textChanged.connect(self.refill)
        self.list.currentRowChanged.connect(self.show_current)
        self.refill()

    def entries(self):
        words = self.search.text().strip().lower()
        return [m for m in self.catalog["models"] if m["group"] == self.group.currentData()
                and words in ("%s %s %s" % (m["id"], m["name"], m["sub"])).lower()]

    def refill(self):
        self.shown = self.entries()
        self.list.blockSignals(True)
        self.list.clear()
        for m in self.shown:
            item = QtWidgets.QListWidgetItem("%s\n%s · %d trójkątów" % (m["name"], m["id"].split("/")[1], m["tris"]))
            self.list.addItem(item)
        self.list.setCurrentRow(0 if self.shown else -1)
        self.list.blockSignals(False)
        self.show_current()

    def set_grid(self, on):
        self.grid = on
        self.show_current()

    def option(self, name, value):
        setattr(self.scene, name, value)
        self.scene.update()

    def show_current(self, _row=None):
        row = self.list.currentRow()
        if self.grid and self.sender() is self.list and 0 <= row:
            self.actions_by_key["G"].setChecked(False)  # a click on a name leaves the grid; that calls this again
            return
        if not self.shown:
            self.scene.placed = []
            self.scene.update()
            self.info.setText("Nic nie pasuje.")
            self.sprite.clear()
            return
        if self.grid:
            cars = self.group.currentData() == "cars"
            self.scene.show_entries(self.shown, 0.28 if cars else 0.18)
            self.info.setText("Siatka: %d modeli w skali 1:1. Kliknij nazwę, żeby zobaczyć jeden." % len(self.shown))
            self.sprite.clear()
            return
        m = self.shown[max(0, row)]
        self.scene.show_entries([m])
        w, h, l = m["size"]
        lines = ["<b>%s</b>  %s" % (m["name"], m["sub"]), "%.2f × %.2f × %.2f (szer. × wys. × dł.)" % (w, h, l),
                 "%d trójkątów · wysokość %.0f%% postaci" % (m["tris"], h / catalogue.NPC_HEIGHT * 100)]
        if m["sprite"]:
            lines.append("Rzut sprite'a: %.2f × %.2f" % tuple(m["sprite"]))
            lines.append("Lakier z gry: %s" % ("jest" if m.get("liveryFile") else "brak zrzutu"))
        self.info.setText("<br>".join(lines))
        png = catalogue.sprite_png(self.sprites.get(m["spriteIndex"])) if m["spriteIndex"] in self.sprites else None
        pix = QtGui.QPixmap()
        if png and pix.loadFromData(png):
            self.sprite.setPixmap(pix.scaledToHeight(118))
        else:
            self.sprite.clear()

    def keyPressEvent(self, ev):
        step = {QtCore.Qt.Key.Key_Right: 1, QtCore.Qt.Key.Key_Left: -1}.get(ev.key())
        if step and self.shown:
            self.list.setCurrentRow((self.list.currentRow() + step) % len(self.shown))
        else:
            super().keyPressEvent(ev)


class Models(Workspace):
    id, title, hint, order = "models", "Modele", "Modele 3D gry: pojazdy, postacie, obiekty", 30

    def build(self):
        return ModelsPanel()

    def activated(self):
        self.widget.scene.setFocus()

    def closing(self):
        if self.widget is not None:
            self.widget.scene.release_gl()
        return True


WORKSPACE = Models
