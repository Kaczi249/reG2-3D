"""Renders and inspects the addons' .glb models without the game.

A model is drawn from every side into one contact sheet (a small software rasterizer, no GL, no window), and measured:
bounds in cells, triangles per material, degenerate triangles, edges that are not shared by exactly two triangles
(holes in the surface), triangles whose winding disagrees with their normals, and — for a car — the plan silhouette
against the sprite it is meant to stand in for (IoU), the same measure tools/cars/cars.py reports while building.

    python3 tools/models/modelsheet.py --models "$GTA2_DIR/addons/models" --out dumped/model-views
    python3 tools/models/modelsheet.py --models "$GTA2_DIR/addons/models" --out dumped/model-views \
        --only car_000,car_030 --cars assets/specs/cars/cars.json --atlases "$GTA2_DIR/addons/atlases"

Output, in --out:

    views_<model>.png      the model from eight yaw angles plus top, bottom, front and side, with its numbers
    views_<model>_tex.png  the same views with the game's own sprite painted on the model — the plan projection the
                           renderer uses (models3d_draw.cpp: PlanUv / PlanRimUv), so a shape can be judged with the
                           art that will finally sit on it instead of with a placeholder colour
    sheet_<set>.png        one front view per model, a contact sheet to compare a whole set at a glance
    report.json            all the measurements, per model

The rasterizer is numpy only: orthographic, a key light plus a fill, a z-buffer, and a colour per material name so a
body, its glass and its tyres can be told apart. Nothing here reads the game's data files, so it also works on a
machine without GTA2.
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

import numpy as np
from PIL import Image, ImageDraw

# A recognisable colour per material name the port's models use; anything else takes its baseColorFactor.
MATERIAL_COLOURS = {
    "car_paint": (0.72, 0.16, 0.14),
    "car_glass": (0.10, 0.13, 0.18),
    "car_trim": (0.16, 0.16, 0.17),
    "car_chrome": (0.78, 0.80, 0.84),
    "car_lamp": (1.00, 0.94, 0.68),
    "car_lamp_rear": (0.80, 0.10, 0.10),
    "car_underbody": (0.10, 0.10, 0.10),
    "car_tyre": (0.07, 0.07, 0.08),
    "car_rim": (0.72, 0.72, 0.76),
    "car_side": (0.55, 0.12, 0.12),
    "ped_shirt": (0.35, 0.45, 0.70),
    "ped_pants": (0.28, 0.28, 0.34),
    "ped_skin": (0.72, 0.53, 0.40),
    "ped_hair": (0.16, 0.11, 0.08),
    "ped_shoes": (0.20, 0.16, 0.12),
    "ped_sleeve": (0.55, 0.30, 0.25),
    "ped_lip": (0.48, 0.26, 0.22),
    "ped_beard_4": (0.47, 0.35, 0.26),   # the stubble's own mix (models3d_draw.cpp: 0.60 skin + 0.26 hair)
    "ped_seam": (0.16, 0.11, 0.08),
    "ped_helmet": (0.13, 0.15, 0.18),
    "ped_helmet_visor": (0.86, 0.66, 0.18),
    "ped_helmet_badge": (0.80, 0.78, 0.70),
    "ped_vest_stripe": (0.80, 0.82, 0.84),
    "ped_vest_pad": (0.85, 0.63, 0.21),
    "ped_vest_badge": (0.82, 0.84, 0.82),
    "ped_cig": (0.86, 0.85, 0.80),
    "ped_ember": (0.95, 0.42, 0.10),
    "ped_iris": (0.14, 0.10, 0.07),
    "ped_pupil": (0.02, 0.02, 0.025),
    "ped_buckle": (0.58, 0.47, 0.22),
    "ped_sole": (0.09, 0.09, 0.10),
    "ped_jacket": (0.115, 0.120, 0.130),
    "ped_sleeve_jacket": (0.115, 0.120, 0.130),
    "ped_sleeve_rolled": (0.115, 0.120, 0.130),
    "ped_zip": (0.30, 0.30, 0.33),
    "ped_placket": (0.35, 0.45, 0.70),
    "ped_collar": (0.35, 0.45, 0.70),
    "ped_collar_crew": (0.35, 0.45, 0.70),
    "ped_button": (0.30, 0.26, 0.18),
    "ped_watch": (0.20, 0.16, 0.13),
    "ped_watch_face": (0.55, 0.56, 0.60),
    "ped_mannequin": (0.80, 0.78, 0.74),
    "ped_mannequin_eye": (0.90, 0.89, 0.86),
    "ped_mannequin_iris": (0.26, 0.24, 0.22),
    "ped_mannequin_brow": (0.44, 0.39, 0.35),
    "ped_mannequin_lip": (0.69, 0.60, 0.56),
}
VIEWS = [
    ("front", 0.0, 0.0),
    ("front-right", 45.0, -18.0),
    ("right", 90.0, 0.0),
    ("back-right", 135.0, -18.0),
    ("back", 180.0, 0.0),
    ("back-left", 225.0, -18.0),
    ("left", 270.0, 0.0),
    ("front-left", 315.0, -18.0),
    ("top", 0.0, -90.0),
    ("bottom", 0.0, 90.0),
    ("front-level", 0.0, -6.0),
    ("side-level", 90.0, -6.0),
]


def material_colour(name):
    """The sheet's own colour for a material, falling back on its family: a door's paint is the car's paint, a door's
    window is the car's glass (the file's own factor is white for a material the palette does not know)."""
    if name in MATERIAL_COLOURS:
        return MATERIAL_COLOURS[name]
    for stem in (name.rsplit("_door", 1)[0], name.rsplit("_", 1)[0]):
        if stem in MATERIAL_COLOURS:
            return MATERIAL_COLOURS[stem]
    return None


# ---- glTF reading: only what the port's models use ----


def read_glb(path):
    with open(path, "rb") as handle:
        data = handle.read()
    if data[:4] != b"glTF":
        raise ValueError("not a glb")
    offset, gltf, binary = 12, None, b""
    while offset + 8 <= len(data):
        length, kind = struct.unpack("<II", data[offset:offset + 8])
        chunk = data[offset + 8:offset + 8 + length]
        if kind == 0x4E4F534A:
            gltf = json.loads(chunk)
        elif kind == 0x004E4942:
            binary = chunk
        offset += 8 + length
    if gltf is None:
        raise ValueError("no json chunk")
    return gltf, binary


def read_accessor(gltf, binary, index):
    accessor = gltf["accessors"][index]
    view = gltf["bufferViews"][accessor["bufferView"]]
    base = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
    kind = accessor["componentType"]
    types = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
    width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[accessor["type"]]
    count = accessor["count"]
    dtype = np.dtype(types[kind])
    stride = view.get("byteStride") or dtype.itemsize * width
    out = np.zeros((count, width), dtype=np.float64)
    for i in range(count):
        start = base + i * stride
        out[i] = np.frombuffer(binary, dtype=dtype, count=width, offset=start)
    return out


def load_model(path):
    gltf, binary = read_glb(path)
    tris, normals, materials, mesh_ids, mat_ids = [], [], [], [], []
    mats, hinge, lift, slide, ramp, swing = [], [], [], [], [], []
    for material in gltf.get("materials", []):
        name = material.get("name", "unamed")
        colour = material_colour(name)
        if colour is None:
            factor = material.get("pbrMetallicRoughness", {}).get("baseColorFactor", [0.75, 0.75, 0.75, 1.0])
            colour = tuple(factor[:3])
        mats.append((name, colour))
        extras = material.get("extras", {}) or {}
        hinge.append(1 if extras.get("hinge") == "rear" else 0)
        lift.append(1 if extras.get("swing") == "up" else 0)
        slide.append(float(extras.get("slide", 0.0)) if extras.get("motion") == "slide" else 0.0)
        ramp.append(1 if extras.get("motion") == "ramp" else 0)
        swing.append(float(extras.get("angle", 0.0)) if "angle" in extras else 0.0)
    prim_index = 0  # the loader splits a model by primitive, so that is the renderer's mesh range too
    for mesh in gltf.get("meshes", []):
        for prim in mesh.get("primitives", []):
            prim_index += 1
            attrs = prim.get("attributes", {})
            if "POSITION" not in attrs:
                continue
            pos = read_accessor(gltf, binary, attrs["POSITION"])
            nrm = read_accessor(gltf, binary, attrs["NORMAL"]) if "NORMAL" in attrs else None
            index = read_accessor(gltf, binary, prim["indices"]).astype(np.int64).ravel()
            mat = prim.get("material", -1)
            colour = mats[mat][1] if 0 <= mat < len(mats) else (0.75, 0.75, 0.75)
            name = mats[mat][0] if 0 <= mat < len(mats) else "unamed"
            for t in range(0, len(index) - 2, 3):
                i0, i1, i2 = index[t], index[t + 1], index[t + 2]
                tris.append(pos[[i0, i1, i2]])
                if nrm is not None:
                    normals.append(nrm[[i0, i1, i2]])
                materials.append((name, colour))
                mesh_ids.append(prim_index)
                mat_ids.append(mat)
    if not tris:
        raise ValueError("no triangles")
    return {
        "triangles": np.array(tris, dtype=np.float64),
        "normals": np.array(normals, dtype=np.float64) if normals else None,
        "materials": materials,
        "mesh_ids": np.array(mesh_ids, dtype=np.int64),
        "mat_ids": np.array(mat_ids, dtype=np.int64),
        "hinge": hinge,
        "lift": lift,
        "slide": slide,
        "ramp": ramp,
        "swing": swing,
        "material_names": [entry[0] for entry in mats],
        "uv_spread": has_spread_uv(gltf, binary),
    }


def hide_materials(model, needles):
    """The model without the triangles of the named materials: a ped carries all nine hair styles and a door is a
    panel of its own, so a view of one style needs the others out of the way."""
    if not needles:
        return model
    names = model.get("material_names") or []
    mat_ids = model.get("mat_ids")
    if mat_ids is None:
        return model
    drop = np.zeros(len(model["triangles"]), dtype=bool)
    for i, name in enumerate(names):
        if any(n in name for n in needles):
            drop |= mat_ids == i
    if not drop.any():
        return model
    out = dict(model)
    out["triangles"] = model["triangles"][~drop]
    out["materials"] = [m for m, d in zip(model["materials"], drop) if not d]
    if model.get("normals") is not None:
        out["normals"] = model["normals"][~drop]
    out["mat_ids"] = mat_ids[~drop]
    out["mesh_ids"] = model["mesh_ids"][~drop] if model.get("mesh_ids") is not None else None
    return out


# The ped view filters the variant materials the way the renderer's PedWears / variant filter does (models3d_draw.cpp):
# one hair style, one beard, one face shape and the garment layers the outfit bitfield names. Without this a ped
# sheet drew all nine hairstyles, four beards and three faces on top of each other, so the afro stuck out of the cap.
PED_SHORT_SLEEVES = 1 << 0
PED_BARE_ARMS = 1 << 1
PED_VEST = 1 << 2
PED_GLOVES = 1 << 3
PED_DUTY_BELT = 1 << 4
PED_BOOTS = 1 << 5
PED_CARGO_PANTS = 1 << 6
PED_HELMET = 1 << 7
PED_JACKET = 1 << 8
PED_ROLLED_SLEEVES = 1 << 9
PED_WATCH = 1 << 10
PED_MANNEQUIN = 1 << 11     # the store dummy (the NEKKID cheat's look): hides every other ped part
PED_VEST_BADGE = 1 << 12    # the SWAT chest star
PED_PADS = 1 << 13          # the hi-vis vest's shoulder pads
PED_TEE = PED_SHORT_SLEEVES | PED_BARE_ARMS | PED_JACKET


def ped_variant_visible(name, hair=0, beard=0, face=0, outfit=0):
    if "ped_mannequin" in name:
        return bool(outfit & PED_MANNEQUIN)
    if outfit & PED_MANNEQUIN:
        return False
    if (outfit & PED_HELMET) and name.startswith("ped_hair_"):
        return False
    if "ped_helmet" in name:
        return bool(outfit & PED_HELMET)
    if "ped_cig" in name or "ped_ember" in name:
        return False
    if name.startswith("ped_hair_"):
        return len(name) > 9 and name[9].isdigit() and int(name[9]) == hair
    if name.startswith("ped_beard_") and len(name) > 10 and name[10].isdigit():
        if int(name[10]) != beard:
            return False
    if len(name) >= 3 and name[-3] == "_" and name[-2] == "f" and name[-1] in "01234567":
        if int(name[-1]) != face:
            return False
    if "ped_sleeve_long" in name:
        return (outfit & (PED_SHORT_SLEEVES | PED_BARE_ARMS | PED_JACKET | PED_ROLLED_SLEEVES)) == 0
    if "ped_sleeve_short" in name:
        return bool(outfit & PED_SHORT_SLEEVES)
    if "ped_sleeve_jacket" in name:
        return bool(outfit & PED_JACKET) and not (outfit & PED_ROLLED_SLEEVES)
    if "ped_sleeve_rolled" in name:
        return bool(outfit & PED_ROLLED_SLEEVES)
    if "ped_jacket" in name:
        return bool(outfit & PED_JACKET)
    if "ped_zip" in name:
        return bool(outfit & PED_JACKET)
    if "ped_placket" in name or "ped_button" in name:
        return (outfit & PED_TEE) == 0
    if "ped_collar_crew" in name:
        return (outfit & PED_TEE) != 0
    if "ped_collar" in name:
        return (outfit & PED_TEE) == 0
    if "ped_watch" in name:
        return bool(outfit & PED_WATCH)
    if "ped_vest_badge" in name:
        return bool(outfit & PED_VEST_BADGE)
    if "ped_vest_pad" in name:
        return bool(outfit & PED_PADS)
    if "ped_vest" in name:
        return bool(outfit & PED_VEST)
    if "ped_gloves" in name:
        return bool(outfit & PED_GLOVES)
    if "ped_pouch" in name or "ped_holster" in name:
        return bool(outfit & PED_DUTY_BELT)
    if "ped_pants_pocket" in name:
        return bool(outfit & PED_CARGO_PANTS)
    if "ped_shoes_boot" in name:
        return bool(outfit & PED_BOOTS)
    if "ped_shoes_low" in name:
        return (outfit & PED_BOOTS) == 0
    return True


def filter_ped(model, hair=0, beard=0, face=0, outfit=0):
    """The ped model with only the chosen variant materials left (one hair style, beard, face, outfit)."""
    names = model.get("material_names") or []
    mat_ids = model.get("mat_ids")
    if mat_ids is None:
        return model
    drop_ids = {i for i, name in enumerate(names) if not ped_variant_visible(name, hair, beard, face, outfit)}
    if not drop_ids:
        return model
    drop = np.isin(mat_ids, list(drop_ids))
    if not drop.any():
        return model
    out = dict(model)
    out["triangles"] = model["triangles"][~drop]
    out["materials"] = [m for m, d in zip(model["materials"], drop) if not d]
    if model.get("normals") is not None:
        out["normals"] = model["normals"][~drop]
    out["mat_ids"] = mat_ids[~drop]
    out["mesh_ids"] = model["mesh_ids"][~drop] if model.get("mesh_ids") is not None else None
    return out


def open_doors(model, fraction=0.72):
    """The door panels swung open the way the renderer's own uDoorAngle does (open x side x 1.30 rad about the hinge),
    so a door that carries its glass with it can be judged offline instead of only in the game."""
    names = model.get("material_names")
    if not names:  # the per-triangle list is not indexed by the file's material ids
        return model
    hinges = model.get("hinge") or [0] * len(names)
    lifts = model.get("lift") or [0] * len(names)
    slides = model.get("slide") or [0.0] * len(names)
    ramps = model.get("ramp") or [0] * len(names)
    swings = model.get("swing") or [0.0] * len(names)
    mat_ids, mesh_ids = model.get("mat_ids"), model.get("mesh_ids")
    if mat_ids is None or mesh_ids is None:
        return model
    tris = model["triangles"].copy()
    panels = {}
    for t in range(len(tris)):
        name = names[int(mat_ids[t])]
        if "door_" not in name:
            continue
        tail = name.split("door_", 1)[1]
        if not tail[:1].isdigit():
            continue
        mat = int(mat_ids[t])
        entry = panels.setdefault(int(mesh_ids[t]), {"door": int(tail[0]), "hinge": int(hinges[mat]),
                                                     "lift": int(lifts[mat]), "slide": float(slides[mat]),
                                                     "ramp": int(ramps[mat]), "swing": float(swings[mat]),
                                                     "rows": []})
        entry["rows"].append(t)
    if not panels:
        return model
    # A sliding door translates along the body (the renderer's uDoorSlide branch: travel x open fraction, lifted a
    # centimetre off the flank) and a ramp folds down about its bottom edge; neither joins the hinge slots below.
    for entry in panels.values():
        if entry["slide"]:
            part = tris[entry["rows"]]
            side = np.where(part[:, :, 0] < 0.0, -1.0, 1.0)
            part[:, :, 2] += entry["slide"] * fraction
            part[:, :, 0] += side * 0.010 * min(1.0, max(0.0, fraction / 0.25))
            tris[entry["rows"]] = part
            entry["kind"] = "slide"
        elif entry["ramp"]:
            part = tris[entry["rows"]]
            hinge_y, hinge_z = float(part[:, :, 1].min()), float(part[:, :, 2].max())
            angle = fraction * 1.5708
            ca, sa = math.cos(angle), math.sin(angle)
            rel_y, rel_z = part[:, :, 1] - hinge_y, part[:, :, 2] - hinge_z
            part[:, :, 1] = hinge_y + rel_y * ca - rel_z * sa
            part[:, :, 2] = hinge_z + rel_y * sa + rel_z * ca
            tris[entry["rows"]] = part
            entry["kind"] = "ramp"
        else:
            entry["kind"] = "lift" if entry["lift"] else "swing"
    panels = {k: v for k, v in panels.items() if v["kind"] in ("swing", "lift")}
    if not panels:
        out = dict(model)
        out["triangles"] = tris
        out["normals"] = None
        out["doors"] = []
        return out
    # The renderer's own hinge rule: the outer face of the painted panel, shared by every mesh of that door (the
    # paint and its window) and split into slots by the side of the car so a van's two back leaves stay apart.
    slots = {}
    for entry in panels.values():
        points = tris[entry["rows"]].reshape(-1, 3)
        low, high = float(points[:, 0].min()), float(points[:, 0].max())
        # The hinge is the outer edge: the end farther from the car's centre line (a rear leaf half fills the rear
        # wall from the centre line out, so its bounds touch 0 on the inner side).
        hinge_x = low if abs(low) > abs(high) else high
        if entry["lift"]:
            # A lift door turns about the roof line: the second hinge coordinate is the top of the door (the
            # renderer: material extras `swing = "up"`, models3d_draw.cpp).
            hinge_y = float(points[:, 1].max())
            entry["hinge_x"], entry["hinge_z"], entry["hinge"] = hinge_x, hinge_y, entry["hinge"]
            key = (entry["door"] & 3, -1 if hinge_x < 0.0 else 1)
            slot = slots.setdefault(key, [hinge_x, hinge_y])
            slot[0] = max(slot[0], hinge_x, key=abs)
            slot[1] = max(slot[1], hinge_y)
            entry["slot"] = slot
            continue
        hinge_z = float(points[:, 2].max()) if entry["hinge"] == 1 else float(points[:, 2].min())
        entry["hinge_x"], entry["hinge_z"], entry["hinge"] = hinge_x, hinge_z, entry["hinge"]
        key = (entry["door"] & 3, -1 if hinge_x < 0.0 else 1)
        if key not in slots:
            slots[key] = [hinge_x, hinge_z]
        else:
            if abs(hinge_x) > abs(slots[key][0]):
                slots[key][0] = hinge_x
            slots[key][1] = max(slots[key][1], hinge_z) if entry["hinge"] == 1 else min(slots[key][1], hinge_z)
        entry["slot"] = slots[key]
    for entry in panels.values():
        hinge_x, hinge_z = entry["slot"]
        swing = entry["swing"] if entry["swing"] > 0.0 else 1.30
        cos_a, sin_a = math.cos(fraction * swing), math.sin(fraction * swing)
        rows = entry["rows"]
        part = tris[rows]
        if entry["lift"]:
            # The renderer's lift branch: rotate about the z axis through (hinge x, hinge y), the panel's underside up.
            side = -1.0 if hinge_x < 0.0 else 1.0
            rel_x, rel_y = part[:, :, 0] - hinge_x, part[:, :, 1] - hinge_z
            part[:, :, 0] = hinge_x + rel_x * cos_a - side * rel_y * sin_a
            part[:, :, 1] = hinge_z + rel_y * cos_a + side * rel_x * sin_a
            tris[rows] = part
            continue
        angle = -fraction * swing if hinge_x < 0.0 else fraction * swing
        ca, sa = math.cos(angle), math.sin(angle)
        rel_x, rel_z = part[:, :, 0] - hinge_x, part[:, :, 2] - hinge_z
        part[:, :, 0] = hinge_x + rel_x * ca + rel_z * sa
        part[:, :, 2] = hinge_z - rel_x * sa + rel_z * ca
        tris[rows] = part
    out = dict(model)
    out["triangles"] = tris
    out["normals"] = None
    out["doors"] = sorted({(entry["door"], round(entry["slot"][0], 4), round(entry["slot"][1], 4))
                           for entry in panels.values()})
    return out


def has_spread_uv(gltf, binary):
    """True when the UVs cover more than one point of the sheet, which is when the renderer samples a texture."""
    for mesh in gltf.get("meshes", []):
        for prim in mesh.get("primitives", []):
            uv = prim.get("attributes", {}).get("TEXCOORD_0")
            if uv is None:
                continue
            values = read_accessor(gltf, binary, uv)
            if len(values) and (values.max(axis=0) - values.min(axis=0)).max() > 1e-4:
                return True
    return False


def sprite_art(sprite, threshold=128):
    """The sprite's art box the way the game sees it: a texel of alpha below 0x80 is transparent to the renderer
    (SpritePixel in port/src/frame3d.cpp), so the faint halo a sprite carries — its own soft drop shadow — is not
    part of the car. Cropping on the alpha alone stretched the comparison by those rows: a coupe came out 6 % longer
    than the car the player sees."""
    alpha = sprite.split()[3].point(lambda v: 255 if v >= threshold else 0)
    box = alpha.getbbox()
    return sprite.crop(box) if box else sprite


# ---- the rasterizer ----


def model_scale(triangles, size):
    """Pixels per model unit, one per model: every view of it then has the same size on the sheet."""
    centre = (triangles.reshape(-1, 3).min(axis=0) + triangles.reshape(-1, 3).max(axis=0)) * 0.5
    radius = np.linalg.norm(triangles.reshape(-1, 3) - centre, axis=1).max()
    return (size * 0.44) / max(radius, 1e-6)


def render_view(triangles, colours, yaw_deg, pitch_deg, size, scale=None, paint=None, normals=None,
                vertex_normals=None):
    """One orthographic view: yaw about Z (the level's up), pitch down/up, centred on the model's own centre.

    `paint`, when given, is called per visible pixel as paint(triangle, position, outward_normal) -> rgb and replaces
    the material colour with the game's sprite projected on the model (see sprite_painter). `vertex_normals`
    (per-triangle, per-corner rest normals in model space, like `normals`) shades smoothly across each face instead of
    by its flat normal — the posed ped strip uses it so the skinning shows as shading, as in the game."""
    tri = triangles - (triangles.reshape(-1, 3).min(axis=0) + triangles.reshape(-1, 3).max(axis=0)) * 0.5
    yaw, pitch = math.radians(yaw_deg), math.radians(pitch_deg)
    # The camera looks along -Y at yaw 0 (the model's front is -Z of the game, that is +Y of a glTF file... the
    # file is Y up, so the level's Z is the file's -Y): rotate about the file's up axis, then pitch.
    cy, sy = math.cos(yaw), math.sin(yaw)
    cp, sp = math.cos(pitch), math.sin(pitch)
    rot_y = np.array([[cy, 0.0, sy], [0.0, 1.0, 0.0], [-sy, 0.0, cy]])
    rot_x = np.array([[1.0, 0.0, 0.0], [0.0, cp, -sp], [0.0, sp, cp]])
    view = tri @ rot_y.T @ rot_x.T
    vn = None
    if vertex_normals is not None:
        vn = np.asarray(vertex_normals, dtype=np.float64) @ rot_y.T @ rot_x.T
    # Screen: x right, y up, depth along -z.
    extent = np.abs(view[:, :, :2]).max()
    if scale is None:
        scale = (size * 0.44) / max(extent, 1e-6)
    xs = view[:, :, 0] * scale + size * 0.5
    ys = size * 0.5 - view[:, :, 1] * scale
    # The camera sits on the model's -Z (its front) and looks towards +Z: the nearest surface has the smallest z,
    # and the z-buffer keeps the largest value, so depth is -z.
    zs = -view[:, :, 2]
    light = np.array([0.35, 0.55, 0.75])
    light /= np.linalg.norm(light)
    image = np.full((size, size, 3), 0.10, dtype=np.float32)  # a grey background: dark parts still read
    zbuf = np.full((size, size), -np.inf, dtype=np.float32)
    for t in range(len(triangles)):
        x0, x1, x2 = xs[t]
        y0, y1, y2 = ys[t]
        lo_x, hi_x = int(max(0, math.floor(min(x0, x1, x2)))), int(min(size - 1, math.ceil(max(x0, x1, x2))))
        lo_y, hi_y = int(max(0, math.floor(min(y0, y1, y2)))), int(min(size - 1, math.ceil(max(y0, y1, y2))))
        if lo_x > hi_x or lo_y > hi_y:
            continue
        area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
        if abs(area) < 1e-9:
            continue
        px, py = np.meshgrid(np.arange(lo_x, hi_x + 1) + 0.5, np.arange(lo_y, hi_y + 1) + 0.5)
        w0 = ((x1 - px) * (y2 - py) - (x2 - px) * (y1 - py)) / area
        w1 = ((x2 - px) * (y0 - py) - (x0 - px) * (y2 - py)) / area
        w2 = 1.0 - w0 - w1
        inside = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
        if not inside.any():
            continue
        depth = w0 * zs[t][0] + w1 * zs[t][1] + w2 * zs[t][2]
        window = zbuf[lo_y:hi_y + 1, lo_x:hi_x + 1]
        keep = inside & (depth > window)
        if not keep.any():
            continue
        normal = np.cross(view[t][1] - view[t][0], view[t][2] - view[t][0])
        length = np.linalg.norm(normal)
        if length < 1e-9:
            continue
        normal = normal / length
        shade = 0.45 + 0.55 * abs(float(np.dot(normal, light)))
        b0, b1, b2 = w0[keep], w1[keep], w2[keep]
        if vn is not None:
            n = b0[:, None] * vn[t][0] + b1[:, None] * vn[t][1] + b2[:, None] * vn[t][2]
            nl = np.linalg.norm(n, axis=1)
            pixel_shade = np.full((len(b0), 1), shade, dtype=np.float32)
            good = nl > 1e-9
            pixel_shade[good, 0] = 0.45 + 0.55 * np.abs((n[good] / nl[good, None]) @ light)
            colour = np.array(colours[t], dtype=np.float32)[None, :] * pixel_shade
        else:
            pixel_shade = shade
            colour = np.array(colours[t], dtype=np.float32) * shade
        if paint is not None and paint.wants(t):
            # The barycentrics are the same in any affine projection, so the model-space point and its own normal
            # come straight out of them: the sprite is sampled where the renderer would sample it.
            tri = triangles[t]
            pos = (b0[:, None] * tri[0] + b1[:, None] * tri[1] + b2[:, None] * tri[2])
            model_n = np.cross(tri[1] - tri[0], tri[2] - tri[0])
            mlen = np.linalg.norm(model_n)
            if mlen > 1e-12:
                model_n = model_n / mlen
                if normals is not None:
                    # The model's own vertex normal says which side the face is on; the winding can be either.
                    flip = float(np.dot(model_n, normals[t].mean(axis=0)))
                    if flip < 0.0:
                        model_n = -model_n
                else:
                    flip = float(np.dot(model_n, view[t][0] - view[t][1]))
                q = np.repeat(model_n[None, :], len(pos), axis=0)
                colour = paint.color(t, pos, q) * pixel_shade
        window[keep] = depth[keep]
        image[lo_y:hi_y + 1, lo_x:hi_x + 1][keep] = colour
    return image, scale, extent


# ---- analysis ----


def analyse(model, name):
    tri = model["triangles"]
    flat = tri.reshape(-1, 3)
    lo, hi = flat.min(axis=0), flat.max(axis=0)
    counts = {}
    for mat, _colour in model["materials"]:
        counts[mat] = counts.get(mat, 0) + 1
    geometric = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    areas = np.linalg.norm(geometric, axis=1) * 0.5
    degenerate = int((areas < 1e-9).sum())
    inverted = None
    if model["normals"] is not None:
        vertex = model["normals"].mean(axis=1)
        lengths = np.linalg.norm(geometric, axis=1) * np.linalg.norm(vertex, axis=1)
        dots = (geometric * vertex).sum(axis=1) / np.maximum(lengths, 1e-12)
        inverted = int((dots < 0).sum())
    # Every edge of a closed surface is used by exactly two triangles; a hole leaves one, a T-junction three or more.
    keys = {}
    for t in range(len(tri)):
        for a, b in ((0, 1), (1, 2), (2, 0)):
            p, q = tuple(np.round(tri[t][a], 6)), tuple(np.round(tri[t][b], 6))
            key = (p, q) if p <= q else (q, p)
            keys[key] = keys.get(key, 0) + 1
    once = sum(1 for v in keys.values() if v == 1)
    many = sum(1 for v in keys.values() if v > 2)
    return {
        "model": name,
        "triangles": int(len(tri)),
        "vertices": int(len(flat)),
        "size": [round(float(hi[i] - lo[i]), 4) for i in range(3)],
        "min": [round(float(lo[i]), 4) for i in range(3)],
        "max": [round(float(hi[i]), 4) for i in range(3)],
        "materials": dict(sorted(counts.items())),
        "door_materials": sorted(m for m in counts if "door_" in m),
        "door_glass_materials": sorted(m for m in counts if "door_" in m and "glass" in m),
        "degenerate": degenerate,
        "inverted_winding": inverted,
        "edges_used_once": once,
        "edges_used_more_than_twice": many,
        "uv_spread": bool(model["uv_spread"]),
        "open_surface": once > 0,
    }


def plan_overlay(model, sprite, width_cells, length_cells, scale=4):
    """The same silhouette as plan_iou, drawn: the sprite's art dimmed, the model's plan in green where they cover
    the same texel, red where only the model is, blue where only the sprite is. The outline is where a body is
    built from the sprite first and the heights come later, so "where does the plan miss" has to be a picture.

    The art's first row is the car's rear and the model's front is -z (the same the renderer's PlanUv reads:
    v = 0.5 - z / length), so the z axis is drawn bottom-up — without that flip the sprite stood on its head and a
    van's waist (near its nose) was judged as if it were near the tail."""
    from PIL import ImageDraw

    art = sprite_art(sprite)
    width_px, height_px = art.size
    cell_x, cell_z = width_cells / width_px, length_cells / height_px
    big = art.resize((width_px * scale, height_px * scale), Image.NEAREST)
    mine_img = Image.new("1", big.size, 0)
    draw = ImageDraw.Draw(mine_img)
    flat = model["triangles"].reshape(-1, 3)
    mid_x = (flat[:, 0].min() + flat[:, 0].max()) * 0.5
    mid_z = (flat[:, 2].min() + flat[:, 2].max()) * 0.5
    cx, cz = width_px * scale * 0.5, height_px * scale * 0.5
    for t in model["triangles"]:
        pts = [(cx + (v[0] - mid_x) / cell_x * scale, cz - (v[2] - mid_z) / cell_z * scale) for v in t]
        draw.polygon(pts, fill=1)
    theirs = np.asarray(big.split()[3].point(lambda v: 1 if v >= 128 else 0)) > 0
    mine = np.asarray(mine_img) > 0
    out = (np.asarray(big.convert("RGB")).astype(np.float32) * 0.45).astype(np.uint8)
    out[mine & theirs] = (70, 200, 90)
    out[mine & ~theirs] = (220, 60, 60)
    out[~mine & theirs] = (70, 110, 230)
    return Image.fromarray(out)


def plan_iou(model, sprite, width_cells, length_cells, scale=4):
    """The model's plan silhouette (x/z seen from above) against a sprite's art, as cars measures it."""
    from PIL import ImageDraw

    art = sprite_art(sprite)
    width_px, height_px = art.size
    cell_x, cell_z = width_cells / width_px, length_cells / height_px
    canvas = Image.new("1", (width_px * scale, height_px * scale), 0)
    draw = ImageDraw.Draw(canvas)
    flat = model["triangles"].reshape(-1, 3)
    mid_x = (flat[:, 0].min() + flat[:, 0].max()) * 0.5
    mid_z = (flat[:, 2].min() + flat[:, 2].max()) * 0.5
    cx, cz = width_px * scale * 0.5, height_px * scale * 0.5
    for t in model["triangles"]:
        pts = [(cx + (v[0] - mid_x) / cell_x * scale, cz - (v[2] - mid_z) / cell_z * scale) for v in t]
        draw.polygon(pts, fill=1)
    mask = art.resize((width_px * scale, height_px * scale), Image.LANCZOS).split()[3].point(
        lambda v: 1 if v >= 128 else 0, mode="1")
    # Compared per pixel, not per byte: a mode-"1" image packs eight scale-4 subpixels into one byte, and the
    # old `canvas.tobytes()` / `mask.tobytes()` zip counted a byte as set when any of its eight subpixels was, so a
    # flank that moved by up to two art pixels scored the same (turn 630: the Fire Truck's body was two art pixels
    # too wide on each side and the score rose 0.0015 for a 0.019 gain in true overlap).
    mine = np.asarray(canvas) > 0
    theirs = np.asarray(mask) > 0
    inter = int((mine & theirs).sum())
    union = int((mine | theirs).sum())
    return (inter / union) if union else 0.0


def load_atlas_crops(folder):
    with open(os.path.join(folder, "car_body.json"), "r", encoding="utf-8") as handle:
        manifest = json.load(handle)
    pages = {}
    best = {}
    for entry in manifest["sprites"]:
        rank = (0 if (entry["palette"] == 2 and entry["remap"] == 0) else 1, entry["palette"], entry["remap"])
        if entry["index"] not in best or rank < best[entry["index"]][0]:
            best[entry["index"]] = (rank, entry)
    crops = {}
    for index, (_rank, entry) in best.items():
        page = entry["page"]
        if page not in pages:
            name = "car_body.png" if page == 0 else "car_body_%d.png" % (page + 1)
            pages[page] = Image.open(os.path.join(folder, name)).convert("RGBA")
        crops[index] = pages[page].crop((entry["x"], entry["y"], entry["x"] + entry["w"],
                                         entry["y"] + entry["h"]))
    return crops


# ---- the game's sprite, projected the way the renderer projects it ----


class SpritePainter:
    """The renderer's plan projection (models3d_draw.cpp: PlanUv / PlanRimUv) applied to a model's triangles.

    The game paints a car from its own sprite, at draw time, with no uv in the model file: the top faces read the
    sprite as a plan (x across, z along), the flanks read the sprite's outermost columns — its outline band — and the
    ends read the first and last rows. This is that rule, so the contact sheet shows what the game will actually
    show on the shape. The rim and end strips the renderer rebuilds are approximated here by the sprite's own edge
    columns and rows: enough to judge the shape and how the art lands on it, not a second implementation of the
    renderer."""

    PAINTED = ("car_paint", "car_glass", "car_paint_door_", "car_glass_door_")

    def __init__(self, sprite, width_cells, length_cells, height_cells, materials):
        art = sprite_art(sprite).convert("RGBA")
        self.art = np.asarray(art).astype(np.float32) / 255.0
        self.ah, self.aw = self.art.shape[:2]
        self.width = max(width_cells, 1e-4)
        self.length = max(length_cells, 1e-4)
        self.height = max(height_cells, 1e-4)
        self.materials = materials
        self._wants = [any(name.startswith(prefix) for prefix in self.PAINTED) for name, _c in materials]

    def wants(self, t):
        return self._wants[t]

    def _sample(self, u, v):
        ix = np.clip((u * self.aw).astype(np.int32), 0, self.aw - 1)
        iy = np.clip((v * self.ah).astype(np.int32), 0, self.ah - 1)
        texel = self.art[iy, ix]
        # A transparent texel (the sprite's outline) keeps the material's own colour instead of painting black.
        return texel[:, :3], texel[:, 3] >= 0.5

    def color(self, t, p, q):
        n = len(p)
        t_up = np.clip(p[:, 1] / self.height, 0.0, 1.0)
        u_plan = p[:, 0] / self.width + 0.5
        v_plan = 0.5 - p[:, 2] / self.length
        out = np.repeat(np.array(self.materials[t][1], dtype=np.float32)[None, :], n, axis=0)
        top = q[:, 1] > 0.55
        flank = (~top) & (np.abs(q[:, 0]) >= np.abs(q[:, 2])) & (np.abs(q[:, 0]) > 0.15)
        ends = ~top & ~flank
        if top.any():
            colour, solid = self._sample(u_plan[top], v_plan[top])
            out[top] = np.where(solid[:, None], colour, out[top])
        if flank.any():
            right = q[flank, 0] > 0.0
            edge_u = np.where(right, 0.97, 0.03)
            body_u = np.where(right, 0.84, 0.16)
            rim, rim_solid = self._sample(edge_u, v_plan[flank])
            panel, panel_solid = self._sample(body_u, v_plan[flank])
            above = np.clip((t_up[flank] - 0.16) / 0.45, 0.0, 1.0)[:, None]
            mixed = rim * (1.0 - above) + panel * above
            solid = (rim_solid & (1.0 - above[:, 0] > 0.5)) | (panel_solid & (above[:, 0] >= 0.5))
            out[flank] = np.where(solid[:, None], mixed, out[flank])
        if ends.any():
            front = q[ends, 2] <= 0.0
            v_end = np.where(front, 0.97, 0.03)
            colour, solid = self._sample(u_plan[ends], v_end)
            out[ends] = np.where(solid[:, None], colour, out[ends])
        return out


# ---- the sheets ----


def model_sheet(views, title, subtitle, size):
    cols = 4
    rows = (len(views) + cols - 1) // cols
    pad = 6
    label = 14
    sheet = Image.new("RGB", (cols * (size + pad) + pad, rows * (size + pad + label) + pad + 18), (24, 26, 30))
    draw = ImageDraw.Draw(sheet)
    draw.text((pad, 2), title + "   " + subtitle, fill=(230, 230, 235))
    for i, (name, image) in enumerate(views):
        x = pad + (i % cols) * (size + pad)
        y = 18 + pad + (i // cols) * (size + pad + label)
        sheet.paste(image if isinstance(image, Image.Image) else
                    Image.fromarray(np.clip(image * 255.0, 0, 255).astype(np.uint8)), (x, y))
        draw.rectangle([x, y, x + size - 1, y + size - 1], outline=(48, 52, 58))
        draw.text((x + 2, y + size + 1), name, fill=(170, 176, 186))
    return sheet


def contact_sheet(images, size, columns=8):
    rows = (len(images) + columns - 1) // columns
    label = 12
    sheet = Image.new("RGB", (columns * (size + 4) + 4, rows * (size + label + 4) + 4), (24, 26, 30))
    draw = ImageDraw.Draw(sheet)
    for i, (name, image) in enumerate(images):
        x = 4 + (i % columns) * (size + 4)
        y = 4 + (i // columns) * (size + label + 4)
        sheet.paste(image, (x, y))
        draw.text((x + 1, y + size + 1), name, fill=(170, 176, 186))
    return sheet


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--models", required=True, help="models folder; .glb files are read recursively")
    parser.add_argument("--out", required=True, help="folder for the sheets and report.json")
    parser.add_argument("--only", default="", help="comma separated model numbers (car_000 -> 0), all by default")
    parser.add_argument("--size", type=int, default=256, help="pixels per view (default 256)")
    parser.add_argument("--cars", default="", help="cars.json from REG2_3D_CARDBG, for the sprite comparison")
    parser.add_argument("--atlases", default="", help="addons/atlases, for the sprite comparison")
    parser.add_argument("--no-sheets", action="store_true", help="analysis only")
    parser.add_argument("--plan", action="store_true", help="also write plan_<model>.png: the model's outline over the sprite's")
    parser.add_argument("--doors", action="store_true", help="also write views_<model>_doors.png: the doors swung open")
    parser.add_argument("--hide", default="", help="comma separated material name parts to leave out of the views")
    parser.add_argument("--ped-hair", type=int, default=0, help="ped variant to draw: hair style 0..8 (default 0)")
    parser.add_argument("--ped-beard", type=int, default=0, help="ped variant to draw: beard 0..3 (default 0)")
    parser.add_argument("--ped-face", type=int, default=0, help="ped variant to draw: face shape 0..2 (default 0)")
    parser.add_argument("--ped-outfit", type=int, default=0,
                        help="ped garment bits (1 short sleeves, 2 bare arms, 4 vest, 8 gloves, 16 duty belt, "
                             "32 boots, 64 cargo pants, 128 helmet, 256 jacket, 512 rolled sleeves, 1024 watch; "
                             "default 0)")
    parser.add_argument("--all-ped-variants", action="store_true",
                        help="draw every ped hair/beard/face/garment layer at once (the old overlapping preview)")
    args = parser.parse_args()
    os.makedirs(args.out, exist_ok=True)

    # --only takes car numbers (0,15) or model names (ped_000, obj_0)
    wanted_numbers, wanted_names = set(), set()
    for token in (t.strip() for t in args.only.split(",")):
        if not token:
            continue
        if token.isdigit():
            wanted_numbers.add(int(token))
        else:
            wanted_names.add(token)
    filter_on = bool(wanted_numbers or wanted_names)
    table = {}
    if args.cars:
        with open(args.cars, "r", encoding="utf-8") as handle:
            table = {int(car["car"]): car for car in json.load(handle)["cars"]}
    sprites = load_atlas_crops(args.atlases) if (args.cars and args.atlases) else {}

    files = []
    for folder, _dirs, names in os.walk(args.models):
        for name in names:
            if name.endswith(".glb"):
                files.append(os.path.relpath(os.path.join(folder, name), args.models))
    files.sort()
    report, front_views = [], []
    for file in files:
        stem = os.path.splitext(os.path.basename(file))[0]
        kind = stem.split("_")[0]
        number = None
        tail = stem.split("_")[-1]
        if tail.isdigit():
            number = int(tail)
        if filter_on and stem not in wanted_names and not (kind == "car" and number in wanted_numbers):
            continue
        path = os.path.join(args.models, file)
        try:
            model = load_model(path)
        except Exception as error:  # a broken file must be reported, not stop the run
            print("%s: cannot load: %s" % (stem, error))
            report.append({"model": stem, "error": str(error)})
            continue
        if kind == "ped" and not args.all_ped_variants:
            model = filter_ped(model, args.ped_hair, args.ped_beard, args.ped_face, args.ped_outfit)
        hidden = [n.strip() for n in args.hide.split(",") if n.strip()]
        if hidden:
            model = hide_materials(model, hidden)
        info = analyse(model, stem)
        if table and number is not None and number in table and table[number]["sprite"] in sprites:
            car = table[number]
            sprite = sprites[car["sprite"]]
            info["sprite"] = car["sprite"]
            info["plan_iou"] = round(plan_iou(model, sprite, car["w"] / 64.0, car["h"] / 64.0), 4)
            if args.plan:
                overlay = plan_overlay(model, sprite, car["w"] / 64.0, car["h"] / 64.0)
                if overlay is not None:
                    overlay.save(os.path.join(args.out, "plan_%s.png" % stem))
        if info["door_materials"]:
            info["doors_opened"] = open_doors(model).get("doors", [])
        report.append(info)
        if not args.no_sheets:
            views = []
            scale = model_scale(model["triangles"], args.size)
            # Turn 823: the views shade with the file's own NORMAL attribute, the way the game draws the model
            # (models3d.cpp reads it). Per-triangle flat normals made every smooth surface (the loft, the welded
            # strips, the glass panes) look like a patchwork of flat plates — the sheets showed "blocks" the game
            # never draws.
            for name, yaw, pitch in VIEWS:
                image, _scale, _extent = render_view(model["triangles"], [c for _n, c in model["materials"]],
                                                     yaw, pitch, args.size, scale,
                                                     vertex_normals=model.get("normals"))
                views.append((name, Image.fromarray(np.clip(image * 255, 0, 255).astype(np.uint8))))
            front_views.append((stem, views[0][1]))
            summary = "%d tri, %d mat, size %.2f x %.2f x %.2f" % (
                info["triangles"], len(info["materials"]), info["size"][0], info["size"][1], info["size"][2])
            if "plan_iou" in info:
                summary += ", plan IoU %.3f" % info["plan_iou"]
            model_sheet(views, stem, summary, args.size).save(os.path.join(args.out, "views_%s.png" % stem))
            # The same views painted with the game's own sprite, the way the renderer projects it: a shape judged
            # with its placeholder colours can look right and still wear the art wrongly.
            if "sprite" in info:
                painter = SpritePainter(sprites[info["sprite"]], table[number]["w"] / 64.0,
                                        table[number]["h"] / 64.0, info["size"][1], model["materials"])
                painted = []
                for name, yaw, pitch in VIEWS:
                    image, _scale, _extent = render_view(model["triangles"], [c for _n, c in model["materials"]],
                                                         yaw, pitch, args.size, scale, paint=painter,
                                                         normals=model["normals"], vertex_normals=model.get("normals"))
                    painted.append((name, Image.fromarray(np.clip(image * 255, 0, 255).astype(np.uint8))))
                model_sheet(painted, stem + " (sprite)", summary, args.size).save(
                    os.path.join(args.out, "views_%s_tex.png" % stem))
            # A door panel carries its window: with the doors swung open (the renderer's own hinge and angle) the
            # window has to travel with the panel and stay in its opening, which cannot be seen in a static view.
            if args.doors and info["door_materials"]:
                opened = open_doors(model)
                if opened is not model:
                    door_views = []
                    for name, yaw, pitch in VIEWS:
                        image, _scale, _extent = render_view(opened["triangles"],
                                                             [c for _n, c in opened["materials"]],
                                                             yaw, pitch, args.size, scale)
                        door_views.append((name, Image.fromarray(np.clip(image * 255, 0, 255).astype(np.uint8))))
                    caption = summary + ", doors open" + (", glass" if info["door_glass_materials"] else ", no glass")
                    model_sheet(door_views, stem, caption, args.size).save(
                        os.path.join(args.out, "views_%s_doors.png" % stem))
        print("%-10s %5d tri  size %6.3f %6.3f %6.3f  mats %d%s%s%s" % (
            stem, info["triangles"], info["size"][0], info["size"][1], info["size"][2], len(info["materials"]),
            ("  open %d" % info["edges_used_once"]) if info["open_surface"] else "",
            ("  inv %d" % info["inverted_winding"]) if info["inverted_winding"] else "",
            ("  plan %.3f" % info["plan_iou"]) if "plan_iou" in info else ""))
    with open(os.path.join(args.out, "report.json"), "w", encoding="utf-8") as handle:
        json.dump({"models": report}, handle, indent=1)
    if front_views and not args.no_sheets:
        contact_sheet(front_views, args.size).save(os.path.join(args.out, "sheet_all.png"))
    print("%d models, report in %s" % (len(report), os.path.join(args.out, "report.json")))


if __name__ == "__main__":
    sys.exit(main())
