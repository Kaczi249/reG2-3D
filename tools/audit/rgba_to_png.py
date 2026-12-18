"""Turns the 3D pass' RGBA dump into a PNG, over a flat background, so a headless frame can be looked at.

    python3 tools/audit/rgba_to_png.py frame.rgba out.png [r g b]
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import struct
import sys

from PIL import Image

src, dst = sys.argv[1], sys.argv[2]
bg = tuple(int(v) for v in sys.argv[3:6]) if len(sys.argv) >= 6 else (22, 24, 30)
with open(src, "rb") as handle:
    if handle.read(4) != b"RGBA":
        raise SystemExit("not an RGBA dump")
    width, height = struct.unpack("<II", handle.read(8))
    image = Image.frombytes("RGBA", (width, height), handle.read())
base = Image.new("RGBA", image.size, (*bg, 255))
Image.alpha_composite(base, image).convert("RGB").save(dst)
print(f"{dst}: {width}x{height}")
