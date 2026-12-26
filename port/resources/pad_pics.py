#!/usr/bin/env python3
# Builds the GAMEPAD LAYOUT page's pad pictures (pad_xbox.png, pad_playstation.png, pad_nintendo.png) from their
# generated SVGs: one modern vector drawing per pad style, shaded with gradients, rims, glossy buttons and a soft
# shadow. The geometry lives in the 100 x 64 design box port/src/pad_layout.cpp draws its labels in (AnchorAt there
# reads the same coordinates). Needs rsvg-convert (librsvg), at the time the pictures are rebuilt only:
#     python3 port/resources/pad_pics.py
import io
import os
import subprocess
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
WIDTH = 1000
SCALE = WIDTH / 100.0

# Shared anchor geometry (the design box is 100 x 64, x right, y down).
SHOULDER = {
    "LT": (10.0, 0.5, 27.0, 8.5),
    "LB": (19.0, 7.5, 38.0, 14.5),
    "RB": (62.0, 7.5, 81.0, 14.5),
    "RT": (73.0, 0.5, 90.0, 8.5),
}


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


class Svg:
    def __init__(self):
        self.defs = []
        self.body = []
        self.next_id = 0

    def uid(self, prefix):
        self.next_id += 1
        return "%s%d" % (prefix, self.next_id)

    def add(self, s):
        self.body.append(s)

    def defs_add(self, s):
        self.defs.append(s)

    def lin(self, stops, x1=0, y1=0, x2=0, y2=1, units="objectBoundingBox"):
        i = self.uid("lg")
        st = "".join('<stop offset="%s" stop-color="%s" stop-opacity="%s"/>' % (o, c, op) for o, c, op in stops)
        self.defs_add('<linearGradient id="%s" x1="%s" y1="%s" x2="%s" y2="%s" gradientUnits="%s">%s</linearGradient>'
                      % (i, x1, y1, x2, y2, units, st))
        return "url(#%s)" % i

    def rad(self, stops, cx=0.5, cy=0.5, r=0.5, fx=None, fy=None):
        i = self.uid("rg")
        st = "".join('<stop offset="%s" stop-color="%s" stop-opacity="%s"/>' % (o, c, op) for o, c, op in stops)
        fx = cx if fx is None else fx
        fy = cy if fy is None else fy
        self.defs_add('<radialGradient id="%s" cx="%s" cy="%s" r="%s" fx="%s" fy="%s">%s</radialGradient>'
                      % (i, cx, cy, r, fx, fy, st))
        return "url(#%s)" % i

    def blur(self, dev):
        i = self.uid("bl")
        self.defs_add('<filter id="%s" x="-30%%" y="-30%%" width="160%%" height="160%%">'
                      '<feGaussianBlur stdDeviation="%s"/></filter>' % (i, dev))
        return "url(#%s)" % i

    def path(self, d, fill, stroke=None, sw=0.0, opacity=1.0, extra=""):
        s = '<path d="%s" fill="%s"' % (d, fill)
        if stroke:
            s += ' stroke="%s" stroke-width="%s" stroke-linejoin="round" stroke-linecap="round"' % (stroke, sw)
        if opacity != 1.0:
            s += ' opacity="%s"' % opacity
        if extra:
            s += " " + extra
        self.add(s + "/>")

    def rect(self, x, y, w, h, r, fill, stroke=None, sw=0.0, opacity=1.0, extra=""):
        s = '<rect x="%s" y="%s" width="%s" height="%s" rx="%s" ry="%s" fill="%s"' % (x, y, w, h, r, r, fill)
        if stroke:
            s += ' stroke="%s" stroke-width="%s"' % (stroke, sw)
        if opacity != 1.0:
            s += ' opacity="%s"' % opacity
        if extra:
            s += " " + extra
        self.add(s + "/>")

    def circle(self, cx, cy, r, fill, stroke=None, sw=0.0, opacity=1.0, extra=""):
        s = '<circle cx="%s" cy="%s" r="%s" fill="%s"' % (cx, cy, r, fill)
        if stroke:
            s += ' stroke="%s" stroke-width="%s"' % (stroke, sw)
        if opacity != 1.0:
            s += ' opacity="%s"' % opacity
        if extra:
            s += " " + extra
        self.add(s + "/>")

    def ellipse(self, cx, cy, rx, ry, fill, opacity=1.0, extra=""):
        s = '<ellipse cx="%s" cy="%s" rx="%s" ry="%s" fill="%s" opacity="%s"' % (cx, cy, rx, ry, fill, opacity)
        if extra:
            s += " " + extra
        self.add(s + "/>")

    def text(self, x, y, text, size, fill, weight=700, anchor="middle", family="Noto Sans", extra=""):
        self.add('<text x="%s" y="%s" font-family="%s" font-weight="%s" font-size="%s" fill="%s" text-anchor="%s" '
                 'dominant-baseline="central"%s>%s</text>'
                 % (x, y, family, weight, size, fill, anchor, (" " + extra) if extra else "", esc(text)))

    def render(self):
        return ('<?xml version="1.0" encoding="UTF-8"?>\n'
                '<svg xmlns="http://www.w3.org/2000/svg" width="1000" height="640" viewBox="0 0 100 64">\n'
                '<defs>%s</defs>\n%s\n</svg>\n' % ("".join(self.defs), "\n".join(self.body)))


def grips_body():
    # An Xbox/Pro-like silhouette: a wide flat top, two swept grips and the shallow waist between them.
    return ("M 27,12.6 L 73,12.6 C 84,12.6 91,15.0 94.2,20.6 C 97.2,26.4 97.4,33.8 95.2,39.6 "
            "C 99.4,46.8 99.4,54.4 94.6,58.8 C 90.6,62.6 83.4,61.6 79.2,55.8 C 75.6,50.8 73.8,46.2 69.4,44.4 "
            "C 62.4,47.0 37.6,47.0 30.6,44.4 C 26.2,46.2 24.4,50.8 20.8,55.8 C 16.6,61.6 9.4,62.6 5.4,58.8 "
            "C 0.6,54.4 0.6,46.8 4.8,39.6 C 2.6,33.8 2.8,26.4 5.8,20.6 C 9.0,15.0 16.0,12.6 27,12.6 Z")


def ps_body():
    # A DualSense-like silhouette: a rounded slab, two low centre sticks and swept grips.
    return ("M 25,12.6 L 75,12.6 C 86,12.6 93,15.6 95.4,21.8 C 97.6,27.4 97.6,34.8 95.6,40.8 "
            "C 100.2,47.8 100.4,55.2 95.2,59.4 C 90.8,62.8 83.4,61.6 79.0,55.6 C 75.0,50.2 72.8,45.8 68.2,44.0 "
            "C 61.0,49.8 39.0,49.8 31.8,44.0 C 27.2,45.8 25.0,50.2 21.0,55.6 C 16.6,61.6 9.2,62.8 4.8,59.4 "
            "C -0.4,55.2 -0.2,47.8 4.4,40.8 C 2.4,34.8 2.4,27.4 4.6,21.8 C 7.0,15.6 14.0,12.6 25,12.6 Z")


def draw_shoulder(s, name, box, base, hi, txt, label):
    x0, y0, x1, y1 = box
    w, h = x1 - x0, y1 - y0
    r = min(h * 0.46, 3.4)
    # soft shadow behind the shoulder
    s.rect(x0 - 0.3, y0 + 0.5, w + 0.6, h + 0.4, r + 0.3, "#000000", opacity=0.35)
    # body of the shoulder with a top highlight gradient
    g = s.lin([("0", hi, "1"), ("0.55", base, "1"), ("1", "#000000", "0.35")])
    s.rect(x0, y0, w, h, r, g, stroke=hi, sw=0.25)
    # upper inner gloss
    s.rect(x0 + 0.9, y0 + 0.7, w - 1.8, h * 0.36, r * 0.6, "#ffffff", opacity=0.16)
    s.text((x0 + x1) * 0.5, (y0 + y1) * 0.5 + 0.1, label, min(h * 0.62, 2.5), txt, weight=700)


def draw_stick(s, cx, cy, cap_col, ring_col, cap_hi):
    # base ring with a soft outer shadow
    s.circle(cx, cy + 0.4, 9.2, "#000000", opacity=0.35)
    gbase = s.rad([("0", ring_col, "1"), ("0.72", "#15181d", "1"), ("1", "#2a2f37", "1")], cx=0.42, cy=0.38, r=0.62)
    s.circle(cx, cy, 8.8, gbase, stroke="#0e1014", sw=0.35)
    s.circle(cx, cy, 7.4, "none", stroke="#5a6272", sw=0.25, opacity=0.55)
    # the rubber cap
    gcap = s.rad([("0", cap_hi, "1"), ("0.45", cap_col, "1"), ("1", "#111419", "1")], cx=0.38, cy=0.32, r=0.72)
    s.circle(cx, cy, 6.1, "#000000", opacity=0.45)
    s.circle(cx, cy, 5.8, gcap, stroke="#0c0e12", sw=0.3)
    # concave dish and a rim highlight
    s.circle(cx, cy, 3.5, "none", stroke="#ffffff", sw=0.28, opacity=0.18)
    s.circle(cx, cy, 2.4, "#0f1216", opacity=0.55)
    s.ellipse(cx - 1.7, cy - 2.0, 2.3, 1.05, "#ffffff", opacity=0.20,
              extra='transform="rotate(-24 %s %s)"' % (cx - 1.7, cy - 2.0))


def dpad_path(cx, cy, arm=2.55, reach=9.4, r=1.5):
    # a rounded plus
    a, q = arm, reach
    verts = [(-a, -q), (a, -q), (a, -a), (q, -a), (q, a), (a, a),
             (a, q), (-a, q), (-a, a), (-q, a), (-q, -a), (-a, -a)]
    pts = [(cx + x, cy + y) for x, y in verts]
    d = []
    n = len(pts)
    for i in range(n):
        p0, p1, p2 = pts[(i - 1) % n], pts[i], pts[(i + 1) % n]
        v1 = (p1[0] - p0[0], p1[1] - p0[1])
        v2 = (p2[0] - p1[0], p2[1] - p1[1])
        l1 = max((v1[0] ** 2 + v1[1] ** 2) ** 0.5, 1e-6)
        l2 = max((v2[0] ** 2 + v2[1] ** 2) ** 0.5, 1e-6)
        s1 = (p1[0] - v1[0] / l1 * r, p1[1] - v1[1] / l1 * r)
        s2 = (p1[0] + v2[0] / l2 * r, p1[1] + v2[1] / l2 * r)
        d.append(("M" if i == 0 else "L") + " %.2f,%.2f" % s1)
        d.append("Q %.2f,%.2f %.2f,%.2f" % (p1[0], p1[1], s2[0], s2[1]))
    return " ".join(d) + " Z"


def draw_dpad(s, cx, cy, base, hi, text_col):
    s.path(dpad_path(cx, cy), "#000000", opacity=0.35, extra='transform="translate(0 0.35)"')
    g = s.lin([("0", hi, "1"), ("0.45", base, "1"), ("1", "#101317", "1")])
    s.path(dpad_path(cx, cy), g, stroke="#0d0f13", sw=0.35)
    # the cross's inner dish
    s.circle(cx, cy, 2.1, "#111419", opacity=0.75)
    s.circle(cx, cy, 1.35, "#2b3039", opacity=0.9)
    # four little direction marks
    for dx, dy in ((0, -1), (0, 1), (-1, 0), (1, 0)):
        x0, y0 = cx + dx * 4.4, cy + dy * 4.4
        x1, y1 = cx + dx * 6.6, cy + dy * 6.6
        s.add('<path d="M %.2f,%.2f L %.2f,%.2f" stroke="%s" stroke-width="0.55" stroke-linecap="round" opacity="0.65"/>'
              % (x0, y0, x1, y1, text_col))


def draw_ps_shape(s, kind, cx, cy, r, col):
    if kind == "cross":
        s.add('<path d="M %.2f,%.2f L %.2f,%.2f M %.2f,%.2f L %.2f,%.2f" stroke="%s" stroke-width="%.2f" '
              'stroke-linecap="round"/>' % (cx - r, cy - r, cx + r, cy + r, cx + r, cy - r, cx - r, cy + r, col, 1.25))
    elif kind == "circle":
        s.circle(cx, cy, r * 0.92, "none", stroke=col, sw=1.25)
    elif kind == "triangle":
        s.add('<path d="M %.2f,%.2f L %.2f,%.2f L %.2f,%.2f Z" fill="none" stroke="%s" stroke-width="%.2f" '
              'stroke-linejoin="round"/>' % (cx, cy - r * 1.15, cx + r * 1.15, cy + r * 0.9, cx - r * 1.15,
                                             cy + r * 0.9, col, 1.25))
    else:
        s.rect(cx - r * 0.92, cy - r * 0.92, r * 1.84, r * 1.84, 0.25, "none", stroke=col, sw=1.25)


def draw_face_button(s, cx, cy, r, fill, glyph, glyph_col, style):
    s.circle(cx, cy + 0.35, r + 0.55, "#000000", opacity=0.35)
    g = s.rad([("0", "rgba(255,255,255,0.35)", "1"), ("0.5", fill, "1"), ("1", "#0b0d10", "0.55")],
              cx=0.38, cy=0.32, r=0.75)
    s.circle(cx, cy, r + 0.45, "#0f1216", opacity=0.85)
    s.circle(cx, cy, r, g, stroke="#0c0e12", sw=0.25)
    s.ellipse(cx - r * 0.32, cy - r * 0.48, r * 0.55, r * 0.26, "#ffffff", opacity=0.25,
              extra='transform="rotate(-22 %s %s)"' % (cx - r * 0.32, cy - r * 0.48))
    if style == "shape":
        draw_ps_shape(s, glyph, cx, cy, r * 0.52, glyph_col)
    else:
        s.text(cx, cy + 0.05, glyph, r * 1.22, glyph_col, weight=800)


def draw_back_start(s, x, y, is_start, base, hi, icon_col, wide=5.4, tall=2.8):
    s.rect(x - wide - 0.3, y - tall - 0.15, 2 * wide + 0.6, 2 * tall + 0.5, 2.1, "#000000", opacity=0.35)
    g = s.lin([("0", hi, "1"), ("0.5", base, "1"), ("1", "#101317", "1")])
    s.rect(x - wide, y - tall, 2 * wide, 2 * tall, 1.8, g, stroke="#0d0f13", sw=0.3)
    s.rect(x - wide + 0.7, y - tall + 0.55, 2 * wide - 1.4, tall * 0.5, 0.8, "#ffffff", opacity=0.15)
    if is_start:
        for k in (-1, 0, 1):
            s.rect(x - 2.4, y + k * 1.05 - 0.32, 4.8, 0.62, 0.3, icon_col)
    else:
        s.rect(x - 2.6, y - 1.25, 2.15, 1.9, 0.45, icon_col)
        s.rect(x + 0.45, y - 0.65, 2.15, 1.9, 0.45, icon_col)


def draw_guide(s, x, y, r, ring, inner, dot):
    s.circle(x, y + 0.3, r + 0.4, "#000000", opacity=0.35)
    g = s.rad([("0", inner, "1"), ("0.6", ring, "1"), ("1", "#14171c", "1")], cx=0.4, cy=0.34, r=0.7)
    s.circle(x, y, r, g, stroke="#0d0f13", sw=0.28)
    s.circle(x, y, r * 0.55, "none", stroke=dot, sw=0.4, opacity=0.85)
    s.circle(x, y, r * 0.22, dot, opacity=0.9)
    s.ellipse(x - r * 0.25, y - r * 0.42, r * 0.48, r * 0.22, "#ffffff", opacity=0.2)


def build_pad(style):
    s = Svg()
    dark = style in ("xbox", "nintendo")
    # silhouette + body gradient
    body_d = ps_body() if style == "playstation" else grips_body()
    shadow_blur = s.blur(1.15)
    s.path(body_d, "#000000", opacity=0.55, extra='filter="%s" transform="translate(0 1.1)"' % shadow_blur)

    if style == "xbox":
        body_g = s.lin([("0", "#4a515e", "1"), ("0.42", "#343a45", "1"), ("1", "#1d2027", "1")])
        rim = "#8792a5"
        shoulder_base, shoulder_hi, shoulder_txt = "#2a2f39", "#454c5a", "#e8ecf3"
        labels = ["LT", "LB", "RB", "RT"]
        dpad_base, dpad_hi, dpad_icon = "#262b33", "#414957", "#8f9aad"
        stick_cap, stick_hi = "#22262d", "#4b5362"
        back_base, back_hi, back_icon = "#2a2f39", "#454c5a", "#c9d0db"
        guide = ("#232831", "#3a414e", "#8ab4ff")
        face_fill = {"A": "#35b56b", "B": "#d94f4a", "Y": "#e9be3f", "X": "#3f83d6"}
        face_order = ["A", "B", "Y", "X"]  # bottom, right, top, left
        face_style = "letter"
        lstick, rstick, dpad_xy, face = (24.5, 26.5), (75.5, 45.0), (20.5, 46.0), (78.0, 26.0)
        back, start, guide_xy, guide_r = (43.0, 34.0), (57.0, 34.0), (50.0, 21.5), 3.6
        grip_accent = None
    elif style == "playstation":
        body_g = s.lin([("0", "#ffffff", "1"), ("0.38", "#e8ecf2", "1"), ("1", "#b9c1ce", "1")])
        rim = "#ffffff"
        shoulder_base, shoulder_hi, shoulder_txt = "#2b3039", "#4a5261", "#eef1f6"
        labels = ["L2", "L1", "R1", "R2"]
        dpad_base, dpad_hi, dpad_icon = "#262b34", "#48505f", "#a8b2c3"
        stick_cap, stick_hi = "#22262e", "#4c5564"
        back_base, back_hi, back_icon = "#464d5a", "#687184", "#e8ecf3"
        guide = ("#2b303a", "#4b5464", "#f0f3f8")
        face_fill = {k: "#262b34" for k in ("cross", "circle", "triangle", "square")}
        face_order = ["cross", "circle", "triangle", "square"]
        face_style = "shape"
        lstick, rstick, dpad_xy, face = (26.0, 46.5), (74.0, 46.5), (23.0, 26.0), (77.0, 26.0)
        back, start, guide_xy, guide_r = (36.5, 19.5), (63.5, 19.5), (50.0, 41.0), 3.2
        grip_accent = None
    else:
        body_g = s.lin([("0", "#454c59", "1"), ("0.42", "#303641", "1"), ("1", "#1b1e25", "1")])
        rim = "#8b96aa"
        shoulder_base, shoulder_hi, shoulder_txt = "#282d36", "#454c5a", "#e8ecf3"
        labels = ["ZL", "L", "R", "ZR"]
        dpad_base, dpad_hi, dpad_icon = "#252a32", "#414957", "#8f9aad"
        stick_cap, stick_hi = "#22262d", "#4b5362"
        back_base, back_hi, back_icon = "#2a2f39", "#454c5a", "#c9d0db"
        guide = ("#232831", "#3a414e", "#ff6a5a")
        face_fill = {k: "#1e2229" for k in ("B", "A", "X", "Y")}
        face_order = ["B", "A", "X", "Y"]  # bottom, right, top, left (Switch)
        face_style = "letter"
        lstick, rstick, dpad_xy, face = (24.5, 26.5), (75.5, 45.0), (20.5, 46.0), (78.0, 26.0)
        back, start, guide_xy, guide_r = (43.0, 34.0), (57.0, 34.0), (50.0, 21.5), 3.6
        grip_accent = ("#e8323c", "#3eb5ff")

    # body fill, rim and an inner top gloss
    s.path(body_d, body_g, stroke=rim, sw=0.42)
    s.path(body_d, "none", stroke="#ffffff", sw=0.18, opacity=0.35,
           extra='transform="translate(0.35 0.35) scale(0.993)"')

    if grip_accent:
        clip = s.uid("cp")
        s.defs_add('<clipPath id="%s"><path d="%s"/></clipPath>' % (clip, body_d))
        for side, col in ((0, grip_accent[0]), (1, grip_accent[1])):
            if side == 0:
                d = "M -1,36 L 16,36 C 12,45 10,52 8,58 C 4,62 -1,62 -1,62 Z"
            else:
                d = "M 101,36 L 84,36 C 88,45 90,52 92,58 C 96,62 101,62 101,62 Z"
            g = s.lin([("0", col, "1"), ("1", col, "0.35")])
            s.add('<g clip-path="url(#%s)"><path d="%s" fill="%s" opacity="0.85"/>'
                  '<path d="%s" fill="#ffffff" opacity="0.10"/></g>' % (clip, d, g, d))

    # shoulders: drawn over the body's top edge so their labels stay clear of it
    for name, label in zip(("LT", "LB", "RB", "RT"), labels):
        draw_shoulder(s, name, SHOULDER[name], shoulder_base, shoulder_hi, shoulder_txt, label)

    # centre details
    if style == "playstation":
        # touchpad, light bar and the PS (guide) button
        s.rect(40.5, 18.3, 19.0, 15.2, 2.6, "#c8cfda", opacity=0.55, stroke="#9aa4b4", sw=0.25)
        tg = s.lin([("0", "#f7f9fc", "1"), ("1", "#dfe4ec", "1")])
        s.rect(41.2, 18.9, 17.6, 14.0, 2.1, tg, stroke="#ffffff", sw=0.25)
        s.rect(43.2, 20.9, 13.6, 1.0, 0.5, "#aeb8c8", opacity=0.4)
        s.rect(48.4, 14.2, 3.2, 0.75, 0.4, "#6cb8ff", opacity=0.75)
        draw_guide(s, guide_xy[0], guide_xy[1], guide_r, guide[0], guide[1], guide[2])
    else:
        # a subtle centre seam / speaker grille and the guide button
        s.rect(44.5, 19.0, 11.0, 1.1, 0.55, "#15181d", opacity=0.45)
        for k in range(-2, 3):
            s.circle(50 + k * 1.45, 22.6, 0.34, "#12151a", opacity=0.55)
        draw_guide(s, guide_xy[0], guide_xy[1], guide_r, guide[0], guide[1], guide[2])

    # sticks
    draw_stick(s, lstick[0], lstick[1], stick_cap, "#3a4250", stick_hi)
    draw_stick(s, rstick[0], rstick[1], stick_cap, "#3a4250", stick_hi)
    # d-pad
    draw_dpad(s, dpad_xy[0], dpad_xy[1], dpad_base, dpad_hi, dpad_icon)

    # face buttons: bottom, right, top, left
    fx = [face[0], face[0] + 7.0, face[0], face[0] - 7.0]
    fy = [face[1] + 7.0, face[1], face[1] - 7.0, face[1]]
    shape_cols = {"cross": "#69b4ff", "circle": "#ff626b", "triangle": "#5fe09a", "square": "#ff86dc"}
    for i, key in enumerate(face_order):
        if face_style == "shape":
            draw_face_button(s, fx[i], fy[i], 3.7, face_fill[key], key, shape_cols[key], "shape")
        else:
            draw_face_button(s, fx[i], fy[i], 3.7, face_fill[key], key, "#ffffff", "letter")

    # Back and Start (or Share / Options)
    draw_back_start(s, back[0], back[1], False, back_base, back_hi, back_icon,
                   wide=4.4 if style == "playstation" else 5.4, tall=2.3 if style == "playstation" else 2.8)
    draw_back_start(s, start[0], start[1], True, back_base, back_hi, back_icon,
                    wide=4.4 if style == "playstation" else 5.4, tall=2.3 if style == "playstation" else 2.8)

    # a last soft top-left sheen on dark bodies
    if dark:
        sheen = s.lin([("0", "#ffffff", "0.10"), ("1", "#ffffff", "0.0")], x1=0.2, y1=0, x2=0.8, y2=1)
        s.path(body_d, sheen)

    return s


def render_pad(name, style):
    svg = build_pad(style).render()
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
