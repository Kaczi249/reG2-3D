#!/usr/bin/env python3
"""The legs' walk and run, solved from the feet: GAIT and AIR of pedpose.py, kGait and kAir of models3d_draw.cpp.

A foot on the road goes back under the body at one speed (the road's), rolling from the heel over the flat sole onto the
ball; the hips follow a smooth curve of their own; hip and knee are what joins the two. In the air the joints go through
the keys of SWING. Angles in degrees over a cycle that starts where the foot comes down.

    python3 tools/models/gait.py          solve and write the tables into both files
"""
import math
import os

import numpy as np

THIGH, SHIN, ANKLE, HEEL, BALL = 0.0921, 0.0881, 0.0266, 0.018, 0.030
N = 32


class CubicSpline:
    """The smooth curve through (x, y); `periodic` where the last key is the first one again."""

    def __init__(self, x, y, periodic=False):
        x, y = np.array(x, float), np.array(y, float)
        n, h = len(x), np.diff(x)
        m, r = np.zeros((n, n)), np.zeros(n)
        for i in range(1, n - 1):
            m[i, i - 1:i + 2] = h[i - 1], 2 * (h[i - 1] + h[i]), h[i]
            r[i] = 6 * ((y[i + 1] - y[i]) / h[i] - (y[i] - y[i - 1]) / h[i - 1])
        m[0, 0] = m[-1, -1] = 1
        if periodic:
            m[0, -1] = -1
            m[-1] = 0
            m[-1, [0, 1, -2, -1]] = 2 * h[0], h[0], h[-1], 2 * h[-1]
            r[-1] = 6 * ((y[1] - y[0]) / h[0] - (y[-1] - y[-2]) / h[-1])
        self.x, self.y, self.h, self.m = x, y, h, np.linalg.solve(m, r)

    def __call__(self, at):
        i = np.clip(np.searchsorted(self.x, at, side="right") - 1, 0, len(self.h) - 1)
        h, a, b = self.h[i], self.x[i + 1] - at, at - self.x[i]
        return ((self.m[i] * a ** 3 + self.m[i + 1] * b ** 3) / (6 * h) + (self.y[i] / h - self.m[i] * h / 6) * a +
                (self.y[i + 1] / h - self.m[i + 1] * h / 6) * b)

GAITS = {
    # duty: the part of the cycle a foot is on the road; speed: cells a cycle; ball: where the ball of the foot comes
    # down, ahead of the hip; hips: mean height, half the rise, the place in the cycle where they are lowest.
    "walk": dict(duty=.50, speed=.420, ball=-.120, hips=(.1968, .0080, .000),
                 pitch=((0, 20), (.035, 9), (.08, 0), (.28, 0), (.36, -6), (.43, -20), (.50, -42)),
                 swing=((.61, -6, 56, -57, 12), (.72, 22, 60, -36, 0), (.82, 36, 38, -6, 0), (.92, 38, 12, 16, 0))),
    "run": dict(duty=.25, speed=.740, ball=-.090, hips=(.1945, .0048, .125),
                pitch=((0, 3), (.03, 0), (.09, 0), (.15, -14), (.20, -34), (.25, -58)),
                swing=((.33, -20, 46, -84, 12), (.43, -2, 92, -92, 0), (.55, 34, 110, -68, 0), (.67, 58, 92, -30, 0),
                       (.79, 62, 60, -2, 0), (.90, 48, 32, 8, 0))),
}


def steady(keys):
    """Through the keys without going past them."""
    x, y = (np.array(v, float) for v in zip(*keys))
    d = np.diff(y) / np.diff(x)
    m = np.concatenate([[d[0]], [0 if a * b <= 0 else 2 * a * b / (a + b) for a, b in zip(d, d[1:])], [d[-1]]])

    def at(c):
        i = int(np.clip(np.searchsorted(x, c, side="right") - 1, 0, len(d) - 1))
        h = x[i + 1] - x[i]
        t = (c - x[i]) / h
        return ((1 + 2 * t) * (1 - t) ** 2 * y[i] + t * (1 - t) ** 2 * h * m[i] + t * t * (3 - 2 * t) * y[i + 1] +
                t * t * (t - 1) * h * m[i + 1])
    return at


def solve(g):
    hips = lambda c: g["hips"][0] - g["hips"][1] * math.cos(4 * math.pi * (c - g["hips"][2]))
    stance = steady(g["pitch"])
    keys = []
    for c in np.linspace(0, g["duty"], 13):
        p = math.radians(float(stance(c)))
        ball = g["ball"] + g["speed"] * c
        # the ankle over the ball (or over the heel, whose place is the flat foot's)
        if p <= 0:
            z, y = ball + BALL * math.cos(p) + ANKLE * math.sin(p), -BALL * math.sin(p) + ANKLE * math.cos(p)
        else:
            z, y = ball + BALL + HEEL - HEEL * math.cos(p) + ANKLE * math.sin(p), HEEL * math.sin(p) + ANKLE * math.cos(p)
        down = hips(c) - y
        reach = math.hypot(z, down)
        if reach > (THIGH + SHIN) * .9985:
            print("# too far at %.3f: %.4f of %.4f" % (c, reach, THIGH + SHIN))
            reach = (THIGH + SHIN) * .9985
        knee = math.pi - math.acos((THIGH ** 2 + SHIN ** 2 - reach ** 2) / (2 * THIGH * SHIN))
        hip = math.atan2(-z, down) + math.asin(SHIN * math.sin(knee) / reach)
        keys.append((c, math.degrees(hip), math.degrees(knee), math.degrees(p), min(38.0, max(0.0, -math.degrees(p)))))
    keys += g["swing"]
    keys.append((1.0,) + tuple(keys[0][1:]))
    k = np.array(keys)
    at = np.arange(N) / N
    rows = [CubicSpline(k[:, 0], k[:, i], periodic=True)(at) for i in range(1, 5)]
    rows[1] = np.maximum(rows[1], 3.0)
    rows[3] = np.maximum(rows[3], 0.0)
    return rows, hips


def ease(row, c):
    c = c % 1.0 * N
    i, t = int(c) % N, c - math.floor(c)
    a, b, d, e = row[i - 1], row[i], row[(i + 1) % N], row[(i + 2) % N]
    return math.radians(b + .5 * t * (d - a + t * (2 * a - 5 * b + 4 * d - e + t * (3 * (b - d) + e - a))))


def reach(rows, c):
    hip, knee, p = (ease(rows[i], c) for i in range(3))
    return THIGH * math.cos(hip) + SHIN * math.cos(hip - knee) + ANKLE * math.cos(p) + max(-BALL * math.sin(p), HEEL * math.sin(p))


def put(path, name, text):
    """`text` in place of what stands between the two marks of `name`."""
    with open(path) as f:
        whole = f.read()
    a, b = (whole.index("gait.py " + w + name) for w in ("> ", "< "))
    a, b = whole.index("\n", a) + 1, whole.rindex("\n", 0, b) + 1
    with open(path, "w") as f:
        f.write(whole[:a] + text + whole[b:])


def main():
    out = {n: solve(g) for n, g in GAITS.items()}
    tracks = {t: [[round(float(x), 1) for x in out[n][0][i]] for n in GAITS]
              for i, t in enumerate(("hip", "knee", "pitch", "toe"))}
    # over the half cycle: how far the hips are over where the lower foot would hold them
    air = [[round(max(0.0, out[n][1](c) - max(reach(out[n][0], c), reach(out[n][0], c + .5))), 4)
            for c in np.arange(N) / (2 * N)] for n in GAITS]
    here = os.path.dirname(os.path.abspath(__file__))
    cpp = os.path.join(here, "..", "..", "port", "3D", "models3d_draw.cpp")
    text = "static const int kGaitSamples = %d;\nstatic const float kGait[4][2][kGaitSamples] = {\n" % N
    for t, rows in tracks.items():
        text += "    {" + ",\n     ".join("{" + ", ".join("%.1ff" % (x + 0.0) for x in r) + "}" for r in rows) + "}, // %s\n" % t
    text += "};\nstatic const float kGaitAir[2][kGaitSamples] = {\n"
    text += "".join("    {" + ", ".join("%.4ff" % x for x in r) + "},\n" for r in air) + "};\n"
    put(cpp, "kGait", text)
    text = "GAIT = {\n" + "".join('    "%s": (%s),\n' % (t, ",\n        ".join(str(tuple(x + 0.0 for x in r)) for r in rows))
                                 for t, rows in tracks.items()) + "}\n"
    text += "GAIT_AIR = (" + ",\n            ".join(str(tuple(r)) for r in air) + ")\n"
    put(os.path.join(here, "pedpose.py"), "GAIT", text)


if __name__ == "__main__":
    main()
