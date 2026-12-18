"""Builds the shipped sprite atlas set from the game's own dump (REG2_3D_DUMPATLAS).

Input: the folder the in-game extractor wrote (`atlas_<type>.rgba` + `.json`). It carries the colours the renderer
itself samples, the palette/remap of every variant and each sprite's size, which is what makes a texture match the
sprite the model replaces.

Output, in the addons folder the game and the model tools read:

    <run>.png / <run>_2.png ...   packed pages at the requested scale
    <run>.rgba                    the same pages in the "RGBA" form the 3D passes upload
    <run>.json                    {"run","scale","pages","sprites":[{"index","state","pose","palette","remap",...}]}

`run` is the sprite type, split where the frames mean different things: a pedestrian standing and a pedestrian lying
dead are two runs (`ped_stand`, `ped_lie`), a car body and a car with its doors open are two runs (`car_body`,
`car_door`), and the damage masks get a page of their own (`car_damage`). `state` is the frame's position in its own
block of eight, which is the animation frame the game plays.

The two sheets the 3D pass loads by name — `ped` and `car` — are written from the base palette only and at scale 1:
a texture past the driver's size limit would simply fail to load. Every variant (clothes, paint, doors, damage) goes
into the per-run pages instead, which is what the model tools read.

    python3 tools/build_atlases.py --dump "D:/Games/GTA 2/dumped/atlas" --out "D:/Games/GTA 2/build-3d-win/addons/atlases"
"""
import argparse
import hashlib
import json
import os
import struct

from PIL import Image

MAX_WIDTH = 1024
MAX_PAGE_HEIGHT = 4096
RUNTIME_SHEETS = ("ped", "car")
# The palette and remap a model samples on the runtime sheet: the base sprite, not a variant of it.
BASE_PALETTE = 2
BASE_REMAP = 0


def read_page(path):
    with open(path, "rb") as handle:
        magic = handle.read(4)
        if magic != b"RGBA":
            raise ValueError(f"{path}: not an RGBA page")
        width, height = struct.unpack("<II", handle.read(8))
        return Image.frombytes("RGBA", (width, height), handle.read(width * height * 4))


def parse_name(name):
    """`ped_003_p3118_r2` -> (type, index, palette, remap). The damage page names its entries by index only."""
    parts = name.split("_")
    if len(parts) >= 4:
        try:
            return "_".join(parts[:-3]), int(parts[-3]), int(parts[-2][1:]), int(parts[-1][1:])
        except ValueError:
            pass
    if len(parts) >= 2:
        try:
            return "_".join(parts[:-1]), int(parts[-1]), 0, 0
        except ValueError:
            return None
    return None


def pose_of(sprite_type, width, height):
    """A body on its feet is taller than it is wide, one lying down is wider than it is tall, and a car with a door
    open is wider than the car body it came from. That is what keeps a dead pedestrian out of the standing art."""
    if sprite_type == "ped":
        return "stand" if height >= width else "lie"
    if sprite_type == "car":
        return "door" if width > height * 1.15 else "body"
    return "body"


def collect(dump):
    runs = {}
    for name in sorted(os.listdir(dump)):
        if not name.startswith("atlas_") or not name.endswith(".json"):
            continue
        manifest_path = os.path.join(dump, name)
        page_path = manifest_path[:-5] + ".rgba"
        if not os.path.exists(page_path):
            continue
        with open(manifest_path, "r", encoding="utf-8") as handle:
            manifest = json.load(handle)
        page = read_page(page_path)
        for entry in manifest.get("sprites", []):
            parsed = parse_name(entry["name"])
            if not parsed:
                continue
            sprite_type, index, palette, remap = parsed
            pose = pose_of(sprite_type, entry["w"], entry["h"])
            run = f"{sprite_type}_{pose}" if sprite_type in ("ped", "car") else sprite_type
            art = page.crop((entry["x"], entry["y"], entry["x"] + entry["w"], entry["y"] + entry["h"]))
            runs.setdefault(run, []).append(
                {"index": index, "state": index % 8, "pose": pose, "palette": palette, "remap": remap, "art": art}
            )
    for entries in runs.values():
        entries.sort(key=lambda item: (item["index"], item["remap"], item["palette"]))
    return runs


def dedupe(entries):
    """The same picture repeats under several palettes: keep one copy of each and point every entry at it."""
    unique, first_seen = [], {}
    for entry in entries:
        digest = hashlib.sha1(entry["art"].tobytes()).hexdigest()
        entry["copy"] = first_seen.get(digest, entry)
        if digest not in first_seen:
            first_seen[digest] = entry
            unique.append(entry)
    return unique


def pack(entries, scale):
    """Packs into pages of at most MAX_PAGE_HEIGHT, then scales: the art is what gives a model its detail."""
    pages, current, pen_x, pen_y, row_height = [], [], 1, 1, 0
    for entry in entries:
        width_px, height_px = entry["art"].width * scale, entry["art"].height * scale
        if pen_x + width_px + 1 > MAX_WIDTH:
            pen_x, pen_y, row_height = 1, pen_y + row_height + 1, 0
        if pen_y + height_px + 1 > MAX_PAGE_HEIGHT and current:
            pages.append(current)
            current, pen_x, pen_y, row_height = [], 1, 1, 0
        entry["page"], entry["x"], entry["y"] = len(pages), pen_x, pen_y
        entry["w"], entry["h"] = width_px, height_px
        current.append(entry)
        pen_x += width_px + 1
        row_height = max(row_height, height_px)
    if current:
        pages.append(current)
    images = []
    for items in pages:
        height = max(item["y"] + item["h"] for item in items) + 1
        image = Image.new("RGBA", (MAX_WIDTH, height), (0, 0, 0, 0))
        for item in items:
            art = item["art"]
            if scale != 1:
                # Lanczos keeps the drawn shapes readable; nearest only shows a surface bigger pixels.
                art = art.resize((item["w"], item["h"]), Image.LANCZOS)
            image.paste(art, (item["x"], item["y"]))
        images.append(image)
    return images


def write_run(out, run, entries, scale, sheet=None, write_rgba=True):
    unique = dedupe(entries)
    images = pack(unique, scale)
    sheet = sheet or run
    for number, image in enumerate(images):
        name = f"{sheet}.png" if number == 0 else f"{sheet}_{number + 1}.png"
        image.save(os.path.join(out, name))
        if write_rgba:
            with open(os.path.join(out, name[:-4] + ".rgba"), "wb") as handle:
                handle.write(b"RGBA")
                handle.write(struct.pack("<II", image.width, image.height))
                handle.write(image.tobytes())
    manifest = {
        "run": run,
        "sheet": f"{sheet}.png",
        "scale": scale,
        "pages": len(images),
        "first": min(entry["index"] for entry in entries) if entries else 0,
        "sprites": [
            {
                "index": entry["index"],
                "state": entry["state"],
                "pose": entry["pose"],
                "palette": entry["palette"],
                "remap": entry["remap"],
                "page": entry["copy"]["page"],
                "x": entry["copy"]["x"],
                "y": entry["copy"]["y"],
                "w": entry["copy"]["w"],
                "h": entry["copy"]["h"],
            }
            for entry in entries
        ],
    }
    with open(os.path.join(out, f"{run}.json"), "w", encoding="utf-8") as handle:
        json.dump(manifest, handle, indent=1)
    sizes = ", ".join(f"{image.width}x{image.height}" for image in images)
    print(f"{run}: {len(entries)} sprites ({len(unique)} pictures), {len(images)} page(s) [{sizes}], scale {scale}")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--dump", required=True, help="folder written by REG2_3D_DUMPATLAS")
    parser.add_argument("--out", required=True, help="addons/atlases folder to write")
    parser.add_argument("--scale", type=int, default=2, help="upscale of the authoring pages (default 2)")
    parser.add_argument("--other-scale", type=int, default=1, help="upscale of the pages no model samples directly")
    args = parser.parse_args()
    os.makedirs(args.out, exist_ok=True)
    runs = collect(args.dump)

    for run, entries in sorted(runs.items()):
        # The art a model is built from is upscaled; the rest of the game's pictures are reference only and stay at
        # their own size, and only the two sheets the 3D pass loads by name need the upload form as well.
        detailed = run.startswith("ped") or run.startswith("car") or run == "damage"
        write_run(args.out, run, entries, args.scale if detailed else args.other_scale, write_rgba=False)

    for sheet in RUNTIME_SHEETS:
        entries = []
        for run, items in runs.items():
            if run.startswith(f"{sheet}_"):
                entries += [item for item in items if item["palette"] == BASE_PALETTE and item["remap"] == BASE_REMAP]
        if entries:
            write_run(args.out, sheet, entries, 1, sheet=sheet)


if __name__ == "__main__":
    main()
