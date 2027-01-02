"""The application's icon: the badge of the original game's icon (Icon_1.ico, 32x32) traced as lines on its own pixel
grid, with 3D under it in the game's own large message font (assets/fonts/bil_f6.ttf), so it is sharp at every size.

Run by hand after a change (needs rsvg-convert, Pillow and fontTools); the outputs are committed:
    python3 port/resources/make_icon.py      reg2.ico (the exe), reg2_*.png (the window, the Linux, macOS and
                                             web packages), docs/images/icon_3d*.svg
    python3 port/android/icons.py            the Android app's icons, from those SVGs
"""
import io
import os
import subprocess

from fontTools.pens.boundsPen import BoundsPen
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
IMAGES = os.path.join(HERE, "..", "..", "docs", "images")

GTA = ("M8 7V5.6Q8 4 6.4 4H5.6Q4 4 4 5.6V13.4Q4 15 5.6 15H6.4Q8 15 8 13.4V10H6",
       "M10 4H14.2M12 4V16",
       "M16 7V5.6Q16 4 17.6 4H18.4Q20 4 20 5.6V16M20 9.6H17.6Q16 9.6 16 11.2V13.4Q16 15 17.6 15H20")
TWO = ("M23 7V5.6Q23 4 24.6 4H25.4Q27 4 27 5.6V7.2Q27 8.4 26 9.1L24 10.5Q23 11.2 23 12.4V15H28",)
THREE_D = (4.9, 19.7, 21.0, 8.9)  # left, top, width and height of its box
DEPTH = 1.3  # how far the 3D goes back, down and to the right

# 16 pixels are too few for the lines: drawn by hand. # black, w white, r red, d dark red.
TINY = """
.##############.
################
#www#wwwwww##rr#
#w####w#w#w#r#r#
#w####w###w###r#
#w####w##ww###r#
#w#w##w#w#w##r##
#w#w##w#w#w#r###
#www##w#www#rrr#
.##############.
...www#www#.....
...##w#w##w#....
...#ww#w##wd....
...##w#w##wd....
...wwwdwwwd#....
....dddddd#.....
"""


def lettering(text, box):
    """The text as outlines of the game's font, fitted into the box."""
    font = TTFont(os.path.join(HERE, "..", "..", "assets", "fonts", "bil_f6.ttf"))
    glyphs, names, widths = font.getGlyphSet(), font.getBestCmap(), font["hmtx"]

    def draw(pen, scale):
        x = 0
        for c in text:
            glyphs[names[ord(c)]].draw(TransformPen(pen, (scale[0], 0, 0, -scale[1], scale[2] + x * scale[0], scale[3])))
            x += widths[names[ord(c)]][0]
    bounds = BoundsPen(glyphs)
    draw(bounds, (1, 1, 0, 0))
    x0, y0, x1, y1 = bounds.bounds
    sx, sy = box[2] / (x1 - x0), box[3] / (y1 - y0)
    out = SVGPathPen(glyphs, lambda v: "%.3f" % v)
    draw(out, (sx, sy, box[0] - x0 * sx, box[1] - y0 * sy))
    return out.getCommands()


def letters(path, colour, edge=0.0, at=0.0):
    return '<path d="%s" fill="%s" stroke="%s" stroke-width="%g" stroke-linejoin="round" transform="translate(%g %g)"/>' % (
        path, colour, colour, edge, at, at)


def lines(paths, colour, width):
    return '<g fill="none" stroke="%s" stroke-width="%g">%s</g>' % (
        colour, width, "".join('<path d="%s"/>' % p for p in paths))


def svg(small=False, mono=False):
    """`small`: for 24 pixels, without the silver rim. `mono`: one colour, the black parts left out."""
    rim, black, white, red, side = "url(#rim)", "#000", "#fff", "#f00", "#b00000"
    out = ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 32 32">',
           "<!-- made by port/resources/make_icon.py -->",
           '<linearGradient id="rim" gradientUnits="userSpaceOnUse" x1="0" y1="0" x2="0" y2="32">'
           '<stop offset="0" stop-color="#f4f4f4"/><stop offset="1" stop-color="#8c8c8c"/></linearGradient>']
    three_d = lettering("3D", THREE_D)
    steps = [DEPTH * i / 39 for i in range(40)]
    if mono:
        out += ['<rect x=".9" y=".9" width="30.2" height="17.2" rx="4" fill="none" stroke="#fff" stroke-width=".8"/>',
                lines(GTA + TWO, white, 2), letters(three_d, white)]
    else:
        if not small:
            out.append('<rect x="0" y="0" width="32" height="19" rx="4.8" fill="%s"/>' % rim)
            out += [letters(three_d, rim, 3.2, d) for d in steps]
        out.append('<rect x="%s" width="%s" y="%s" height="%s" rx="4" fill="%s"/>' % (
            ("0", "32", "0", "19", black) if small else (".9", "30.2", ".9", "17.2", black)))
        out += [letters(three_d, black, 1.7, d) for d in steps]
        out.append('<rect x="19" y="22" width="5" height="5"/>')  # the eye of the D
        out += [letters(three_d, side, 0, d) for d in reversed(steps)]
        out += [letters(three_d, white), lines(GTA, white, 2), lines(TWO, red, 2)]
    return "\n".join(out + ["</svg>", ""])


def render(text, size):
    png = subprocess.run(["rsvg-convert", "-w", str(size), "-h", str(size)], input=text.encode(), capture_output=True, check=True)
    return Image.open(io.BytesIO(png.stdout)).convert("RGBA")


def tiny():
    colours = {"#": (0, 0, 0, 255), "w": (255, 255, 255, 255), "r": (255, 0, 0, 255), "d": (176, 0, 0, 255), ".": (0, 0, 0, 0)}
    out = Image.new("RGBA", (16, 16))
    out.putdata([colours[c] for c in TINY.replace("\n", "")])
    return out


def main():
    for name, text in (("icon_3d", svg()), ("icon_3d_mono", svg(mono=True))):
        with open(os.path.join(IMAGES, name + ".svg"), "w", encoding="utf-8") as file:
            file.write(text)
    sizes = [16, 24, 32, 48, 64, 128, 256]
    pictures = [tiny() if size == 16 else render(svg(small=size < 32), size) for size in sizes]
    pictures[-1].save(os.path.join(HERE, "reg2.ico"), sizes=[(s, s) for s in sizes], append_images=pictures[:-1])
    for size in (256, 512, 1024):
        render(svg(), size).save(os.path.join(HERE, "reg2_%d.png" % size), optimize=True)


if __name__ == "__main__":
    main()
