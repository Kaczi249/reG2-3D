"""Generates the car models: the body from the game's own sprite and car table.

For every car the game knows (`car_info`, dumped with `REG2_3D_CARDBG`), the plan silhouette comes from the car's
sprite (`car_body` atlas, scale 2), so the model's outline matches what the top-down view draws, and the wheels, the
windows and the lamps sit where the game says they do (`front_wheel`, `rear_wheel`, `front_window`, `rear_window`).

    python3 tools/cars/cars.py --atlases "$GTA2_DIR/addons/atlases" --cars assets/specs/cars/cars.json \
        --out "$GTA2_DIR/addons/models/cars"       # writes car_NNN.glb for the cars index.json lists

`--only 0,15` does a few; `--check` measures and writes nothing (the plan silhouette against the sprite, as IoU).
`--dump-spec <folder>` writes the Blender specs the shipped models are built from; the build (tools/models/build_models.py)
calls that alone — it never writes the simple .glb.

What the file holds:

* one mesh, materials named the way the renderer paints a car (`car_paint`, `car_glass`, `car_trim`, `car_chrome`,
  `car_lamp`, `car_lamp_rear`, `car_underbody`, `car_tyre`, `car_rim`), so an instance gets its paint, its dark
  parts and its bright parts from the very sprite it stands in for (models3d_draw.cpp, CarSlot),
* no UV spread: the renderer samples a texture only when the UVs spread over the sheet, and a car is painted by
  material colour, not by an atlas crop (that gave stripes on the body),
* the body lofted through the sprite's own width profile, a rounded cross-section, a glass band between the
  window offsets, chrome bumpers, lamps at both ends, and four wheels at the table's axle offsets.

The car's front is -Z, which the shader's quarter turn about X maps to +Y: the model faces the way the sprite does
and the instance angle turns it like the game turns the sprite.
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import argparse
import json
import math
import os
import struct
import sys
from dataclasses import dataclass

import numpy as np
from PIL import Image

import atlas
import carparts
import spritescan
import vehicle_types

# The game's sprites are 64 pixels to a cell; the car table's sizes, offsets and the atlas rects are in those.
PIXELS_PER_CELL = atlas.PIXELS_PER_CELL
# How many stations the sprite's own outline is measured at: 25 puts one every four to six art rows, fine enough for
# the ends of the body (the sprite tapers over its last two rows) without copying the dither.
STATION_COUNT = 25
# The atlas helpers live in atlas so that spritescan can read the art without importing this generator.
art_box = atlas.art_box
load_atlas = atlas.load_atlas

MATERIALS = [
    "car_paint",
    "car_glass",
    "car_trim",
    "car_chrome",
    "car_lamp",
    "car_lamp_rear",
    "car_underbody",
    "car_tyre",
    "car_rim",
]
PAINT, GLASS, TRIM, CHROME, LAMP, LAMP_REAR, UNDERBODY, TYRE, RIM = range(len(MATERIALS))

# The body's height along its length: a fraction of the car's height, from the front bumper to the rear one. The
# stations are fractions of the length, so a long car and a short one both read: bumper, bonnet, windscreen, cabin,
# rear window, boot, bumper.
PROFILE = [
    (0.00, 0.34),
    (0.05, 0.56),
    (0.20, 0.62),
    (0.30, 1.00),
    (0.62, 1.00),
    (0.72, 0.66),
    (0.94, 0.62),
    (1.00, 0.40),
]


class Mesh:
    def __init__(self):
        self.pos = []
        self.nrm = []
        self.uv = []
        self.material = []
        self.idx = []

    def add(self, verts, normals, indices, material):
        base = len(self.pos) // 3
        # float(), not the raw values: the height field comes back as numpy scalars, which json cannot write.
        for v in verts:
            self.pos.extend([float(v[0]), float(v[1]), float(v[2])])
        for n in normals:
            self.nrm.extend([float(n[0]), float(n[1]), float(n[2])])
        # A negative u marks a face the sprite's plan does not cover: the renderer keeps the material colour there.
        self.uv.extend([-1.0, -1.0] * len(verts))
        self.material.extend([material] * (len(indices) // 3))
        self.idx.extend([i + base for i in indices])

    def apply_plan_uv(self, width, length, art_box, canvas):
        """The car's top surfaces get the sprite's own pixels: uv is the plan, so the roof and the bonnet show the
        art of this very car — its stripes, its vents, the shading the artist drew — instead of one flat paint.

        `art_box` is the art's rectangle inside the sprite canvas, in pixels: the model spans the art, the texture
        is the whole canvas, so the two have to be lined up or every sprite would be sampled a little off."""
        x0, y0, x1, y1 = art_box
        canvas_w, canvas_h = canvas
        # Inset by a pixel and a half: the art's outer ring is its dark outline, and smeared over a top surface it
        # reads as a dirty edge rather than as the car's own etching.
        inset = 1.5
        span_w = max(1e-6, x1 - x0 - inset * 2.0)
        span_h = max(1e-6, y1 - y0 - inset * 2.0)
        for i in range(len(self.nrm) // 3):
            # Only what faces the sky: the sprite is a picture taken from above, and a flank dressed in it would be
            # the roof's paint smeared down the side.
            if self.nrm[i * 3 + 1] <= 0.7:
                continue
            u = (x0 + inset + (self.pos[i * 3] / width + 0.5) * span_w) / canvas_w
            v = (y0 + inset + (self.pos[i * 3 + 2] / length + 0.5) * span_h) / canvas_h
            self.uv[i * 2] = min(1.0, max(0.0, u))
            self.uv[i * 2 + 1] = min(1.0, max(0.0, v))

    def quad(self, p0, p1, p2, p3, n0, n1, n2, n3, material):
        self.add([p0, p1, p2, p3], [n0, n1, n2, n3], [0, 1, 2, 0, 2, 3], material)

    def tri(self, p0, p1, p2, n0, n1, n2, material):
        self.add([p0, p1, p2], [n0, n1, n2], [0, 1, 2], material)


@dataclass
class BodyProportions:
    """Every proportion the 1950s body is built from, in one place, so a number can be argued with rather than
    guessed at inside the builder. The measurements and the cars they come from are in STATUS-3D.md (Tura 81)."""

    belt_ratio: float = 0.65        # beltline height as a fraction of the body's height (1950s: 0.64-0.66)
    cabin_min: float = 0.36         # cabin length, fraction of the car's length (three-box: 0.36-0.40)
    cabin_max: float = 0.40
    overhang_front: float = 0.18    # minimum overhang before the cabin, fraction of the length (0.18-0.19)
    overhang_rear: float = 0.19     # and behind it (0.24-0.25 on a 1957 sedan; kept shorter for the game's cars)
    tub_top_scale: float = 0.94     # how much of the flank width is left at the top of the body (almost upright)
    cabin_top_scale: float = 0.78   # the roof: 0.72-0.80 of the body's width (tumblehome)
    cabin_height_ratio: float = 0.93  # the greenhouse stops just under the body's own roof line
    tub_narrow: float = 0.90        # the tub is narrower than the tyres, so the wheels show
    arch_radius: float = 1.15       # wheel opening radius, times the tyre's (1.10-1.20)
    base_clearance: float = 0.025   # the floor sits this far off the ground
    height_per_width: float = 0.80  # body height as a fraction of the width, clamped
    height_min: float = 0.26
    height_max: float = 0.70


PROPORTIONS = BodyProportions()


def lerp(a, b, t):
    return a + (b - a) * t


def profile_height(t):
    """The body's height at `t` along its length (0 front, 1 rear), as a fraction of the car's height."""
    for i in range(len(PROFILE) - 1):
        t0, h0 = PROFILE[i]
        t1, h1 = PROFILE[i + 1]
        if t <= t1 or i == len(PROFILE) - 2:
            if t1 <= t0:
                return h1
            return lerp(h0, h1, min(1.0, max(0.0, (t - t0) / (t1 - t0))))
    return PROFILE[-1][1]


def rounded_section(half_width, y_bottom, y_top, radius, top_scale=0.86, arc=6):
    """A closed cross-section in the x/y plane, in the proportions a 1950s body has: the floor tucked in by a tenth
    (the sill), the widest point half way up, a shoulder crease just under the top and a crowned roof.
    Counter-clockwise from the bottom right; each point carries its outward normal."""
    cx = 0.0
    cy = (y_bottom + y_top) * 0.5
    half_h = (y_top - y_bottom) * 0.5
    r = min(radius, half_width, half_h)
    top_width = half_width * top_scale
    # 8-10 % of the half width tucked in along the sill, and the flank leaning out to its widest at mid height.
    sill = half_width * 0.90
    points = []
    points.append((sill, y_bottom))
    points.append((half_width, y_bottom + (y_top - y_bottom) * 0.28))
    points.append((half_width, y_top - r))
    for i in range(1, arc + 1):
        ang = math.pi * 0.5 * i / arc
        points.append((lerp(half_width, top_width, i / arc) - r + math.cos(ang) * r, y_top - r + math.sin(ang) * r))
    points.append((0.0, y_top))
    for i in range(arc, -1, -1):
        ang = math.pi * 0.5 * i / arc
        points.append((-(lerp(half_width, top_width, i / arc) - r + math.cos(ang) * r), y_top - r + math.sin(ang) * r))
    points.append((-half_width, y_top - r))
    points.append((-half_width, y_bottom + (y_top - y_bottom) * 0.28))
    points.append((-sill, y_bottom))
    out = []
    for x, y in points:
        dx, dy = x - cx, y - cy
        length = math.hypot(dx, dy) or 1.0
        out.append(((x, y), (dx / length, dy / length, 0.0)))
    return out


def loft(mesh, stations, material_of, top_scale=0.86, arches=()):
    """Lofts a closed tube through (z, half_width, y_bottom, y_top) stations, capped at both ends. `material_of` gets
    the quad's own numbers (z, y, normal) and answers which material it wears. `top_scale` is how wide the section
    still is at its top: a 1950s body stands almost upright (0.94), a cabin leans in towards the roof (0.78)."""
    rings = []
    for z, half_width, y_bottom, y_top in stations:
        radius = min(half_width * 0.45, (y_top - y_bottom) * 0.45)
        rings.append((z, y_top, rounded_section(half_width, y_bottom, y_top, radius, top_scale)))
    for i in range(len(rings) - 1):
        z0, _top0, section0 = rings[i]
        z1, _top1, section1 = rings[i + 1]
        z_mid = (z0 + z1) * 0.5
        for k in range(len(section0)):
            k2 = (k + 1) % len(section0)
            (p0, n0), (p1, n1) = section0[k], section0[k2]
            (q0, m0), (q1, m1) = section1[k], section1[k2]
            y_mid = (p0[1] + p1[1] + q0[1] + q1[1]) * 0.25
            n_mid = ((n0[0] + n1[0]) * 0.5, (n0[1] + n1[1]) * 0.5, 0.0)
            # A wheel opening: the flank is cut away where the arch is and only the upper panel is drawn above it.
            if abs(n_mid[0]) > 0.55 and any(
                    y_mid <= ay + ar and min(z0, z1) < az + ar and max(z0, z1) > az - ar for az, ay, ar in arches):
                continue
            mesh.quad((p0[0], p0[1], z0), (p1[0], p1[1], z0), (q1[0], q1[1], z1), (q0[0], q0[1], z1),
                      n0, n1, m1, m0, material_of(z_mid, y_mid, n_mid))
    for z, _top, section in (rings[0], rings[-1]):
        normal = (0.0, 0.0, -1.0 if z <= rings[0][0] else 1.0)
        centre = (0.0, sum(p[1] for p, _n in section) / len(section), z)
        for k in range(len(section)):
            k2 = (k + 1) % len(section)
            (p0, _n0), (p1, _n1) = section[k], section[k2]
            mesh.tri(centre, (p0[0], p0[1], z), (p1[0], p1[1], z), normal, normal, normal,
                     PAINT if _top > 0 else GLASS)


def box(mesh, centre, size, material):
    cx, cy, cz = centre
    hx, hy, hz = size[0] / 2.0, size[1] / 2.0, size[2] / 2.0
    corners = [
        (cx - hx, cy - hy, cz - hz), (cx + hx, cy - hy, cz - hz),
        (cx + hx, cy + hy, cz - hz), (cx - hx, cy + hy, cz - hz),
        (cx - hx, cy - hy, cz + hz), (cx + hx, cy - hy, cz + hz),
        (cx + hx, cy + hy, cz + hz), (cx - hx, cy + hy, cz + hz),
    ]
    faces = [
        ((0, 1, 2, 3), (0, 0, -1)), ((5, 4, 7, 6), (0, 0, 1)),
        ((4, 0, 3, 7), (-1, 0, 0)), ((1, 5, 6, 2), (1, 0, 0)),
        ((3, 2, 6, 7), (0, 1, 0)), ((4, 5, 1, 0), (0, -1, 0)),
    ]
    for quad, normal in faces:
        p = [corners[i] for i in quad]
        mesh.quad(p[0], p[1], p[2], p[3], normal, normal, normal, normal, material)


def wheel(mesh, x, z, radius, width, sides=10):
    """A wheel: a tyre with a hub, the axle along x. Ten sides is enough at this size, and the hub is a real disc a
    little inside the tyre — a full-size bright disc read as a white wheel, not a hub."""
    inner, outer = x - width * 0.5, x + width * 0.5
    sign = 1.0 if x > 0 else -1.0
    hub_radius = radius * 0.42
    hub_x = outer + sign * 0.0015
    for i in range(sides):
        a0 = 2.0 * math.pi * i / sides
        a1 = 2.0 * math.pi * (i + 1) / sides
        y0, z0 = radius + math.cos(a0) * radius, math.sin(a0) * radius
        y1, z1 = radius + math.cos(a1) * radius, math.sin(a1) * radius
        n0 = (0.0, math.cos(a0), math.sin(a0))
        n1 = (0.0, math.cos(a1), math.sin(a1))
        # The tread, and the two side walls, so the tyre is a closed ring and not a band.
        mesh.quad((inner, y0, z + z0), (outer, y0, z + z0), (outer, y1, z + z1), (inner, y1, z + z1),
                  n0, n0, n1, n1, TYRE)
        mesh.tri((outer, radius, z), (outer, y0, z + z0), (outer, y1, z + z1),
                 (sign, 0.0, 0.0), (sign, 0.0, 0.0), (sign, 0.0, 0.0), TYRE)
        mesh.tri((inner, radius, z), (inner, y1, z + z1), (inner, y0, z + z0),
                 (-sign, 0.0, 0.0), (-sign, 0.0, 0.0), (-sign, 0.0, 0.0), TYRE)
        # The hub, on the outer face only.
        mesh.tri((hub_x, radius, z), (hub_x, radius + math.cos(a0) * hub_radius, z + math.sin(a0) * hub_radius),
                 (hub_x, radius + math.cos(a1) * hub_radius, z + math.sin(a1) * hub_radius),
                 (sign, 0.0, 0.0), (sign, 0.0, 0.0), (sign, 0.0, 0.0), RIM)


def height_profile_stations(rows, length, height, bottom):
    """One station per sampled silhouette row: z, half width, height fraction. The half widths are smoothed with a
    three-row average: a sprite's outline is dithered, and a loft that follows every step comes out jagged."""
    widths = [hw for _r, hw in rows]
    smoothed = []
    for i in range(len(widths)):
        window = widths[max(0, i - 1):i + 2]
        smoothed.append(sum(window) / len(window))
    stations = []
    for i, half_width in enumerate(smoothed):
        t = i / max(1.0, (len(smoothed) - 1) * 1.0)
        z = -length * 0.5 + length * t
        stations.append((z, max(0.02, half_width), profile_height(t)))
    return stations


def sample_rows(mask, width_px, height_px, count, cell_x):
    """The silhouette's half width at `count` stations along the car, in cells. The mask is the art's alpha, top row
    first, so row 0 is the car's front. A station is the median of the rows between its two neighbours rather than a
    single row: one row can land on a notch (a wheel arch, a door handle) and the body would dent there, while a
    median keeps a real waist of the sprite and drops a one-row dither."""
    centres = [i * (height_px - 1) / float(count - 1) for i in range(count)]
    rows = []
    for i in range(count):
        lo = 0 if i == 0 else int(round((centres[i - 1] + centres[i]) * 0.5))
        hi = height_px - 1 if i == count - 1 else int(round((centres[i] + centres[i + 1]) * 0.5))
        widths = []
        for y in range(lo, hi + 1):
            xs = [x for x in range(width_px) if mask[y][x]]
            if xs:
                widths.append((max(xs) - min(xs) + 1) * 0.5 * cell_x)
        if not widths:
            rows.append((i, None))
            continue
        widths.sort()
        rows.append((i, widths[len(widths) // 2]))
    known = [hw for _r, hw in rows if hw]
    fallback = max(known) if known else width_px * 0.5 * cell_x
    return [(r, hw if hw else fallback) for r, hw in rows]


def build_car(info, sprite):
    """The car's mesh, built as a simplified solid: a tub with a greenhouse on it, four wheels and the lamps.

    The sprite decides the plan (its own width profile, smoothed and sampled into a dozen stations) and where the
    wheels and the lamps are. The game's car table decides the cabin: a top-down sprite cannot tell a windscreen from a
    bonnet, so `front_window`/`rear_window` say where the greenhouse starts and ends, and the height of the tub and of
    the roof is a proportion of the car's width.

    What it deliberately does not do any more: per-pixel height fields. A relief taken from the art's own shading turned
    every dither dot and every specular highlight into geometry — the cars came out lumpy and cost 4 000 to 8 000
    triangles each. This construction is smooth, closed and about 700 triangles, and the wheels are round.
    """
    length = info["h"] / PIXELS_PER_CELL
    width = info["w"] / PIXELS_PER_CELL
    art, width_px, height_px = art_box(sprite)
    parts = spritescan.SpriteParts(art, info)
    width_px, height_px = parts.width, parts.height
    cell_x, cell_z = width / width_px, length / height_px

    height = max(PROPORTIONS.height_min, min(PROPORTIONS.height_max, PROPORTIONS.height_per_width * width))
    base = PROPORTIONS.base_clearance
    # Proportions of a 1950s three-box body (see the research note in STATUS-3D.md): the beltline sits at 0.65 of the
    # height, so the greenhouse is the upper third, and a hardtop's roof is about 0.75 of the body's width.
    belt = base + (height - base) * PROPORTIONS.belt_ratio
    roof = base + (height - base)
    wheel_radius = max(0.045, min(0.105 * length, 0.20 * width))
    tyre_width = max(0.035, width * 0.085)
    tub_narrow = PROPORTIONS.tub_narrow  # the tyres are the widest part of the sprite, so they show

    # The plan: the silhouette's half width, smoothed and sampled into stations from the front (z = -L/2) to the rear.
    mask = parts.body_mask
    stations_count = 15
    half_widths = []
    for i in range(stations_count):
        y = int(round(i * (height_px - 1) / (stations_count - 1)))
        xs = [x for x in range(width_px) if mask[y][x]]
        half_widths.append(((max(xs) - min(xs) + 1) * 0.5 * cell_x) if xs else width * 0.5)
    smoothed = [sum(half_widths[max(0, i - 1):i + 2]) / len(half_widths[max(0, i - 1):i + 2])
                for i in range(len(half_widths))]
    stations_z = [-length * 0.5 + length * i / (stations_count - 1) for i in range(stations_count)]

    # The cabin, from the table, in the same cells: the front is -Z.
    z_front_window = -info["front_window"] / PIXELS_PER_CELL
    z_rear_window = -info["rear_window"] / PIXELS_PER_CELL
    cabin_front, cabin_rear = min(z_front_window, z_rear_window), max(z_front_window, z_rear_window)
    # Three-box proportions: the cabin takes 36-40 % of the length (a 1957 sedan: bonnet 28-32 %, cabin 36-40 %,
    # boot 28-32 %). The table's window offsets keep the cabin where the sprite has it, but a table entry that
    # leaves a 20 % cabin or a 55 % one gets pulled back to the range every car of the period sits in.
    cabin_length = max(length * PROPORTIONS.cabin_min, min(length * PROPORTIONS.cabin_max, cabin_rear - cabin_front))
    cabin_middle = (cabin_front + cabin_rear) * 0.5
    cabin_front = max(stations_z[0] + length * PROPORTIONS.overhang_front, cabin_middle - cabin_length * 0.5)
    cabin_rear = min(stations_z[-1] - length * PROPORTIONS.overhang_rear, cabin_front + cabin_length)

    # The wheel stations: the table's axles, and the tub is notched there so the tyre sits in an arch.
    z_front_wheel = -info["front_wheel"] / PIXELS_PER_CELL
    z_rear_wheel = -info["rear_wheel"] / PIXELS_PER_CELL

    def tub_top(t):
        # A gentle dip towards both ends, so the tub reads as a car and not as a slab with a box on it.
        return belt * (0.86 + 0.14 * math.sin(math.pi * min(1.0, max(0.0, t))))

    def station_half_width(index, z):
        half = smoothed[index] * tub_narrow
        for axle in (z_front_wheel, z_rear_wheel):
            if abs(z - axle) < length * 0.09:
                half *= 0.94  # the arch
        return max(0.02, half)

    mesh = Mesh()
    tub = []
    for i in range(stations_count):
        t = i / (stations_count - 1.0)
        top = tub_top(t)
        tub.append((stations_z[i], station_half_width(i, stations_z[i]), base, top))

    def tub_material(z, y, n):
        return TRIM if y <= base + (belt - base) * 0.10 else PAINT

    arch = wheel_radius * PROPORTIONS.arch_radius
    arches = [(z_front_wheel, wheel_radius, arch), (z_rear_wheel, wheel_radius, arch)]
    loft(mesh, tub, tub_material, PROPORTIONS.tub_top_scale, arches)
    # The floor, so the car is closed when it is seen from below or through a window.
    box(mesh, (0.0, base * 0.5, 0.0), (width * tub_narrow * 0.90, base, length * 0.92), UNDERBODY)

    def build_greenhouse():
        """The cabin: glass between the windscreen and the rear window, paint on the roof and on the pillars."""
        # The greenhouse: from the windscreen to the rear window, glass on the walls and the slopes, paint on the roof.
        cabin_width = max(0.02, max(station_half_width(i, z) for i, z in enumerate(stations_z)
                                    if cabin_front <= z <= cabin_rear) * 0.97)
        # A little lower than the tub's full height: a greenhouse that reaches the body's own maximum reads as a hat on a
        # box, and the sprite gives no roofline to copy.
        cabin_top = base + (roof - base) * PROPORTIONS.cabin_height_ratio
        greenhouse = []
        steps = 6
        for i in range(steps + 1):
            t = i / steps
            z = lerp(cabin_front, cabin_rear, t)
            # The roof is flat over the middle and the windscreen and the rear glass rake into it from the belt: the rake
            # used to start a quarter of the way in with a fixed 45 % rise, which gave every car the same blunt wedge.
            if t < 0.30:
                top = lerp(belt + (roof - belt) * 0.18, cabin_top, math.sin((t / 0.30) * math.pi * 0.5))
            elif t <= 0.70:
                top = cabin_top
            else:
                top = lerp(belt + (roof - belt) * 0.18, cabin_top, math.sin(((1.0 - t) / 0.30) * math.pi * 0.5))
            # The cabin narrows towards the roof a little more than the tub: a greenhouse as wide as the body all the way
            # up is a van, whatever the sprite drew.
            taper = 0.94 if 0.25 <= t <= 0.75 else 0.90
            # The glass meets the body without a ledge: the base ring is as wide as the tub is at that station (it used to
            # be 5 % narrower at the ends, which left a shelf of paint the camera saw as a seam round the cabin) and it
            # starts below the belt, inside the tub, so no gap shows from any angle.
            greenhouse.append((z, cabin_width * taper, belt - (belt - base) * 0.10, top))

        def glass_material(z, y, n):
            # The roof is the flat top of the greenhouse, in height and not in normal: the rounded shoulder's normal still
            # leans out, and with a normal test the whole roof came out as glass.
            if y >= cabin_top - (cabin_top - belt) * 0.14:
                return PAINT
            # The other half of the same rule: a face whose normal points up is roof, whatever height it was cut at.
            # A very round roof leaves faces just under the height line, and with the height test alone they came out
            # as glass (the review's note on the roof material).
            if n[1] > 0.55:
                return PAINT
            # A pillar at the middle of the cabin: without it the sides are one long sheet of glass and every car looks
            # like the same van. A two door's pillar sits further back, which is the shape of the car the sprite draws.
            mid = cabin_front + (cabin_rear - cabin_front) * 0.56
            if abs(z - mid) < length * 0.035:
                return PAINT
            # The A and C pillars: narrow bands of paint at the two ends of the greenhouse, where the raked screen meets
            # the roof. Without them the screen is one sheet of glass from the belt to the roof and the cabin reads as a
            # bubble; a 1950s car has a slim A pillar and a wide C pillar.
            cabin_length = cabin_rear - cabin_front
            if abs(z - (cabin_front + cabin_length * 0.07)) < length * 0.022:
                return PAINT
            if abs(z - (cabin_rear - cabin_length * 0.10)) < length * 0.030:
                return PAINT
            return GLASS

        loft(mesh, greenhouse, glass_material, PROPORTIONS.cabin_top_scale)
        return cabin_width, cabin_top

    cabin_width, cabin_top = build_greenhouse()

    def add_lamps():
        """The lamps, from the bright blobs the sprite analysis found."""
        # Lamps: the bright blobs the analysis found, or two per end on the bumper line.
        # Lamps: the bright blobs the analysis found, sunk a third of their depth into the nose so the lens is part of
        # the body — a box parked in front of the end wall is a lamp hanging in mid-air the moment the body tapers.
        for blob, z_end, material, fallback in (
                (parts.lamp_front[:2], -length * 0.5 + 0.004, LAMP, True),
                (parts.lamp_rear[:2], length * 0.5 - 0.004, LAMP_REAR, True)):
            end_half = max(0.02, smoothed[0 if z_end < 0 else stations_count - 1] * tub_narrow)
            if blob:
                for item in blob:
                    cx = -width * 0.5 + item["x"] * cell_x
                    w = max(0.02, min(end_half * 0.80, item["w"] * cell_x))
                    box(mesh, (cx, belt - (belt - base) * 0.16, z_end), (w, height * 0.050, 0.020), material)
            elif fallback:
                for side in (-1.0, 1.0):
                    box(mesh, (side * end_half * 0.62, belt - (belt - base) * 0.16, z_end),
                        (end_half * 0.36, height * 0.045, 0.018), material)


        return None

    def add_bumpers():
        """The bumpers, plates and grille: bars that follow the end ring of the body."""
        # Bumpers: each end of the tub is a closed ring, so the bumper is what that ring wears — a bar that follows the
        # end station's own width and sits in the body, not a plank across it. They used to be 2 % wider than the end
        # and stuck out past the taper, which from any angle but dead ahead read as a strip hanging off the nose.
        for end, z_end in ((0, -1.0), (1, 1.0)):
            station = 0 if end == 0 else stations_count - 1
            bumper_half = max(0.02, smoothed[station] * tub_narrow * 0.99)
            # The bar's own cross-section: as wide as the end of the body, and set back into it by half its depth, so the
            # nose is the bumper rather than the bumper being something in front of the nose.
            box(mesh, (0.0, base + (belt - base) * 0.24, z_end * (length * 0.5 - 0.014)),
                (bumper_half * 1.94, (belt - base) * 0.24, 0.026), TRIM)
            box(mesh, (0.0, base + (belt - base) * 0.08, z_end * (length * 0.5 - 0.010)),
                (bumper_half * 1.80, (belt - base) * 0.10, 0.018), TRIM)
        # A plate and a grille on the nose, and a plate on the tail, both set into the bumper rather than onto the wall.
        box(mesh, (0.0, base + (belt - base) * 0.30, -(length * 0.5 - 0.018)), (width * 0.26, (belt - base) * 0.14, 0.010),
            LAMP)
        box(mesh, (0.0, base + (belt - base) * 0.52, -(length * 0.5 - 0.018)), (width * 0.30, (belt - base) * 0.16, 0.010),
            TRIM)
        box(mesh, (0.0, base + (belt - base) * 0.26, (length * 0.5 - 0.018)), (width * 0.24, (belt - base) * 0.12, 0.010),
            LAMP)

        return None

    def add_details():
        """The chrome spear, the belt line strip, the door handles and the mirrors."""
        # Tail fins: a wedge along the top of each rear corner, rising towards the tail — 5-15 cm on the real cars of
        # the period, and the shape that says "1950s" from behind. Two side triangles and the sloping top, per side.
        rear = stations_count - 1
        fin_half = station_half_width(rear, stations_z[rear])
        z_back = stations_z[rear]
        z_front = z_back - length * 0.26
        # The fin starts on the boot lid, which is the tub's own top at the rear station and lower than the belt.
        lid = tub_top(1.0)
        rise = height * 0.12
        for side in (-1.0, 1.0):
            x_out = side * fin_half
            x_in = side * (fin_half - 0.022)
            mesh.tri((x_out, lid, z_front), (x_out, lid, z_back), (x_out, lid + rise, z_back),
                     (side, 0.0, 0.0), (side, 0.0, 0.0), (side, 0.0, 0.0), PAINT)
            mesh.tri((x_in, lid, z_front), (x_in, lid, z_back), (x_in, lid + rise, z_back),
                     (-side, 0.0, 0.0), (-side, 0.0, 0.0), (-side, 0.0, 0.0), PAINT)
            mesh.quad((x_in, lid, z_front), (x_out, lid, z_front), (x_out, lid + rise, z_back),
                      (x_in, lid + rise, z_back), (0.0, 1.0, 0.0), (0.0, 1.0, 0.0), (0.0, 1.0, 0.0),
                      (0.0, 1.0, 0.0), PAINT)

        # A chrome spear down each flank at mid height: the one detail every car of the period wore, and the
        # cheapest way to make a flat side read as a 1950s body rather than a slab. It sits on the widest station,
        # which is where the flank is.
        spear_half = max(smoothed) * tub_narrow
        for side in (-1.0, 1.0):
            box(mesh, (side * (spear_half + 0.003), base + (belt - base) * 0.50, 0.0),
                (0.006, 0.010, length * 0.78), CHROME)

        # The belt line: a thin dark strip along both sides where the greenhouse meets the body. It covers the seam
        # between the tub's top and the cabin's base — the one place in the model where two lofts touch — and it is what
        # the eye reads as a window sill.
        for side in (-1.0, 1.0):
            box(mesh, (side * (cabin_width + 0.004), belt + (cabin_top - belt) * 0.02,
                       (cabin_front + cabin_rear) * 0.5),
                (0.008, (cabin_top - belt) * 0.08, max(0.02, (cabin_rear - cabin_front) * 0.96)), TRIM)

        # Door handles: a small dark pull on each door, just under the belt line. Two per side — enough to read as a car
        # door at the distance the game is played at, and it costs four boxes.
        for side in (-1.0, 1.0):
            for t in (0.22, 0.72):
                handle_z = lerp(cabin_front, cabin_rear, t)
                nearest = min(range(stations_count), key=lambda i: abs(stations_z[i] - handle_z))
                half = station_half_width(nearest, handle_z)
                box(mesh, (side * (half + 0.004), belt + (cabin_top - belt) * 0.04, handle_z),
                    (0.010, 0.018, 0.075), TRIM)

        # Mirrors: a stalk and a glass box each side, at the front of the cabin.
        mirror_z = cabin_front + (cabin_rear - cabin_front) * 0.10
        for side in (-1.0, 1.0):
            mirror_half = max(0.02, station_half_width(
                min(range(stations_count), key=lambda i: abs(stations_z[i] - mirror_z)), mirror_z))
            box(mesh, (side * (mirror_half + 0.010), belt + (cabin_top - belt) * 0.18, mirror_z),
                (0.020, 0.012, 0.010), TRIM)


        return None

    def add_wheels():
        """The wheels in their arches; returns the radius they were built at."""
        # Wheels: the table's axles, the sprite's tyres for the radius, outboard of the tub.
        sprite_radius = max((w["ry"] for w in parts.wheels), default=0.0) * cell_z
        radius = max(wheel_radius, min(wheel_radius * 1.30, sprite_radius)) if sprite_radius > 0 else wheel_radius
        for z, index_hint in ((z_front_wheel, None), (z_rear_wheel, None)):
            nearest = min(range(stations_count), key=lambda i: abs(stations_z[i] - z))
            half = station_half_width(nearest, z)
            for side in (-1.0, 1.0):
                wheel(mesh, side * (half + tyre_width * 0.25), z, radius, tyre_width)
                # The well liner: a tube of the arch's own radius, inboard of the tyre, so the opening cut out of the
                # body is closed again and shows a wheel well. A panel behind the wheel left the opening's rim open; a
                # ring outboard of the tyre (the first attempt) covered the wheel.
                wheel(mesh, side * (half - tyre_width * 0.30), z, radius * PROPORTIONS.arch_radius,
                      tyre_width * 0.60, sides=12)
                # No arch ring: a ring wider than the tyre reads as a black balloon, and the box that stood over the tyre
                # before read as a block glued on. The tub is already notched at the axles, which is the arch.
        return radius


        return radius

    add_lamps()
    add_bumpers()
    add_details()
    radius = add_wheels()
    art_rect = sprite.split()[3].getbbox() or (0, 0, sprite.width, sprite.height)
    mesh.apply_plan_uv(width, length, art_rect, (sprite.width, sprite.height))

    return mesh, {
        "length": length,
        "width": width,
        "height": height,
        "wheel_radius": radius,
        "height_px": height_px,
        "width_px": width_px,
        "mask": [[bool(v) for v in row] for row in parts.mask],
    }


def plan_iou(mesh, info, sprite):
    """The mesh's plan silhouette against the sprite's art: the check that the model really has the sprite's outline."""
    from PIL import ImageDraw

    art, width_px, height_px = art_box(sprite)
    width = info["w"] / PIXELS_PER_CELL
    length = info["h"] / PIXELS_PER_CELL
    cell_x, cell_z = width / max(1, width_px), length / max(1, height_px)
    scale = 4  # a quarter of the game's pixel, enough to compare outlines
    model = Image.new("1", (width_px * scale, height_px * scale), 0)
    draw = ImageDraw.Draw(model)
    px, pz = scale / cell_x, scale / cell_z
    cx, cz = width_px * scale * 0.5, height_px * scale * 0.5
    pos = mesh.pos
    for t in range(0, len(mesh.idx), 3):
        pts = []
        for k in range(3):
            i = mesh.idx[t + k] * 3
            pts.append((cx + pos[i] * px, cz + pos[i + 2] * pz))
        draw.polygon(pts, fill=1)
    art_mask = art.resize((width_px * scale, height_px * scale), Image.LANCZOS).split()[3].point(
        lambda v: 1 if v >= 128 else 0, mode="1")
    mine, theirs = model.tobytes(), art_mask.tobytes()
    inter = sum(1 for a, b in zip(mine, theirs) if a and b)
    union = sum(1 for a, b in zip(mine, theirs) if a or b)
    return (inter / union) if union else 0.0


def write_glb(path, mesh):
    parts, views, accessors = [], [], []

    def add_view(data, target=None):
        offset = sum(len(p) for p in parts)
        parts.append(data)
        pad = (4 - len(data) % 4) % 4
        if pad:
            parts.append(b"\0" * pad)
        view = {"buffer": 0, "byteOffset": offset, "byteLength": len(data)}
        if target:
            view["target"] = target
        views.append(view)
        return len(views) - 1

    def add_accessor(view, comp_type, count, type_name, minmax=None):
        acc = {"bufferView": view, "componentType": comp_type, "count": count, "type": type_name}
        if minmax:
            acc["min"], acc["max"] = minmax
        accessors.append(acc)
        return len(accessors) - 1

    pos, nrm, uv, idx = mesh.pos, mesh.nrm, mesh.uv, list(mesh.idx)
    # Winding against the normals: tools/models/modelsheet.py reports it, and this generator had it wrong on 234 of the
    # 1668 triangles. Culling is off in the renderer, so it was invisible there, but the shadow pass and any future
    # culling read it. Fixing it here keeps every generated file consistent whatever the loft did.
    for t in range(0, len(idx) - 2, 3):
        a, b, c = idx[t], idx[t + 1], idx[t + 2]
        ax, ay, az = pos[a * 3], pos[a * 3 + 1], pos[a * 3 + 2]
        bx, by, bz = pos[b * 3], pos[b * 3 + 1], pos[b * 3 + 2]
        cx, cy, cz = pos[c * 3], pos[c * 3 + 1], pos[c * 3 + 2]
        e1 = (bx - ax, by - ay, bz - az)
        e2 = (cx - ax, cy - ay, cz - az)
        gx = e1[1] * e2[2] - e1[2] * e2[1]
        gy = e1[2] * e2[0] - e1[0] * e2[2]
        gz = e1[0] * e2[1] - e1[1] * e2[0]
        nx = nrm[a * 3] + nrm[b * 3] + nrm[c * 3]
        ny = nrm[a * 3 + 1] + nrm[b * 3 + 1] + nrm[c * 3 + 1]
        nz = nrm[a * 3 + 2] + nrm[b * 3 + 2] + nrm[c * 3 + 2]
        if gx * nx + gy * ny + gz * nz < 0.0:
            idx[t + 1], idx[t + 2] = idx[t + 2], idx[t + 1]
    pos_min = [min(pos[i::3]) for i in range(3)]
    pos_max = [max(pos[i::3]) for i in range(3)]
    a_pos = add_accessor(add_view(struct.pack("<%df" % len(pos), *pos), 34962), 5126, len(pos) // 3, "VEC3",
                         (pos_min, pos_max))
    a_nrm = add_accessor(add_view(struct.pack("<%df" % len(nrm), *nrm), 34962), 5126, len(nrm) // 3, "VEC3")
    a_uv = add_accessor(add_view(struct.pack("<%df" % len(uv), *uv), 34962), 5126, len(uv) // 2, "VEC2")

    by_material = {}
    for tri in range(len(idx) // 3):
        by_material.setdefault(mesh.material[tri], []).extend(idx[tri * 3: tri * 3 + 3])
    primitives = []
    for material, indices in sorted(by_material.items()):
        a_part = add_accessor(add_view(struct.pack("<%dI" % len(indices), *indices), 34963), 5125, len(indices),
                              "SCALAR")
        primitives.append({
            "attributes": {"POSITION": a_pos, "NORMAL": a_nrm, "TEXCOORD_0": a_uv},
            "indices": a_part, "material": material, "mode": 4,
        })

    materials = [
        {"name": name, "pbrMetallicRoughness": {"baseColorFactor": [0.8, 0.8, 0.8, 1.0], "metallicFactor": 0.0,
                                                "roughnessFactor": 0.7}}
        for name in MATERIALS
    ]
    gltf = {
        "asset": {"version": "2.0", "generator": "reG2-3D cars"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": "Car_%d" % 0, "mesh": 0}],
        "meshes": [{"name": "Car", "primitives": primitives}],
        "materials": materials,
        "accessors": accessors,
        "bufferViews": views,
        "buffers": [{"byteLength": sum(len(p) for p in parts)}],
    }
    binary = b"".join(parts)
    while len(binary) % 4:
        binary += b"\0"
    text = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(text) % 4:
        text += b" "
    glb = b"glTF" + struct.pack("<II", 2, 12 + 8 + len(text) + 8 + len(binary))
    glb += struct.pack("<II", len(text), 0x4E4F534A) + text
    glb += struct.pack("<II", len(binary), 0x004E4942) + binary
    with open(path, "wb") as handle:
        handle.write(glb)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--atlases", required=True, help="addons/atlases with car_body.json and its pages")
    parser.add_argument("--cars", required=True, help="the JSON REG2_3D_CARDBG wrote")
    parser.add_argument("--out", default="", help="addons/models/cars to write car_NNN.glb and index.json into "
                                                  "(only for the simple build; the build itself uses --dump-spec)")
    parser.add_argument("--only", default="", help="comma separated car numbers, all by default")
    parser.add_argument("--check", action="store_true", help="measure only: no file is written")
    parser.add_argument("--dump-spec", default="", help="write one car_spec_NNN.json per car into this folder, for the "
                                                       "Blender builder (tools/models/blender/build_car.py) to model from")
    args = parser.parse_args()
    if not args.out and not args.check and not args.dump_spec:
        parser.error("--out is required unless --check or --dump-spec is given")

    with open(args.cars, "r", encoding="utf-8") as handle:
        table = {int(car["car"]): car for car in json.load(handle)["cars"]}
    doors_measured = {}
    doors_path = os.path.join(args.dump_spec, "doors.json") if args.dump_spec else ""
    if doors_path and os.path.exists(doors_path):
        with open(doors_path, "r", encoding="utf-8") as handle:
            doors_measured = {int(k): v for k, v in json.load(handle)["doors"].items()}
    sprites = load_atlas(args.atlases)
    wanted = {int(v) for v in args.only.split(",") if v.strip()} if args.only else None

    index_path = os.path.join(args.out, "index.json") if args.out else ""
    listed = set()
    if index_path and os.path.exists(index_path):
        with open(index_path, "r", encoding="utf-8") as handle:
            listed = {int(m["model"]) for m in json.load(handle)["models"]}

    written, skipped, ious = 0, [], []
    for number in sorted(table):
        if wanted is not None and number not in wanted:
            continue
        info = table[number]
        sprite = sprites.get(info["sprite"])
        if sprite is None:
            skipped.append((number, "no sprite %d in the atlas" % info["sprite"]))
            continue
        name = "car_%03d.glb" % number
        target = os.path.join(args.out, name) if args.out else ""
        if listed and number not in listed and not os.path.exists(target):
            skipped.append((number, "index.json does not list it"))
            continue
        if args.dump_spec:
            # The spec the Blender builder reads: everything measured from the sprite, with no geometry at all. The
            # art itself is not copied — the builder samples the atlas with the same `sprite` index.
            art, width_px, height_px = art_box(sprite)
            # A declared body shape (tools/cars/vehicle_types.py: BODY_SHAPES) is measured with the art trusted over
            # the table's window offsets, which do not always agree with what the sprite draws.
            parts = spritescan.SpriteParts(art, info, 1.0, trust_art=bool(vehicle_types.body_shape(number)))
            # The sprite's own canvas and the rectangle its art sits in: the plan uv maps the model's top surfaces
            # to those pixels, and the renderer binds the sprite itself as the texture there.
            art_rect = sprite.split()[3].getbbox() or (0, 0, sprite.width, sprite.height)
            name, kind, style = vehicle_types.vehicle(number)
            cabin = parts.cabin
            # A split windscreen: the measured pillar between the panes, unless `vehicle_types.split_screen` knows
            # the measurement misread this car's art (see SPLIT_SCREENS there).
            split_override = vehicle_types.split_screen(number)
            windscreen_split = (split_override if split_override is not None
                                else (bool(cabin.get("windscreen_split")) if cabin else False))
            # The body as sections (tools/cars/spritescan.py sections): the average shape of the bonnet, the windscreen, the
            # roof, the rear window and the tail, instead of the silhouette pixel by pixel. The builder lofts through
            # these numbers, so the dither of the art does not end up in the model.
            cut = spritescan.sections(parts)
            # The rim: the band of pixels just inside the silhouette, which is the visible side of the body (doors,
            # bumpers). The renderer rebuilds it from the sprite at load and puts it on the flanks; the study reads
            # the same measurement here, so the two can be compared.
            rim = spritescan.rim(parts)
            spec = {
                "car": number,
                "name": name,
                "type": kind,
                "style": style,
                "shape": {"body": vehicle_types.body_shape(number),
                          "doors": vehicle_types.door_swing(number)},
                "sprite": info["sprite"],
                "size_px": [info["w"], info["h"]],
                "art_px": [parts.width, parts.height],
                "cells_per_px": [info["w"] / PIXELS_PER_CELL / parts.width,
                                 info["h"] / PIXELS_PER_CELL / parts.height],
                "canvas_px": [sprite.width, sprite.height],
                "art_rect": list(art_rect),
                "table": {k: info[k] for k in ("front_window", "rear_window", "front_wheel", "rear_wheel")
                          if k in info},
                "station_half_widths_px": sample_rows(parts.body_mask, parts.width, parts.height, STATION_COUNT,
                                                      info["w"] / PIXELS_PER_CELL / parts.width),
                "wheels": [dict(w) for w in parts.wheels],
                "lamp_front": [dict(v) for v in parts.lamp_front],
                "lamp_rear": [dict(v) for v in parts.lamp_rear],
                # The lamps straight from the game's own sprite deltas (REG2_3D_CARDBG writes them beside the table):
                # [found, px, py] per side, in pixels from the sprite's centre, front towards +y. The same pixels the
                # top-down view puts its headlight cones on, so the model's lamps sit where the game's do.
                "lamp_px": info.get("lamp_px", [[0, 0, 0], [0, 0, 0]]),
                # The cabin the art draws: the row bands of the windscreen, the roof and the rear window along the
                # sprite's centre line (None when the art did not yield them / the game's table was the only
                # source). `canopy` marks a car whose whole cabin is glass, a convertible seen from above.
                "glass": {
                    "roof": list(cabin["roof"]) if cabin and cabin.get("roof") else None,
                    "windscreen": list(cabin["windscreen"]) if cabin and cabin.get("windscreen") else None,
                    "rear_window": list(cabin["rear_window"]) if cabin and cabin.get("rear_window") else None,
                    "canopy": bool(cabin.get("canopy")) if cabin else False,
                    # Two panes with a pillar between them: the sprite paints a strip down the middle of the glass
                    # (spritescan.SpriteParts._split_post). The builder hangs a slim post there; `windscreen_post`
                    # carries where the post stands (offset in half-widths) and how wide it is (share of the body).
                    # `vehicle_types.split_screen` overrides the measurement on the cars whose art cannot be read
                    # that way (a grille, a hot dog or a container top sitting in the band).
                    "windscreen_split": windscreen_split,
                    "windscreen_post": (cabin.get("windscreen_post") if cabin and windscreen_split else None) or
                                       {"present": False, "x": 0.0, "w": 0.0},
                    # A split rear window (spritescan.SpriteParts._rear_split): the two panes of the art's V with a
                    # pillar between them — a hole in the glass mask down the middle of the band, with glass either
                    # side of it. The builder hangs the same slim post as the windscreen's.
                    "rear_window_split": bool(cabin.get("rear_window_split")) if cabin else False,
                    "rear_post": (cabin.get("rear_post") if cabin else None) or
                                 {"present": False, "x": 0.0, "w": 0.0},
                    # The measured plan of each screen band (spritescan.SpriteParts._glass_band): the half width the
                    # glass reaches as a fraction of the body's own, the width it starts and ends at (the taper in
                    # plan — a split rear window's V narrows to the tail, a windscreen widens to the roof), the share
                    # of the band's length its corners round over past that taper at the front and the rear, and the
                    # row the taper's panes close at (`apex`, a V rear window running on past the band). The builder
                    # lays the glass pane out with these and ends a tapering cabin at the apex.
                    "windscreen_band": ((cabin.get("glass_band") or {}).get("windscreen") if cabin else None) or
                                       {"half": 0.0, "corner_front": 0.0, "corner_rear": 0.0, "half_front": 0.0,
                                        "half_rear": 0.0, "apex": 0.0, "glass_rows": [0, 0]},
                    "rear_band": ((cabin.get("glass_band") or {}).get("rear_window") if cabin else None) or
                                 {"half": 0.0, "corner_front": 0.0, "corner_rear": 0.0, "half_front": 0.0,
                                  "half_rear": 0.0, "apex": 0.0, "glass_rows": [0, 0]},
                    # The bow of the windscreen's front edge (spritescan.SpriteParts.windscreen_bow): how much the
                    # corners of the screen sit back from its middle, and the half width that was measured at. A
                    # screen that curves round into the pillars measures several pixels; a flat one measures zero.
                    "windscreen_bow": parts.windscreen_bow(),
                    # Which of the two screens the art itself drew. The rest were placed from the game's own window
                    # offsets (spritescan._reconcile_cabin) and are a position, not proof that glass is drawn there —
                    # a van's back is a door, and a synthesized rear window must not put glass on it.
                    "windscreen_measured": bool(cabin) and "windscreen" not in (cabin.get("synthetic") or []),
                    "rear_window_measured": bool(cabin) and "rear_window" not in (cabin.get("synthetic") or []),
                },
                # Where the sprite paints an emergency light bar on the roof (spritescan.SpriteParts.roof_beacon): the
                # Cop Car's and the SWAT Van's red/blue band, as a share of the roof's length from its front. None
                # when the roof has no such colour; the builder then keeps its own default position.
                "beacon": parts.roof_beacon(),
                "doors": info.get("doors", 4),
                # How many people the car carries (the game's `passengers` plus the driver): a car has no more doors
                # than seats, which is what tells a real four-door from the table splitting a coupe's door in two.
                "seats": int(info.get("passengers", 0)) + 1,
                # Where the game puts a pedestrian at this car's doors (car_info::doors, rx/ry in sprite pixels):
                # the Blender builder hangs the door panels there (build_car.py: add_doors).
                "door_px": info.get("door_px") or [],
                # The doors as the sprite's own opening frames show them (tools/cars/spritescan.py doors --out doors.json beside the
                # specs): the doorway's span along the body and the end the open door stays attached to. Absent for a
                # door the game has no delta art for — the builder then falls back to the table's door positions.
                "door_art": doors_measured.get(number, []),
                "sections": cut,
                # Per-pixel part segmentation (tools/cars/carparts.py): bonnet, roof, boot, glass, doors, bumpers,
                # grille, mirrors, lamps, vents and ornaments, with row-span contour profiles as fractions of the
                # body. The builder places its details from these measurements instead of guessing rectangles.
                "parts": carparts.analyse(parts),
                "rim": {"depth_px": rim["depth_px"], "half_px": rim["half_px"], "ratio": rim["ratio"],
                        "band_px": rim["band_px"], "end_rear_px": rim["end_rear_px"],
                        "end_front_px": rim["end_front_px"]} if rim else None,
                # The side elevation (tools/cars/vehicle_types.py): the heights a top-down sprite cannot show, guessed
                # per kind in one documented table, so the vertical layout is tunable instead of scattered literals.
                "profile": vehicle_types.profile(kind, style),
            }
            with open(os.path.join(args.dump_spec, "car_spec_%03d.json" % number), "w", encoding="utf-8") as handle:
                json.dump(spec, handle, indent=1)
            continue
        mesh, _dims = build_car(info, sprite)
        iou = plan_iou(mesh, info, sprite)
        ious.append(iou)
        if args.check:
            print("car %03d: %d triangles, plan IoU %.3f (sprite %d, %dx%d px)"
                  % (number, len(mesh.idx) // 3, iou, info["sprite"], info["w"], info["h"]))
            continue
        if not args.out:
            continue
        write_glb(target, mesh)
        written += 1
        print("car %03d: %d vertices, %d triangles, plan IoU %.3f -> %s"
              % (number, len(mesh.pos) // 3, len(mesh.idx) // 3, iou, name))
    for number, why in skipped:
        print("car %03d skipped: %s" % (number, why))
    if ious:
        print("%d cars, plan IoU min %.3f mean %.3f" % (len(ious), min(ious), sum(ious) / len(ious)))
    if args.out and not args.check:
        print("%d files written to %s" % (written, args.out))


if __name__ == "__main__":
    sys.exit(main())
