#!/usr/bin/env python3
"""Colour parity of the two top-down frames, through the test API (no matcher needed: both frames use the game's
own top-down camera pose, so they line up pixel for pixel).

Run A: REG2_3D_TD2D=1 (the classic 2D frame: the game's tiles through the 2D shader).
Run B: the default `view 2d` (the 3D pipeline's top-down frame, turn 486).
For each cell and hour: tp, wait, shot; then mean RGB over the middle of the frame, B / A, and the correlation of
the two grey crops (says whether the two pictures are of the same place).
GTA2_DIR must name a game folder of its own (a copy: the run writes its registry), REG2_3D_API the port (4599).
The classic frame ignores `hour`, so compare by day.
usage: GTA2_DIR=<copy> python3 tools/audit/compare_topdown.py <out dir> <hours comma> x,y [x,y ...]
"""
import os, sys, time, subprocess
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from gameapi import Game
import numpy as np
from PIL import Image
BIN = os.path.join(HERE, "..", "..", "release", "release-linux", "reG23D")
PORT = int(os.environ.get("REG2_3D_API", "4599"))
if len(sys.argv) < 4 or not os.environ.get("GTA2_DIR"):
    sys.exit(__doc__)
out = sys.argv[1]; hours = [float(h) for h in sys.argv[2].split(",")]
cells = [tuple(float(v) for v in c.split(",")) for c in sys.argv[3:]]
os.makedirs(out, exist_ok=True)
def run(tag, extra):
    env = dict(os.environ, GTA2_NO_SOUND="1", REG2_3D_HIDDEN="1", REG2_3D_API=str(PORT), **extra)
    log = open(os.path.join(out, tag + ".log"), "w")
    proc = subprocess.Popen([BIN], env=env, stdout=log, stderr=log, cwd=os.path.dirname(BIN))
    time.sleep(28)
    try:
        with Game(PORT) as g:
            g.view("2d")
            for h in hours:
                for i, (x, y) in enumerate(cells):
                    g.hour(h); g.tp(x, y); time.sleep(2.5); g.hour(h); time.sleep(0.3)
                    print(tag, h, g.state(), flush=True)
                    g.screenshot(os.path.join(out, "%s_h%g_%d.png" % (tag, h, i)))
            g.view("tpp")   # leave the registry of the copy as it was
            g.quit()
    finally:
        time.sleep(1)
        if proc.poll() is None: proc.terminate()
        time.sleep(2)
run("classic", {"REG2_3D_TD2D": "1"})
run("pipe3d", {})
def crop(path):
    im = np.asarray(Image.open(path).convert("RGB"), dtype=np.float32)
    h, w = im.shape[:2]
    return im[int(h * 0.22):int(h * 0.72), int(w * 0.25):int(w * 0.75)]
rows = []
for h in hours:
    for i, c in enumerate(cells):
        a = crop(os.path.join(out, "classic_h%g_%d.png" % (h, i))); b = crop(os.path.join(out, "pipe3d_h%g_%d.png" % (h, i)))
        ga = a.mean(axis=2).ravel(); gb = b.mean(axis=2).ravel()
        corr = float(np.corrcoef(ga, gb)[0, 1])
        ma = a.reshape(-1, 3).mean(axis=0); mb = b.reshape(-1, 3).mean(axis=0)
        r = mb / np.maximum(ma, 1e-3)
        rows.append((h, c, ma, mb, r, corr))
        print("hour %4g cell %5.1f,%5.1f  classic %5.1f %5.1f %5.1f  3D %5.1f %5.1f %5.1f  ratio %.2f %.2f %.2f  match %.2f"
              % (h, c[0], c[1], ma[0], ma[1], ma[2], mb[0], mb[1], mb[2], r[0], r[1], r[2], corr))
for h in hours:
    sel = [r for r in rows if r[0] == h]
    ma = np.mean([r[2] for r in sel], axis=0); mb = np.mean([r[3] for r in sel], axis=0)
    print("hour %g mean ratio 3D/classic: %.2f %.2f %.2f, mean match %.2f" % (h, *(mb / ma), np.mean([r[5] for r in sel])))
