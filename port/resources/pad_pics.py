#!/usr/bin/env python3
# Builds the GAMEPAD LAYOUT page's pad pictures (pad_xbox.png, pad_playstation.png, pad_nintendo.png): one flat
# controller-layout diagram of the Xbox pad (thin light outline, plain circles for the sticks and buttons, a plus
# d-pad, the shoulder capsules), and only the button markings change per pad style — the face button letters or
# PlayStation symbols, the shoulder names and the Back / Start icons. The geometry lives in the 100 x 87 design box
# port/src/pad_layout.cpp draws its labels in (its anchors are the same numbers). Needs rsvg-convert (librsvg), at the
# time the pictures are rebuilt only:
#     python3 port/resources/pad_pics.py
import io
import os
import subprocess
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
WIDTH = 1000
BOX_W = 100.0
BOX_H = 87.0

# Diagram palette: a light stroke on a transparent background (the page behind the picture is the dark pause menu),
# a faint body tint and dark wells for the controls.
STROKE = "#DCE3EC"
BODY_FILL = "rgba(255,255,255,0.075)"
WELL = "rgba(0,0,0,0.28)"
SW = 0.8


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


class Svg:
    def __init__(self):
        self.body = []

    def add(self, s):
        self.body.append(s)

    def path(self, d, fill="none", stroke=STROKE, sw=SW):
        s = '<path d="%s" fill="%s"' % (d, fill)
        if stroke and sw:
            s += ' stroke="%s" stroke-width="%s" stroke-linejoin="round" stroke-linecap="round"' % (stroke, sw)
        self.add(s + "/>")

    def circle(self, cx, cy, r, fill="none", stroke=STROKE, sw=SW):
        self.add('<circle cx="%.2f" cy="%.2f" r="%.2f" fill="%s" stroke="%s" stroke-width="%s"/>'
                 % (cx, cy, r, fill, stroke, sw))

    def rect(self, x, y, w, h, r, fill="none", stroke=STROKE, sw=SW):
        self.add('<rect x="%.2f" y="%.2f" width="%.2f" height="%.2f" rx="%.2f" ry="%.2f" fill="%s" stroke="%s" '
                 'stroke-width="%s"/>' % (x, y, w, h, r, r, fill, stroke, sw))

    def line(self, x0, y0, x1, y1, sw=SW):
        self.add('<path d="M %.2f,%.2f L %.2f,%.2f" stroke="%s" stroke-width="%s" stroke-linecap="round"/>'
                 % (x0, y0, x1, y1, STROKE, sw))

    def text(self, x, y, text, size, fill=STROKE, weight=800):
        self.add('<text x="%.2f" y="%.2f" font-family="Noto Sans" font-weight="%d" font-size="%s" fill="%s" '
                 'text-anchor="middle" dominant-baseline="central">%s</text>' % (x, y, weight, size, fill, esc(text)))

    def render(self):
        return ('<?xml version="1.0" encoding="UTF-8"?>\n'
                '<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %1.0f %2.0f">\n%s\n</svg>\n'
                % (WIDTH, round(WIDTH * BOX_H / BOX_W), BOX_W, BOX_H, "\n".join(self.body)))


# The one body outline (the 100 x 87 design box, x right, y down): the Xbox pad's flat top with rounded shoulders,
# two grips down to the box's bottom and a shallow centre edge between them.
BODY = (
    "M 50,20.7 C 45.4,20.7 33.8,20.7 28.7,20.7 C 21.2,20.7 14.4,24.7 11.8,31.2 "
    "C 9.1,37.7 0,62.1 0,72.8 C 0,83.6 3.1,86.9 10.5,86.9 C 17.9,86.9 23.3,67.5 33.8,67.5 "
    "C 44.2,67.5 50,67.5 50,67.5 C 50,67.5 55.8,67.5 66.2,67.5 C 76.7,67.5 82.1,86.9 89.5,86.9 "
    "C 96.9,86.9 100,83.6 100,72.8 C 100,62.1 90.9,37.7 88.2,31.2 C 85.6,24.7 78.8,20.7 71.3,20.7 "
    "C 66.2,20.7 54.6,20.7 50,20.7 Z")

# The control positions — the same numbers port/src/pad_layout.cpp's anchors carry.
LSTICK = (25.2, 36.4)
RSTICK = (63.4, 54.5)
STICK_BASE, STICK_CAP = 8.6, 6.4
DPAD = (37.5, 54.5)
DPAD_REACH = 6.5
FACE = (75.1, 36.4)
FACE_OFF, FACE_R = 4.7, 3.25
BACK = (41.8, 36.9)
START = (58.9, 36.9)
GUIDE = (50.0, 27.0)
# LT, LB, RB, RT boxes (x, y, w, h, corner radius)
SHOULDERS = {"LT": (27.6, 0.2, 6.9, 9.8, 3.3), "LB": (24.5, 13.3, 10.2, 3.2, 1.6),
             "RB": (65.3, 13.3, 10.2, 3.2, 1.6), "RT": (65.5, 0.2, 6.9, 9.8, 3.3)}

# The button markings per pad style: face buttons (bottom, right, top, left), the shoulder names, Back / Start icons.
MARKINGS = {
    "xbox": {
        "face_order": ["A", "B", "Y", "X"],
        "face_style": "letters",
        "face_colour": {"A": "#5BCB77", "B": "#F0625D", "X": "#4C8DEB", "Y": "#F1C74A"},
        "shoulders": ["LT", "LB", "RB", "RT"],
        "back": "cards", "start": "lines",
    },
    "playstation": {
        "face_order": ["cross", "circle", "triangle", "square"],
        "face_style": "shapes",
        "face_colour": {"cross": "#6FB3FF", "circle": "#F0625D", "triangle": "#5BCB77", "square": "#F08BD0"},
        "shoulders": ["L2", "L1", "R1", "R2"],
        "back": "create", "start": "lines",
        "swap_left": True,  # the d-pad takes the upper-left place, the left stick the lower-left one
    },
    "nintendo": {
        "face_order": ["B", "A", "X", "Y"],  # Switch: A right, B bottom, X top, Y left
        "face_style": "letters",
        "face_colour": {"A": STROKE, "B": STROKE, "X": STROKE, "Y": STROKE},
        "shoulders": ["ZL", "L", "R", "ZR"],
        "back": "minus", "start": "plus",
    },
}


def draw_stick(s, cx, cy):
    s.circle(cx, cy, STICK_BASE, WELL)
    s.circle(cx, cy, STICK_CAP, WELL)


def draw_dpad(s, cx, cy, reach, arm=1.9):
    gap = 0.7
    s.rect(cx - arm, cy - reach, arm * 2, reach - gap, arm, WELL)
    s.rect(cx - arm, cy + gap, arm * 2, reach - gap, arm, WELL)
    s.rect(cx - reach, cy - arm, reach - gap, arm * 2, arm, WELL)
    s.rect(cx + gap, cy - arm, reach - gap, arm * 2, arm, WELL)


def draw_ps_shape(s, kind, cx, cy, r, col):
    if kind == "cross":
        s.path("M %.2f,%.2f L %.2f,%.2f M %.2f,%.2f L %.2f,%.2f" % (cx - r, cy - r, cx + r, cy + r, cx + r, cy - r, cx - r, cy + r),
               stroke=col, sw=1.15)
    elif kind == "circle":
        s.circle(cx, cy, r * 1.02, "none", col, 1.15)
    elif kind == "triangle":
        s.path("M %.2f,%.2f L %.2f,%.2f L %.2f,%.2f Z" % (cx, cy - r * 1.22, cx + r * 1.18, cy + r * 0.95, cx - r * 1.18, cy + r * 0.95),
               stroke=col, sw=1.15)
    else:
        s.rect(cx - r, cy - r, r * 2, r * 2, 0.25, "none", col, 1.15)


def draw_shoulder(s, name, label):
    x, y, w, h, r = SHOULDERS[name]
    s.rect(x, y, w, h, r, WELL)
    # the name sits above the anchor dot the page draws on the button (the pills' upper half, the capsules' middle)
    if h > w:
        s.text(x + w * 0.5, y + h * 0.34, label, 2.6)
    else:
        s.text(x + w * 0.5, y + h * 0.40 + 0.1, label, 1.95)


def draw_back_start(s, cx, cy, icon):
    s.circle(cx, cy, 2.1, WELL)
    if icon == "cards":
        s.rect(cx - 1.05, cy - 0.85, 1.25, 1.25, 0.25, "none", STROKE, SW * 0.7)
        s.rect(cx - 0.2, cy - 0.4, 1.25, 1.25, 0.25, "none", STROKE, SW * 0.7)
    elif icon == "create":
        for k in (-0.7, 0.7):
            s.line(cx - 0.95, cy + k, cx - 0.35, cy + k, SW * 0.75)
    elif icon == "lines" or icon == "options":
        for k in (-0.75, 0.0, 0.75):
            s.line(cx - 1.0, cy + k, cx + 1.0, cy + k, SW * 0.75)
    elif icon == "minus":
        s.line(cx - 0.95, cy, cx + 0.95, cy, SW * 0.85)
    elif icon == "plus":
        s.line(cx - 0.95, cy, cx + 0.95, cy, SW * 0.85)
        s.line(cx, cy - 0.95, cx, cy + 0.95, SW * 0.85)


def draw_pad(style):
    m = MARKINGS[style]
    s = Svg()

    # shoulder buttons: the two pills above the body (LT/RT) and the capsules on its top edge (LB/RB)
    for name, label in zip(("LT", "LB", "RB", "RT"), m["shoulders"]):
        draw_shoulder(s, name, label)

    # body: faint tint and the outline
    s.path(BODY, BODY_FILL)
    s.path(BODY)

    # guide button
    s.circle(GUIDE[0], GUIDE[1], 2.9, WELL)
    s.circle(GUIDE[0], GUIDE[1], 1.15, "none", STROKE, SW * 0.8)

    # Back / Start
    draw_back_start(s, BACK[0], BACK[1], m["back"])
    draw_back_start(s, START[0], START[1], m["start"])

    # sticks and d-pad (PlayStation: the d-pad sits where the Xbox's left stick is and the left stick where its
    # d-pad is; the right side is the same in every style)
    left_stick, dpad = (DPAD, LSTICK) if m.get("swap_left") else (LSTICK, DPAD)
    draw_stick(s, left_stick[0], left_stick[1])
    draw_stick(s, RSTICK[0], RSTICK[1])
    draw_dpad(s, dpad[0], dpad[1], DPAD_REACH)

    # face buttons: bottom, right, top, left
    fx = [FACE[0], FACE[0] + FACE_OFF, FACE[0], FACE[0] - FACE_OFF]
    fy = [FACE[1] + FACE_OFF, FACE[1], FACE[1] - FACE_OFF, FACE[1]]
    for i, key in enumerate(m["face_order"]):
        s.circle(fx[i], fy[i], FACE_R, WELL)
        if m["face_style"] == "shapes":
            draw_ps_shape(s, key, fx[i], fy[i], FACE_R * 0.45, m["face_colour"][key])
        else:
            s.text(fx[i], fy[i] + 0.1, key, FACE_R * 1.55, m["face_colour"][key])

    return s


def render_pad(name, style):
    svg = draw_pad(style).render()
    svg_path = os.path.join(HERE, name + ".svg")
    with open(svg_path, "w", encoding="utf-8") as f:
        f.write(svg)
    png = subprocess.run(["rsvg-convert", "-w", str(WIDTH), "-f", "png", svg_path], capture_output=True, check=True).stdout
    im = Image.open(io.BytesIO(png)).convert("RGBA")
    out = os.path.join(HERE, name + ".png")
    im.save(out, optimize=True)
    print("%s %dx%d (%d KB)" % (os.path.basename(out), im.width, im.height, os.path.getsize(out) // 1024))


def main():
    render_pad("pad_xbox", "xbox")
    render_pad("pad_playstation", "playstation")
    render_pad("pad_nintendo", "nintendo")
    return 0


if __name__ == "__main__":
    sys.exit(main())
