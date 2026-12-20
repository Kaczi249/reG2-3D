"""Writes the raw .rgba copy of a sprite atlas that the 3D passes upload directly.

The port has no PNG decoder on purpose: the game never needed one, and the sheets are produced right here in the
pipeline. Format: b"RGBA", uint32 width, uint32 height, then the rows top first, each pixel R,G,B,A.

    python3 tools/atlas/atlas_to_rgba.py "$GTA2_DIR/addons/atlases/car.png" [...]
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import struct
import sys

from PIL import Image


def convert(png_path: str) -> str:
    out_path = png_path.rsplit(".", 1)[0] + ".rgba"
    image = Image.open(png_path).convert("RGBA")
    with open(out_path, "wb") as handle:
        handle.write(b"RGBA")
        handle.write(struct.pack("<II", *image.size))
        handle.write(image.tobytes())
    print(f"{out_path}: {image.size[0]}x{image.size[1]}, {len(image.tobytes()) // 1024} kB")
    return out_path


if __name__ == "__main__":
    for path in sys.argv[1:]:
        convert(path)
