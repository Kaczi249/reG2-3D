#!/usr/bin/env python3
# Builds pad_xbox.png, pad_playstation.png and pad_nintendo.png (the GAMEPAD LAYOUT page's pictures,
# port/src/pad_layout.cpp) from the CC0 drawings next to this file (see CREDITS-pads.md):
# the SVGs rendered with rsvg-convert, trimmed to their drawing and scaled to 800 wide.
# Needs rsvg-convert (librsvg) and Pillow, at the time the pictures are rebuilt only:
#     python3 port/resources/pad_pics.py
import os
import subprocess
import sys
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
WIDTH = 800


def render(name):
    svg = os.path.join(HERE, name + ".svg")
    png = subprocess.run(["rsvg-convert", "-w", str(WIDTH * 2), "-f", "png", svg], capture_output=True, check=True).stdout
    import io
    im = Image.open(io.BytesIO(png)).convert("RGBA")
    trimmed = im.crop(im.getchannel("A").getbbox())
    height = round(trimmed.height * WIDTH / trimmed.width)
    out = trimmed.resize((WIDTH, height), Image.LANCZOS)
    out.save(os.path.join(HERE, name + ".png"), optimize=True)
    print("%s.png %dx%d" % (name, WIDTH, height))


def main():
    for name in ("pad_xbox", "pad_playstation", "pad_nintendo"):
        render(name)


if __name__ == "__main__":
    sys.exit(main())
