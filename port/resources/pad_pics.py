#!/usr/bin/env python3
# Builds the GAMEPAD LAYOUT page's pad pictures (pad_xbox.png, pad_playstation.png, pad_nintendo.png): one flat
# controller-layout diagram of the Xbox pad (thin light outline, plain circles for the sticks and buttons, a plus
# d-pad, the shoulder capsules), and only the button markings change per pad style — the face button letters or
# PlayStation symbols, the shoulder names and the Back / Start icons. The geometry lives in the 100 x 87 design box
# port/src/pad_layout.cpp draws its labels in (its anchors are the same numbers). Needs rsvg-convert (librsvg), at the
# time the pictures are rebuilt only:
#     python3 port/resources/pad_pics.py
# reG2-3D (turn 1183): and the headsets' controllers in the same line (vr_touch.png, vr_index.png, vr_wmr.png,
# vr_vive.png), a left and a right one side by side in a 100 x 93 box: draw_vr.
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

    def render(self, box_h=BOX_H):
        return ('<?xml version="1.0" encoding="UTF-8"?>\n'
                '<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %1.0f %2.0f">\n%s\n</svg>\n'
                % (WIDTH, round(WIDTH * box_h / BOX_W), BOX_W, box_h, "\n".join(self.body)))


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


# reG2-3D (turn 1183): the headsets' controllers. Each is drawn as the left hand's, x from its own middle with the outer
# side negative, and the right hand's is its mirror image. port/src/pad_layout.cpp's kVrAt carries the same numbers.
VR_BOX_H = 93.0
VR_MIDDLE = 26.0  # the left one's middle; the right one's is at 100 less this


class Hand:
    def __init__(self, svg, right):
        self.s, self.right = svg, right

    def x(self, x):
        return 100.0 - VR_MIDDLE - x if self.right else VR_MIDDLE + x

    def shape(self, d, fill="none", stroke=STROKE, sw=SW):
        # d: path commands and "x,y" pairs, all absolute
        out = []
        for part in d.split():
            if "," in part:
                x, y = part.split(",")
                part = "%.2f,%.2f" % (self.x(float(x)), float(y))
            out.append(part)
        self.s.path(" ".join(out), fill, stroke, sw)

    def body(self, d, close=None):
        # `close` ends the fill where another part covers the edge, which gets no line of its own there
        if close:
            self.shape(d + " " + close, BODY_FILL, None)
        self.shape(d, "none" if close else BODY_FILL)

    def button(self, x, y, r, text=None, colour=STROKE):
        self.s.circle(self.x(x), y, r, WELL)
        if text:
            self.s.text(self.x(x), y + 0.1, text, r * 1.5, colour)

    def stick(self, x, y, base=5.6, cap=4.1):
        self.s.circle(self.x(x), y, base, WELL)
        self.s.circle(self.x(x), y, cap, WELL)

    def menu(self, x, y, r=2.2):
        self.s.circle(self.x(x), y, r, WELL)
        for k in (-0.75, 0.0, 0.75):
            self.s.line(self.x(x) - 1.0, y + k, self.x(x) + 1.0, y + k, SW * 0.75)

    def pill(self, x, y, w, h, text=None):
        self.s.rect(self.x(x) - w / 2, y - h / 2, w, h, min(w, h) / 2, WELL)
        if text:
            self.s.text(self.x(x), y - (h * 0.14 if h > w else 0), text, 2.6)


def draw_vr(kind):
    s = Svg()
    for right in (False, True):
        h = Hand(s, right)
        side = "R" if right else "L"
        low, high = ("A", "B") if right else ("X", "Y")
        cols = {"A": "#5BCB77", "B": "#F0625D", "X": "#4C8DEB", "Y": "#F1C74A"}
        if kind == "touch":
            h.pill(2.5, 6.5, 7.6, 11.0, side + "T")
            h.pill(4.0, 65.0, 5.2, 14.0)
            # the grip, then the round face over its top
            h.body("M -18.6,46.6 C -18.9,55.0 -19.2,62.0 -18.4,72.0 C -17.6,84.0 -15.4,92.4 -9.6,92.4 "
                   "C -3.4,92.4 -0.6,84.0 0.2,74.0 C 0.7,67.0 1.0,62.0 2.0,56.9", "C -6.8,57.3 -14.4,53.2 -18.6,46.6 Z")
            s.circle(h.x(0), 35.4, 21.5, BODY_FILL)
            h.stick(-9.6, 31.0)
            h.button(6.2, 27.6, 3.4, high, cols[high])
            h.button(1.0, 38.8, 3.4, low, cols[low])
            if right:
                s.circle(h.x(-11.8), 43.8, 2.2, WELL)
                s.circle(h.x(-11.8), 43.8, 0.9, "none", STROKE, SW * 0.7)
            else:
                h.menu(-11.8, 43.8)
        elif kind == "index":
            h.pill(2.5, 6.5, 7.6, 11.0, side + "T")
            # the strap round the hand, the grip and the face
            h.body("M -16.7,25.2 C -20.0,24.0 -22.0,20.4 -23.6,21.4 C -25.2,26.0 -25.4,46.0 -24.2,57.0 C -22.6,76.0 -14.0,92.4 4.0,92.4 "
                   "C 8.6,92.4 10.4,87.4 6.0,86.6 C -9.0,85.0 -18.0,72.0 -20.4,55.0 C -21.4,46.0 -20.8,39.0 -17.3,37.0", "Z")
            h.shape("M -13.2,44.4 C -12.4,57.0 -10.2,69.0 -7.5,80.9 M 4.9,86.2 C 6.0,73.0 8.0,58.0 11.0,46.4")
            h.shape("M -13.2,44.4 C -12.4,57.0 -10.2,69.0 -7.5,80.9 L 4.9,86.2 C 6.0,73.0 8.0,58.0 11.0,46.4 "
                    "C 4.0,51.0 -6.8,50.8 -13.2,44.4 Z", BODY_FILL, None)
            s.circle(h.x(0), 32.0, 18.0, BODY_FILL)
            h.stick(-9.8, 29.6, 5.2, 3.8)
            s.rect(h.x(1.0) - 3.9, 24.0, 7.8, 15.4, 3.9, WELL)
            h.button(11.4, 26.4, 3.0, "B", cols["B"])
            h.button(9.8, 36.6, 3.0, "A", cols["A"])
            s.circle(h.x(1.0), 44.2, 1.5, WELL, STROKE, SW * 0.8)
        elif kind == "wmr":
            # the ring of lights and its opening, the trigger in it
            s.add('<path fill-rule="evenodd" d="M %.2f,14.0 a 24,13.6 0 1 0 48,0 a 24,13.6 0 1 0 -48,0 Z M %.2f,15.4 a 18.6,9 0 1 0 37.2,0 a 18.6,9 0 1 0 -37.2,0 Z" '
                  'fill="%s" stroke="%s" stroke-width="%s"/>' % (h.x(0) - 24, h.x(0) - 18.6, BODY_FILL, STROKE, SW))
            h.pill(-3.5, 15.4, 7.6, 11.0, side + "T")
            h.pill(5.0, 66.0, 5.2, 12.0)
            h.body("M -16.6,46.0 C -16.6,58.0 -16.4,72.0 -15.6,86.0 C -15.4,90.6 -13.6,92.2 -7.0,92.2 C -0.4,92.2 1.4,90.6 1.6,86.0 "
                   "C 2.0,74.0 2.0,64.0 2.0,54.0", "C -4.0,53.4 -12.0,51.4 -16.6,46.0 Z")
            h.body("M -6.4,29.4 C 0.0,29.2 9.0,31.0 12.4,33.0 C 18.6,36.6 19.4,45.6 15.0,50.6 C 12.6,53.4 9.0,54.4 5.0,54.2 "
                   "C -2.0,53.8 -9.0,52.4 -13.0,49.8 C -19.4,45.4 -19.2,35.4 -13.6,31.4 C -11.6,30.0 -9.0,29.4 -6.4,29.4 Z")
            s.circle(h.x(-8.0), 39.8, 7.4, WELL)
            s.circle(h.x(-8.0), 39.8, 0.6, STROKE, STROKE, 0.1)
            h.stick(9.0, 42.2, 5.6, 4.1)
            h.menu(0.8, 48.6, 2.0)
            s.circle(h.x(-8.0), 57.6, 2.0, WELL, STROKE, SW * 0.8)
        else:
            # the ring's head and the long handle
            s.add('<path fill-rule="evenodd" d="%s M %.2f,15.0 a 8.6,8.6 0 1 0 17.2,0 a 8.6,8.6 0 1 0 -17.2,0 Z" fill="%s" stroke="%s" '
                  'stroke-width="%s" stroke-linejoin="round"/>'
                  % ("M %(a).2f,1.0 C %(b).2f,1.0 %(c).2f,2.6 %(d).2f,8.0 L %(e).2f,12.4 C %(f).2f,14.0 %(f).2f,16.0 %(e).2f,19.6 "
                     "C %(g).2f,23.6 %(h).2f,23.6 %(i).2f,24.8 C %(j).2f,26.8 %(j).2f,30.0 %(j).2f,33.0 C %(j).2f,52.0 %(k).2f,70.0 %(l).2f,84.0 "
                     "C %(m).2f,90.0 %(n).2f,92.4 %(a).2f,92.4 C %(N).2f,92.4 %(M).2f,90.0 %(L).2f,84.0 C %(K).2f,70.0 %(J).2f,52.0 %(J).2f,33.0 "
                     "C %(J).2f,30.0 %(J).2f,26.8 %(I).2f,24.8 C %(H).2f,23.6 %(G).2f,23.6 %(E).2f,19.6 C %(F).2f,16.0 %(F).2f,14.0 %(E).2f,12.4 "
                     "L %(D).2f,8.0 C %(C).2f,2.6 %(B).2f,1.0 %(a).2f,1.0 Z"
                     % dict([("a", h.x(0))] + [(k, h.x(v)) for k, v in
                            zip("bcdefghijklmn", (-6.0, -9.6, -12.6, -22.0, -24.0, -19.6, -17.0, -13.6, -11.0, -8.6, -7.6, -7.0, -4.4))]
                            + [(k.upper(), h.x(-v)) for k, v in
                               zip("bcdefghijklmn", (-6.0, -9.6, -12.6, -22.0, -24.0, -19.6, -17.0, -13.6, -11.0, -8.6, -7.6, -7.0, -4.4))]),
                     h.x(0) - 8.6, BODY_FILL, STROKE, SW))
            h.menu(0.0, 30.4, 2.2)
            s.circle(h.x(0), 43.6, 8.6, WELL)
            s.circle(h.x(0), 43.6, 0.6, STROKE, STROKE, 0.1)
            s.circle(h.x(0), 57.6, 2.0, WELL, STROKE, SW * 0.8)
            h.pill(14.6, 47.0, 6.4, 10.0, side + "T")
            h.pill(11.6, 66.0, 3.4, 11.0)
            h.pill(-11.6, 66.0, 3.4, 11.0)
    return s


def render_pad(name, style):
    write(name, draw_pad(style).render())


def write(name, svg):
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
    for kind in ("touch", "index", "wmr", "vive"):
        write("vr_" + kind, draw_vr(kind).render(VR_BOX_H))
    return 0


if __name__ == "__main__":
    sys.exit(main())
