"""Contact sheet of the weapon models: every `assets/models/weapons/wpn_<n>.glb` from the side, the top and a
three-quarter view, beside the sprite the shape was measured from (when the atlas dump is given).

    python3 tools/models/weapon_sheet.py --out /tmp/weapons.png
    python3 tools/models/weapon_sheet.py --atlas /tmp/gta2-atlas --out /tmp/weapons.png   # + the HUD icons
    python3 tools/models/weapon_sheet.py --weapons 0,10 --size 360 --out /tmp/two.png

The atlas folder is the one `REG2_3D_DUMPATLAS=<folder>` writes (`atlas_user.rgba`/`atlas_user.json`, sprite
`user_<85+n>_p2_r0` is the HUD icon of weapon_type n). Without it the sheet still renders the models — the icons are
only the reference to compare against. The renderer is `tools/models/modelsheet.py`'s software rasteriser; a
weapon .glb's POSITION is in the ped's rest-pose game space (x lateral, y down the barrel, z up/down) and is turned
into the sheet's frame here (the same turn modelsheet's car views use).
"""
import argparse
import json
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import modelsheet as ms

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
WEAPONS = os.path.join(ROOT, "assets", "models", "weapons")
# weapon_type n is drawn from user_<85+n>_p2_r0 for 0..9 and user_095 for 10 (0..10 -> 85..95)
FIRST_ICON = 85
BACKGROUND = (25, 25, 30)


class Atlas:
    def __init__(self, folder):
        self.folder = folder
        raw = open(os.path.join(folder, "atlas_user.rgba"), "rb").read()
        width, height = struct.unpack("<II", raw[4:12])
        self.page = Image.frombytes("RGBA", (width, height), raw[12:])
        manifest = json.load(open(os.path.join(folder, "atlas_user.json")))
        self.sprites = {s["name"]: s for s in manifest["sprites"]}
        self.code = None

    def icon(self, weapon):
        sprite = self.sprites["user_%03d_p2_r0" % (FIRST_ICON + weapon)]
        return self._crop(self.page, sprite)

    @staticmethod
    def _crop(page, sprite):
        box = (sprite["x"], sprite["y"], sprite["x"] + sprite["w"], sprite["y"] + sprite["h"])
        return page.crop(box)

    def code_frame(self, index):
        """One code_obj1 pickup sprite (the art the game draws for a lying pickup): the page is loaded on the first
        call, as only the pickup sheet needs it."""
        if self.code is None:
            raw = open(os.path.join(self.folder, "atlas_code_obj1.rgba"), "rb").read()
            width, height = struct.unpack("<II", raw[4:12])
            page = Image.frombytes("RGBA", (width, height), raw[12:])
            manifest = json.load(open(os.path.join(self.folder, "atlas_code_obj1.json")))
            self.code = (page, {s["name"]: s for s in manifest["sprites"]})
        return self._crop(self.code[0], self.code[1]["code_obj1_%03d_p2_r0" % index])


def model_triangles(path):
    """A weapon .glb in the sheet's frame, its physically dark base colours lifted with a gamma (c ** 0.55, which
    keeps the ratios between wpn_dark, wpn_grip and wpn_hose — the old clamp at 0.24 * 3.0 turned all three into
    the same grey and hid contrast errors like dark ports on a dark compensator), plus the model's own vertex
    normals so smooth tubes show their shading."""
    model = ms.load_model(path)
    tri = model["triangles"].copy()
    # game space (x lateral, y barrel, z up/down) -> the sheet's z-up frame (x, z, y) with the barrel along +x
    placed = np.stack([tri[..., 1], -tri[..., 2], tri[..., 0]], axis=-1)
    colours = [tuple(min(1.0, max(0.0, c) ** 0.55) for c in colour) for _, colour in model["materials"]]
    vnormals = None
    if model.get("normals") is not None:
        vnormals = np.stack([model["normals"][..., 1], -model["normals"][..., 2], model["normals"][..., 0]],
                            axis=-1)
    return placed, colours, vnormals


def render(path, yaw=0.0, pitch=0.0, size=360):
    placed, colours, vnormals = model_triangles(path)
    image, _scale, _extent = ms.render_view(placed, colours, yaw, pitch, size, vertex_normals=vnormals)
    picture = Image.fromarray(np.clip(image * 255.0, 0, 255).astype(np.uint8), "RGB")
    # trim the empty background so every weapon comes out at the same drawn width
    pixels = np.asarray(picture).astype(int)
    mask = np.abs(pixels - np.array(BACKGROUND)).sum(axis=2) > 20
    ys, xs = np.nonzero(mask)
    if len(xs):
        picture = picture.crop((int(xs.min()), int(ys.min()), int(xs.max()) + 1, int(ys.max()) + 1))
    return picture


def fit(image, width):
    return image.resize((width, max(1, int(round(image.height * width / image.width)))), Image.NEAREST)


# The pickup objects and the first of their eight code_obj1 frames (tools/atlas/weapon_atlas.py PICKUP_OBJECTS: the
# engine's definition index -> mBaseSpriteIdx: 200..210 the hand weapons, 215..218 the car weapons, 228..240 the
# powerups). The models are assets/models/objects/obj_<object>.glb, authored in cells by build_weapon.py and
# build_pickup.py, so every one of them is drawn here at the same pixels-per-cell scale.
PICKUP_OBJECTS = {200 + i: 18 + 8 * i for i in range(11)}
PICKUP_OBJECTS.update({215 + i: 110 + 8 * i for i in range(4)})
PICKUP_OBJECTS.update({228 + i: 151 + 8 * i for i in range(13)})


def pickup_sheet(args, atlas):
    """One row of the game's eight code_obj1 frames over a row of the 3D model turned through the same eight
    angles, all at one pixels-per-cell scale so the grenade is small and the rocket launcher long, as they are in
    the street. Without --atlas the sprite rows are left out."""
    cell = args.cellpx
    size = int(round(0.85 * cell))
    floor = Image.new("RGB", (size * 8, len(PICKUP_OBJECTS) * (2 * size + 18)), BACKGROUND)
    for row, object_idx in enumerate(PICKUP_OBJECTS):
        frame = Image.new("RGB", (size * 8, 2 * size + 18), BACKGROUND)
        d = ImageDraw.Draw(frame)
        if atlas is not None:
            base = PICKUP_OBJECTS[object_idx]
            for k in range(8):
                sprite = atlas.code_frame(base + k)
                w = max(1, int(round(sprite.width * cell / 64.0)))
                h = max(1, int(round(sprite.height * cell / 64.0)))
                picture = sprite.resize((w, h), Image.NEAREST)
                plate = Image.new("RGB", (size, size), (48, 48, 56))
                plate.paste(picture, ((size - w) // 2, (size - h) // 2), picture)
                frame.paste(plate, (k * size, 0))
        path = os.path.join(args.models, "obj_%d.glb" % object_idx)
        if os.path.exists(path):
            model = ms.load_model(path)
            colours = [tuple(min(1.0, max(0.0, c) ** 0.55) for c in colour) for _, colour in model["materials"]]
            for k in range(8):
                image, _scale, _extent = ms.render_view(model["triangles"], colours, 45.0 * k, 12.0, size, scale=cell,
                                                        vertex_normals=model.get("normals"))
                frame.paste(Image.fromarray(np.clip(image * 255.0, 0, 255).astype(np.uint8), "RGB"), (k * size, size))
        else:
            d.text((4, size + 4), "missing obj_%d.glb" % object_idx, fill=(255, 80, 80))
        d.text((4, 2 * size + 3), "obj_%d  code_obj1 %d..%d%s" % (object_idx, PICKUP_OBJECTS[object_idx],
                                                                  PICKUP_OBJECTS[object_idx] + 7,
                                                                  "" if atlas is not None else "  (no sprite row)"),
               fill=(255, 235, 60))
        floor.paste(frame, (0, row * (2 * size + 18)))
    floor.save(args.out)
    print(args.out, floor.size)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", default="/tmp/weapons.png")
    parser.add_argument("--atlas", help="folder written by REG2_3D_DUMPATLAS (adds the HUD icon beside each model)")
    parser.add_argument("--weapons", default=",".join(str(i) for i in range(11)))
    parser.add_argument("--models", default=WEAPONS, help="folder with wpn_<n>.glb")
    parser.add_argument("--width", type=int, default=300, help="drawn width of the icon and of the side view")
    parser.add_argument("--size", type=int, default=360, help="rasteriser frame")
    parser.add_argument("--views", default="side,top,three", help="side,top,three (comma separated)")
    parser.add_argument("--pickups", action="store_true",
                        help="the pickup sheet (obj_200..240 turned through the eight sprite angles) instead of the "
                             "hand weapons")
    parser.add_argument("--objects", default=os.path.join(ROOT, "assets", "models", "objects"),
                        help="folder with obj_<n>.glb for --pickups")
    parser.add_argument("--cellpx", type=int, default=120, help="--pickups: pixels per cell (one scale for all)")
    args = parser.parse_args()

    atlas = Atlas(args.atlas) if args.atlas else None
    if args.pickups:
        args.models = args.objects
        pickup_sheet(args, atlas)
        return
    views = [v for v in args.views.split(",") if v]
    yaws = {"side": (0.0, 0.0), "top": (0.0, 90.0), "three": (34.0, 16.0), "front": (90.0, 0.0)}
    rows = []
    for weapon in [int(v) for v in args.weapons.split(",")]:
        path = os.path.join(args.models, "wpn_%d.glb" % weapon)
        cells = []
        if atlas is not None:
            icon = atlas.icon(weapon)
            plate = Image.new("RGB", icon.size, (70, 70, 82))
            opaque = np.asarray(icon)[..., 3] > 0
            plate.paste(Image.fromarray(np.asarray(icon)[..., :3]), (0, 0), Image.fromarray((opaque * 255).astype(np.uint8)))
            cells.append(("icon", fit(plate, args.width)))
        for view in views:
            yaw, pitch = yaws[view]
            cells.append((view, fit(render(path, yaw, pitch, args.size), args.width)))
        height = max(c.height for _, c in cells)
        row = Image.new("RGB", (sum(c.width for _, c in cells) + 8 * (len(cells) + 1), height + 22), BACKGROUND)
        draw = ImageDraw.Draw(row)
        x = 8
        for name, cell in cells:
            row.paste(cell, (x, 18 + (height - cell.height) // 2))
            draw.text((x, 3), "%s" % name, fill=(150, 150, 160))
            x += cell.width + 8
        draw.text((8, height + 6), "wpn_%d" % weapon, fill=(255, 235, 60))
        rows.append(row)
    width = max(r.width for r in rows)
    sheet = Image.new("RGB", (width, sum(r.height for r in rows)), BACKGROUND)
    y = 0
    for row in rows:
        sheet.paste(row, (0, y))
        y += row.height
    sheet.save(args.out)
    print(args.out, sheet.size)


if __name__ == "__main__":
    main()
