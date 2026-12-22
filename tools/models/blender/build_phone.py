# Builds the phone booth model the 3D view stands in for the game's phone objects (obj_0.glb).
#
#   blender -b --factory-startup --python tools/blender/build_phone.py -- <out.glb>
#
# The authoring space is the glTF one the exporter writes as it is: x is depth (front at -x, the back wall at +x),
# y is up and z is the width. The game's model shader turns glTF (x, y, z) into level (x, -z, y) and rotates by the
# sprite's own angle with (x*c + y*s, -x*s + y*c); the phone objects carry rotation 360 (90 degrees), which maps
# local -x onto level +y (south) — the side the game's top-down sprite draws the booth's open front on. Building
# the open front on -x therefore keeps the model turned the same way as the sprite at every angle the map gives a
# phone.
#
# The shape is read off the game's own phone sprite (`REG2_3D_DUMPATLAS`, code_obj1 sprites 510..512, 32 x 30 px,
# opaque art 25 x 29 px = 0.39 x 0.453 cells; the four gang phones are palette remaps of the same art). Turned the
# way the map draws it (rotation 90) it is a U open to the south: two blue side walls 3 px thick (the sprite's
# frame blue 66, 132, 206; their inner faces shadowed to 33..60), a back wall at the north carrying the handset
# lying horizontally (16 px, beige 206, 189, 173 when idle, orange 252, 117, 16 on the ringing frames 511/512) and,
# in front of that wall, the wide cream payphone console (23 px across, the sprite's 189..221 beige) with a dark
# keypad block, a pale cyan lit plate (174, 226, 242) and chrome coin hardware at its ends. The booth stands 0.446
# cells high, about 1.25 of a pedestrian.
# The boxes are authored at the old size (0.484 wide, 0.457 deep, 0.62 tall) and scaled by (DEPTH_SCALE,
# HEIGHT_SCALE, WIDTH_SCALE) and shifted by (DEPTH_OFFSET, WIDTH_OFFSET) in add_box and the helpers below, so the
# booth's plan outline lands exactly on the sprite's opaque art as the map draws it (rotation 360 a quarter turn):
# world x from -14 to +15 px and world y from -16 to +9 px around the object position (64 px to the cell) — the
# sprite's canvas is 32 x 30 px and its art is not centred in it, so the model sits off the object's centre too.
# The model must therefore take glTF x (depth, back wall at +x) from -0.140625 to +0.25 and glTF z (width) from
# -0.234375 to +0.21875. Laid over the sprite from straight above, the booth springs from the same spot as the art,
# with its open front where the sprite's two side arms stop. There is no floor plate: the alcove is a U, as the
# sprite's silhouette is, and a floor would only fill the opening the sprite shows.
import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector

args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
out_glb = args[0] if args else os.path.join(
    os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))), "assets", "models", "objects", "obj_0.glb")

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'

MATERIALS = ["booth_frame", "booth_dark", "booth_steel", "booth_sign", "booth_handset",
             "booth_label", "booth_ink", "booth_steel_dark", "booth_key",
             "booth_cream", "booth_display", "booth_chrome", "booth_rubber", "booth_inner"]
FRAME, DARK, STEEL, SIGN, HANDSET, LABEL, INK, STEEL_DARK, KEY, CREAM, DISPLAY, CHROME, RUBBER, INNER = range(14)
BASE_COLOUR = {
    # Frame blue from the sprite (66, 132, 206). The renderer paints the gang colour over it at draw time
    # (ReadPhoneLook), so this value is the preview's and the fallback's.
    "booth_frame": (0.26, 0.52, 0.81),
    "booth_dark": (0.028, 0.036, 0.048),
    "booth_steel": (0.42, 0.44, 0.47),
    "booth_sign": (0.78, 0.73, 0.58),
    # The sprite's idle handset is beige (206, 189, 173); while ringing it flashes orange. The renderer paints the
    # handset slot from the sprite frame the game is showing.
    "booth_handset": (0.80, 0.75, 0.68),
    "booth_label": (0.66, 0.63, 0.54),
    "booth_ink": (0.045, 0.075, 0.15),
    "booth_steel_dark": (0.16, 0.18, 0.21),
    "booth_key": (0.58, 0.60, 0.58),
    "booth_cream": (0.72, 0.66, 0.58),     # payphone console housing: sprite (189, 173, 156) up to (221, 206, 189)
    "booth_display": (0.60, 0.82, 0.92),   # the pale cyan lit plate in the sprite (174, 226, 242)
    "booth_chrome": (0.74, 0.76, 0.79),
    "booth_rubber": (0.055, 0.058, 0.064),
    "booth_inner": (0.10, 0.15, 0.21),     # shadowed inner faces of the side walls, sprite (33, 48, 64)
}
METALLIC = {"booth_frame": 0.25, "booth_steel": 0.65, "booth_steel_dark": 0.55, "booth_key": 0.15,
            "booth_chrome": 0.85}
ROUGHNESS = {"booth_steel": 0.32, "booth_steel_dark": 0.38, "booth_key": 0.42, "booth_handset": 0.38,
             "booth_label": 0.7, "booth_chrome": 0.22, "booth_rubber": 0.80, "booth_display": 0.25}
for name in MATERIALS:
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        r, g, b = BASE_COLOUR[name]
        bsdf.inputs["Base Color"].default_value = (r, g, b, 1.0)
        bsdf.inputs["Metallic"].default_value = METALLIC.get(name, 0.0)
        bsdf.inputs["Roughness"].default_value = ROUGHNESS.get(name, 0.45)
    mat.diffuse_color = BASE_COLOUR[name] + (1.0,)

bm = bmesh.new()

# The authoring extents (x -0.225..0.232, z -0.242..0.242) brought to the sprite's exact footprint and position:
# depth 0.390625 cells from -0.140625 to +0.25, width 0.453125 cells from -0.234375 to +0.21875, and the height to
# the pedestrian model's (0.446).
DEPTH_SCALE = 0.390625 / 0.457
DEPTH_OFFSET = -0.140625 - (-0.225) * DEPTH_SCALE
HEIGHT_SCALE = 0.72
WIDTH_SCALE = 0.453125 / 0.484
WIDTH_OFFSET = -0.234375 - (-0.242) * WIDTH_SCALE


def to_blender(p):
    # Authoring space is glTF's own (x depth, y up, z width); Blender is Z-up and the exporter turns it back.
    return Vector((p[0], -p[2], p[1]))


def add_box(x0, x1, y0, y1, z0, z1, material):
    """An axis-aligned box with outward-facing quads (the space is right-handed, so the windings carry)."""
    x0, x1 = x0 * DEPTH_SCALE + DEPTH_OFFSET, x1 * DEPTH_SCALE + DEPTH_OFFSET
    y0, y1 = y0 * HEIGHT_SCALE, y1 * HEIGHT_SCALE
    z0, z1 = z0 * WIDTH_SCALE + WIDTH_OFFSET, z1 * WIDTH_SCALE + WIDTH_OFFSET
    corners = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
               (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    v = [bm.verts.new(to_blender(c)) for c in corners]
    faces = [
        (v[1], v[2], v[6], v[5]),  # +x
        (v[0], v[4], v[7], v[3]),  # -x
        (v[3], v[7], v[6], v[2]),  # +y
        (v[0], v[1], v[5], v[4]),  # -y
        (v[4], v[5], v[6], v[7]),  # +z
        (v[0], v[3], v[2], v[1]),  # -z
    ]
    for idx in faces:
        f = bm.faces.new(idx)
        f.material_index = material
        f.smooth = False


def P(x, y, z):
    """An authoring-space point in the model's final coordinates (the scales and offsets of add_box applied)."""
    return Vector((x * DEPTH_SCALE + DEPTH_OFFSET, y * HEIGHT_SCALE, z * WIDTH_SCALE + WIDTH_OFFSET))


RADIUS_SCALE = (DEPTH_SCALE + HEIGHT_SCALE + WIDTH_SCALE) / 3.0


def add_face_verts(verts, material, outward, smooth=False):
    f = bm.faces.new(verts)
    f.material_index = material
    f.smooth = smooth
    f.normal_update()
    if f.normal.dot(to_blender(outward)) < 0.0:
        f.normal_flip()
    return f


def tube_final(rings, sides, material, cap_start=True, cap_end=True):
    """A tube through (centre, radius) rings already in final coordinates: the handset handle and cord, the cups."""
    n = len(rings)
    frames = []
    for i, (c, _r) in enumerate(rings):
        nxt = rings[min(i + 1, n - 1)][0]
        prv = rings[max(i - 1, 0)][0]
        d = nxt - prv
        d = d / d.length if d.length > 1e-9 else Vector((1.0, 0.0, 0.0))
        ref = Vector((0.0, 0.0, 1.0)) if abs(d.z) < 0.9 else Vector((1.0, 0.0, 0.0))
        u = d.cross(ref)
        u = u / u.length if u.length > 1e-9 else Vector((1.0, 0.0, 0.0))
        v = d.cross(u)
        v = v / v.length if v.length > 1e-9 else Vector((0.0, 1.0, 0.0))
        frames.append((u, v, d))
    ring_vs = []
    for i, (c, r) in enumerate(rings):
        u, v, _d = frames[i]
        ring_vs.append([bm.verts.new(to_blender(c + (u * math.cos(2.0 * math.pi * s / sides) +
                                                      v * math.sin(2.0 * math.pi * s / sides)) * r))
                        for s in range(sides)])
    for i in range(n - 1):
        ua, va, _da = frames[i]
        ub, vb, _db = frames[i + 1]
        for s in range(sides):
            j = (s + 1) % sides
            a = 2.0 * math.pi * (s + 0.5) / sides
            outward = (ua * math.cos(a) + va * math.sin(a)) + (ub * math.cos(a) + vb * math.sin(a))
            add_face_verts([ring_vs[i][s], ring_vs[i][j], ring_vs[i + 1][j], ring_vs[i + 1][s]],
                           material, outward, True)
    if cap_start:
        add_face_verts(list(reversed(ring_vs[0])), material, -frames[0][2])
    if cap_end:
        add_face_verts(ring_vs[-1], material, frames[-1][2])


def add_cylinder_y(cx, cz, y0, y1, radius, sides, material):
    """An upright prism: the bolt heads on the side caps."""
    c = P(cx, 0.0, cz)
    r = radius * RADIUS_SCALE
    y0, y1 = y0 * HEIGHT_SCALE, y1 * HEIGHT_SCALE
    lo = [bm.verts.new(to_blender(Vector((c.x + math.cos(2.0 * math.pi * s / sides) * r, y0,
                                          c.z + math.sin(2.0 * math.pi * s / sides) * r)))) for s in range(sides)]
    hi = [bm.verts.new(to_blender(Vector((c.x + math.cos(2.0 * math.pi * s / sides) * r, y1,
                                          c.z + math.sin(2.0 * math.pi * s / sides) * r)))) for s in range(sides)]
    for s in range(sides):
        j = (s + 1) % sides
        a = 2.0 * math.pi * (s + 0.5) / sides
        add_face_verts([lo[s], lo[j], hi[j], hi[s]], material, (math.cos(a), 0.0, math.sin(a)), True)
    add_face_verts(list(reversed(lo)), material, (0.0, -1.0, 0.0))
    add_face_verts(hi, material, (0.0, 1.0, 0.0))


def helix_final(start, end, turns, coil_r, wire_r, sides, material, per_turn=6):
    """A coiled cord: a wire helix wound around the straight axis from start to end (final coordinates)."""
    d = (end - start).normalized()
    ref = Vector((0.0, 0.0, 1.0)) if abs(d.z) < 0.9 else Vector((1.0, 0.0, 0.0))
    u = d.cross(ref).normalized()
    v = d.cross(u).normalized()
    steps = max(8, int(turns * per_turn))
    rings = []
    for i in range(steps + 1):
        t = i / float(steps)
        a = 2.0 * math.pi * turns * t
        c = start.lerp(end, t) + (u * math.cos(a) + v * math.sin(a)) * coil_r
        rings.append((c, wire_r))
    tube_final(rings, sides, material, cap_start=True, cap_end=True)


# ---- the shell: the blue open alcove from the top-down sprite, dressed with the hooded payphone's mouldings ----
# The top-down sprite is a U of blue frame with the phone and its handset visible inside, so the front and the
# interior stay open (no doors, no roof slab over the whole alcove). The hood is only a lip over the back wall:
# it gives the payphone the silhouette of the reference art while leaving the handset visible from above.

# Back wall: full width, 0.07 thick (the thick blue band in the sprite), one storey-and-a-bit tall.
add_box(0.155, 0.225, 0.000, 0.590, -0.235, 0.235, FRAME)
# Side walls: full depth, 0.045 thick (the blue side bars), a little lower than the back wall.
add_box(-0.225, 0.225, 0.000, 0.540, -0.235, -0.190, FRAME)
add_box(-0.225, 0.225, 0.000, 0.540, 0.190, 0.235, FRAME)
# Slim top caps on the side walls, with rounded shoulders where they meet the hood.
add_box(-0.225, 0.155, 0.540, 0.558, -0.235, -0.190, FRAME)
add_box(-0.225, 0.155, 0.540, 0.558, 0.190, 0.235, FRAME)
add_box(-0.030, 0.155, 0.558, 0.578, -0.235, -0.190, FRAME)
add_box(-0.030, 0.155, 0.558, 0.578, 0.190, 0.235, FRAME)
# Hood over the back wall: a stepped lip projecting forward above the handset, not a roof over the alcove.
add_box(0.075, 0.155, 0.585, 0.608, -0.220, 0.220, FRAME)
add_box(0.055, 0.080, 0.565, 0.590, -0.222, 0.222, FRAME)
add_box(0.150, 0.230, 0.590, 0.620, -0.240, 0.240, FRAME)
# Raised mouldings and bolts on the outside faces of the side panels.
for sz in (-1, 1):
    z0, z1 = (0.235, 0.238) if sz > 0 else (-0.238, -0.235)
    b0, b1 = (0.238, 0.240) if sz > 0 else (-0.240, -0.238)
    add_box(-0.175, 0.120, 0.040, 0.500, z0, z1, FRAME)
    for bx in (-0.150, 0.095):
        for by in (0.065, 0.475):
            add_box(bx - 0.008, bx + 0.008, by - 0.008, by + 0.008, b0, b1, STEEL_DARK)
# Two mounting brackets on the top, with their bolt heads.
for bz in (-0.165, 0.125):
    add_box(0.155, 0.212, 0.600, 0.620, bz, bz + 0.040, STEEL)
    add_box(0.150, 0.158, 0.605, 0.615, bz + 0.012, bz + 0.028, DARK)

# Sign strip on the hood's front lip: a cream plate in a dark bezel, the print read as nine ink blocks of uneven
# width like lettering (the sprite has a pale band across the top; the print has no legible characters at 32 px).
add_box(0.053, 0.058, 0.563, 0.592, -0.156, 0.156, DARK)
add_box(0.046, 0.056, 0.567, 0.588, -0.150, 0.150, SIGN)
for i in range(9):
    zc = -0.116 + i * 0.029
    w = 0.0085 + 0.0025 * ((i * 5 + 1) % 3)
    add_box(0.041, 0.048, 0.573, 0.582, zc - w, zc + w, INK)
# Corner bolts on the front ends of the side caps (the sprite's small nubs at the open corners).
for sz in (-1, 1):
    add_cylinder_y(-0.205, 0.2125 * sz, 0.556, 0.566, 0.014, 8, STEEL_DARK)

# Dark kick plate along the outside of the shell: the bottom of every wall is the dirtiest part of the booth, and a
# darker band there also keeps the pale pavement from being reflected up the panels.
add_box(0.225, 0.232, 0.000, 0.030, -0.238, 0.238, DARK)
for sz in (-1, 1):
    kz0, kz1 = (0.235, 0.242) if sz > 0 else (-0.242, -0.235)
    add_box(-0.225, 0.225, 0.000, 0.030, kz0, kz1, DARK)
# Panel seams across the side walls and the back: a shallow recessed groove reads as sheet metal bolted together.
for sz in (-1, 1):
    gz0, gz1 = (0.235, 0.2375) if sz > 0 else (-0.2375, -0.235)
    add_box(-0.220, 0.220, 0.258, 0.268, gz0, gz1, DARK)
    add_box(-0.220, 0.220, 0.500, 0.510, gz0, gz1, DARK)
add_box(0.225, 0.228, 0.258, 0.268, -0.235, 0.235, DARK)
add_box(0.225, 0.228, 0.500, 0.510, -0.235, 0.235, DARK)

# ---- the alcove: dark inner faces, and no floor --------------------------------------------------------------
# The sprite's inner wall faces are the shadowed blue-grey of the alcove, so the liners are a separate material from
# the gang-coloured outer walls. The booth has no floor plate and no ribs: the sprite's plan silhouette is a U open
# to the south, and a floor under the alcove would fill the opening when the model is laid over the sprite from
# above.
for sz in (-1, 1):
    z0, z1 = (0.184, 0.191) if sz > 0 else (-0.191, -0.184)
    add_box(-0.218, 0.152, 0.022, 0.498, z0, z1, INNER)

# ---- the wide cream payphone console against the back wall, facing the open front (-x) ------------------------
# The sprite's beige block spans the alcove between the side walls: a cream cabinet with a chrome-edged top lid,
# steel end caps, a dark keypad in the middle, the pale cyan lit plate at the left end, the chrome coin slot and
# the coin return at the right end, and an instruction plate with printed ink lines; a stainless shelf runs under
# it. A dark backboard sits between the cabinet and the blue back wall.
add_box(0.146, 0.158, 0.230, 0.430, -0.182, 0.182, DARK)
add_box(0.056, 0.148, 0.246, 0.398, -0.170, 0.170, CREAM)
add_box(0.044, 0.150, 0.398, 0.414, -0.176, 0.176, CREAM)
add_box(0.052, 0.058, 0.386, 0.392, -0.170, 0.170, DARK)
for sz in (-1, 1):
    z0, z1 = (0.170, 0.179) if sz > 0 else (-0.179, -0.170)
    add_box(0.052, 0.150, 0.244, 0.412, z0, z1, STEEL)
add_box(0.050, 0.060, 0.236, 0.250, -0.178, 0.178, STEEL_DARK)
# Lit display, left top: dark bezel, pale cyan screen and two printed ink lines.
add_box(0.044, 0.058, 0.336, 0.390, -0.160, -0.080, DARK)
add_box(0.040, 0.050, 0.342, 0.384, -0.154, -0.086, DISPLAY)
add_box(0.037, 0.042, 0.370, 0.375, -0.146, -0.108, INK)
add_box(0.037, 0.042, 0.358, 0.362, -0.146, -0.120, INK)
# Keypad: dark recessed pad with four rows of three raised keys.
add_box(0.046, 0.058, 0.288, 0.388, -0.056, 0.070, DARK)
for row in range(4):
    for col in range(3):
        ky = 0.372 - row * 0.025
        kz = -0.036 + col * 0.038
        add_box(0.040, 0.048, ky - 0.008, ky + 0.008, kz - 0.012, kz + 0.012, KEY)
# Coin slot, right top: chrome plate, dark vertical slot and a small coin-reject button.
add_box(0.042, 0.058, 0.342, 0.390, 0.086, 0.162, CHROME)
add_box(0.038, 0.046, 0.352, 0.382, 0.119, 0.127, DARK)
add_box(0.036, 0.046, 0.346, 0.356, 0.138, 0.148, STEEL_DARK)
# Coin return, right bottom: dark scoop in a steel box with a chrome lip.
add_box(0.046, 0.060, 0.252, 0.294, 0.092, 0.162, STEEL_DARK)
add_box(0.038, 0.048, 0.258, 0.284, 0.100, 0.154, DARK)
add_box(0.036, 0.050, 0.284, 0.294, 0.096, 0.158, CHROME)
# Instruction plate, left bottom, three printed lines.
add_box(0.048, 0.058, 0.254, 0.292, -0.160, -0.082, LABEL)
add_box(0.045, 0.050, 0.281, 0.286, -0.152, -0.090, INK)
add_box(0.045, 0.050, 0.271, 0.276, -0.152, -0.110, INK)
add_box(0.045, 0.050, 0.261, 0.266, -0.152, -0.096, INK)
# Stainless shelf under the console, dark front lip and two brackets.
add_box(0.030, 0.152, 0.220, 0.238, -0.178, 0.178, STEEL)
add_box(0.026, 0.036, 0.218, 0.240, -0.178, 0.178, DARK)
for sz in (-1, 1):
    zc = 0.120 * sz
    add_box(0.060, 0.150, 0.196, 0.222, zc - 0.012, zc + 0.012, STEEL_DARK)

# ---- the handset on the back wall, above the console ---------------------------------------------------------
# A dark cradle plate bolted to the back wall, two steel cradle hooks, and the receiver: two octagonal cups joined
# by a handle that bows out towards the opening (the sprite draws a curved bar), with dark rubber ear/mouth faces.
# The materials named "handset" take the art's own colour at draw time — beige when idle, orange while ringing
# (the sprite's frames 511/512) — and only they glow.
add_box(0.140, 0.158, 0.424, 0.566, -0.150, 0.150, DARK)
for sy in (0.436, 0.554):
    for sz in (-0.138, 0.138):
        add_box(0.136, 0.144, sy - 0.005, sy + 0.005, sz - 0.005, sz + 0.005, CHROME)
for sz in (-1, 1):
    cz = 0.100 * sz
    add_box(0.096, 0.150, 0.432, 0.452, cz - 0.020, cz + 0.020, STEEL_DARK)
    add_box(0.088, 0.102, 0.432, 0.442, cz - 0.020, cz + 0.020, STEEL)
    # Cup: a tapered octagonal prism along the depth axis, larger towards the opening, its rubber grille in front.
    tube_final([(P(0.126, 0.502, cz), 0.034 * RADIUS_SCALE),
                (P(0.096, 0.502, cz), 0.040 * RADIUS_SCALE),
                (P(0.082, 0.502, cz), 0.042 * RADIUS_SCALE)], 8, HANDSET, cap_start=True, cap_end=True)
    tube_final([(P(0.086, 0.502, cz), 0.030 * RADIUS_SCALE),
                (P(0.076, 0.502, cz), 0.030 * RADIUS_SCALE)], 8, RUBBER, cap_start=True, cap_end=True)
    for k in (-1, 0, 1):
        add_box(0.072, 0.079, 0.502 + k * 0.010 - 0.0025, 0.502 + k * 0.010 + 0.0025,
                cz - 0.020, cz + 0.020, DARK)
handle = [(P(0.094, 0.502, -0.098), 0.024 * RADIUS_SCALE),
          (P(0.082, 0.494, -0.070), 0.022 * RADIUS_SCALE),
          (P(0.070, 0.486, -0.036), 0.020 * RADIUS_SCALE),
          (P(0.064, 0.482, 0.000), 0.019 * RADIUS_SCALE),
          (P(0.070, 0.486, 0.036), 0.020 * RADIUS_SCALE),
          (P(0.082, 0.494, 0.070), 0.022 * RADIUS_SCALE),
          (P(0.094, 0.502, 0.098), 0.024 * RADIUS_SCALE)]
tube_final(handle, 8, HANDSET, cap_start=True, cap_end=True)
# Coiled cord from the bottom of the left cup to the console's left top, with its strain-relief clamp.
helix_final(P(0.092, 0.466, -0.104), P(0.062, 0.416, -0.152), 5.0, 0.010, 0.0042, 6, RUBBER)
add_box(0.048, 0.066, 0.404, 0.418, -0.160, -0.142, STEEL_DARK)

me = bpy.data.meshes.new("PhoneBooth")
bm.to_mesh(me)
bm.free()
for name in MATERIALS:
    me.materials.append(bpy.data.materials[name])
ob = bpy.data.objects.new("PhoneBooth", me)
scene.collection.objects.link(ob)

bpy.ops.object.select_all(action='SELECT')
bpy.ops.export_scene.gltf(filepath=out_glb, export_format='GLB', use_selection=True,
                          export_yup=True, export_apply=True, export_animations=False)

mins = [min(v.co[i] for v in me.vertices) for i in range(3)]
maxs = [max(v.co[i] for v in me.vertices) for i in range(3)]
print("@@JSON@@" + json.dumps({"file": out_glb, "tris": len(me.loop_triangles) or sum(len(p.vertices) - 2 for p in me.polygons),
                              "faces": len(me.polygons), "materials": [m.name for m in me.materials],
                              "dims_blender": [round(maxs[i] - mins[i], 3) for i in range(3)],
                              "min_blender": [round(x, 3) for x in mins],
                              "max_blender": [round(x, 3) for x in maxs]}))
