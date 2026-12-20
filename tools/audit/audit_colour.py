"""Colour audit: how bright and which colour the 3D view draws the same tiles the top-down view draws, at the same
hour.

The texture audit (audit_textures.py) asks *which* tile is where; this one asks whether the 3D view draws it as
bright: the 3D pass must keep the top-down view's colours — the level's ambient, the lamps, the art itself — and
the sun is only allowed to shape that light, not to dim the picture. Two views of the same cells at the same hour
are compared pixel for pixel over the middle of the frame:

  * the game's own top-down frame (`REG2_2D_SELFTEST` + `REG2_2D_SHOT`): the tiles as the original draws them,
  * the 3D view straight from above at the height the game's projection asks for (`REG2_3D_TOPDOWN3D` +
    `REG2_3D_TOPDOWNDIST`), with sprites standing in for models, taken through `REG2_3D_FULLSHOT`.

    python3 tools/audit/audit_colour.py --step 32 --hour 18 --out /tmp/coloraudit

Output: report.csv (x, y, the two means and their ratio per channel) and the mean over the stops, which is the
number to hold near 1.00: a ratio below 1 is the 3D view drawing the level darker than the original.
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import _gamedata
import argparse
import os
import re
import subprocess
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import audit_textures as audit  # the stops, the camera height and the crop maths are the texture audit's

def run_2d(args, cell, out, index):
    """One stop of the game's own top-down view, in its own process: the logical frame, no HUD."""
    waypoints = os.path.join(out, "stop201.txt")
    with open(waypoints, "w", encoding="utf-8") as handle:
        handle.write("%d %d %.1f %d\n" % (cell[0], cell[1], args.z, args.frames))
    base = os.path.join(out, "top2d_%04d.png" % index)
    shot = base[:-4] + "_0000.png"
    env = dict(os.environ)
    for key in list(env):
        if key.startswith("REG2_3D_") and key != "REG2_3D_HIDDEN":
            env.pop(key)
    env.update({
        "REG2_3D_HIDDEN": "1",
        "REG2_2D_SELFTEST": waypoints,
        "REG2_2D_SHOT": base,
        "SDL_VIDEODRIVER": "offscreen",
        "SDL_AUDIODRIVER": "dummy",
        "GTA2_NO_MESSAGEBOX": "1",
    })
    result = subprocess.run([args.game], cwd=args.data, env=env, capture_output=True, text=True, timeout=600)
    record = {"shot": shot, "ok": False}
    for line in (result.stderr or "").splitlines():
        match = audit.STOP_RE.search(line)
        if match:
            record.update({
                "x": float(match.group(2)),
                "y": float(match.group(3)),
                "cam_x": float(match.group(6)),
                "cam_y": float(match.group(7)),
                "cam_z": float(match.group(8)),
                "scale": float(match.group(10)),
            })
            record["ok"] = True
    if record["ok"]:
        record["ok"] = os.path.exists(shot)
    return record


def run_3d(args, cell, out, index):
    """The same stop from straight above in the 3D view, one frame, full shot (HUD and all, cropped out below).

    Turn 294: no camera distance is passed. REG2_3D_TOPDOWN3D without REG2_3D_TOPDOWNDIST puts the 3D camera where
    the game's own top-down camera is (CurrentTopDownPose in frame3d.cpp: mCurPos.mZ + 8 cells above the ground and
    the focal mScreenScale.x), so the 3D frame of the stop is the game's own frame of it, the resolution apart —
    the same ground scale and the same wall lean."""
    waypoints = os.path.join(out, "stop301.txt")
    with open(waypoints, "w", encoding="utf-8") as handle:
        handle.write("%d %d %.1f %d\n" % (cell[0], cell[1], args.z, args.frames))
    shot = os.path.join(out, "shot3d_%04d.png" % index)
    env = dict(os.environ)
    for key in list(env):
        if key.startswith("REG2_3D_") and key != "REG2_3D_HIDDEN":
            env.pop(key)
    env.update({
        "REG2_3D_TPP": "1",
        "REG2_3D_TOPDOWN3D": "1",
        "REG2_3D_HIDDEN": "1",
        "REG2_3D_NOKEY": "1",
        "REG2_3D_HOUR": args.hour,
        "REG2_3D_SELFTEST": waypoints,
        "REG2_3D_FULLSHOT": shot,
        "REG2_3D_FULLSHOT_FRAME": str(max(0, args.frames - 2)),
        "REG2_3D_MAXFRAMES": str(args.frames),
        "REG2_3D_COORDS": "0",
        "SDL_VIDEODRIVER": "offscreen",
        "SDL_AUDIODRIVER": "dummy",
        "GTA2_NO_MESSAGEBOX": "1",
    })
    env.pop("REG2_2D_SELFTEST", None)
    # --set NAME=VALUE: any switch the 3D side of the audit should carry (a shading constant being tuned).
    for name, value in (item.split("=", 1) for item in args.set or []):
        env[name] = value
    subprocess.run([args.game], cwd=args.data, env=env, capture_output=True, text=True, timeout=1800)
    return shot if os.path.exists(shot) else None


def matched_means(shot3d, shot2d):
    """Mean RGB of the same cells in both frames, and how well those cells match.

    The two crops are put on each other by the texture audit's own search (audit.compare): the 3D view is straight
    over the character but the game's camera is not always centred on the feet, and a few tenths of a cell is
    enough to average a wall into a road. `score` is the correlation of the matched crops: a stop the game moved
    the character out of correlates with nothing and says nothing about brightness."""
    image3 = Image.open(shot3d)
    image2 = Image.open(shot2d)
    score, zoom, box3, box2 = audit.compare(shot3d, shot2d)
    rgb3 = np.asarray(audit.square_crop(image3, *box3).convert("RGB"), dtype=np.float32).reshape(-1, 3).mean(axis=0)
    rgb2 = np.asarray(audit.square_crop(image2, *box2).convert("RGB"), dtype=np.float32).reshape(-1, 3).mean(axis=0)
    luma3 = float((rgb3 @ np.array([0.299, 0.587, 0.114], dtype=np.float32)))
    luma2 = float((rgb2 @ np.array([0.299, 0.587, 0.114], dtype=np.float32)))
    return rgb2, rgb3, luma2, luma3, score


def main():
    parser = argparse.ArgumentParser(description="Compare the colour of the 3D view with the game's top-down view.")
    parser.add_argument("--game", default="../release/release-linux/reG23D", help="the game binary")
    parser.add_argument("--data", default=None, help="game folder (default: $GTA2_DIR, $RECOMPLAUNCHER_DATA or the per-user reG2 folder)")
    parser.add_argument("--step", type=int, default=32, help="cells between stops when no --cells are given")
    parser.add_argument("--cells", nargs="*", default=None, help="explicit stops as x,y (overrides --step)")
    parser.add_argument("--frames", type=int, default=30, help="frames per stop")
    parser.add_argument("--z", type=float, default=2.0, help="waypoint height")
    parser.add_argument("--hour", default="18", help="the 3D view's hour (the game starts at 18:00)")
    parser.add_argument("--out", default="/tmp/coloraudit", help="folder for the frames and the report")
    parser.add_argument("--keep", action="store_true", help="keep the frames of the stops")
    parser.add_argument("--align", type=float, default=0.45,
                        help="lowest correlation of the two matched crops a stop is averaged over")
    parser.add_argument("--set", action="append", metavar="NAME=VALUE",
                        help="extra environment for the 3D run (a switch being tuned), repeatable")
    args = parser.parse_args()
    args.data = _gamedata.game_dir(args.data)
    if not os.path.isdir(args.data):
        parser.error("game folder not found: %s (set GTA2_DIR or RECOMPLAUNCHER_DATA, or pass --data)" % args.data)
    os.makedirs(args.out, exist_ok=True)

    if args.cells:
        cells = []
        for text in args.cells:
            x, y = text.split(",")
            cells.append((int(x), int(y)))
    else:
        cells = audit.open_cells(args, args.step)
        if not cells:
            print("no open cells found")
            return 1

    rows = []
    for index, cell in enumerate(cells):
        two = run_2d(args, cell, args.out, index)
        if not two["ok"]:
            print("stop %d at %d,%d: the game did not settle there" % (index, cell[0], cell[1]))
            continue
        three = run_3d(args, cell, args.out, index)
        if not three:
            print("stop %d at %d,%d: no 3D frame" % (index, cell[0], cell[1]))
            continue
        rgb2, rgb3, luma2, luma3, align = matched_means(three, two["shot"])
        ratio = rgb3 / np.maximum(rgb2, 1e-3)
        rows.append({
            "x": cell[0],
            "y": cell[1],
            "rgb2": rgb2,
            "rgb3": rgb3,
            "ratio": ratio,
            "align": align,
            "luma_ratio": float(luma3 / max(luma2, 1e-3)),
            "three": three,
            "two": two["shot"],
        })
        print("cell %3d,%3d  2D %5.1f %5.1f %5.1f   3D %5.1f %5.1f %5.1f   ratio %.2f %.2f %.2f  (luma %.2f, match %.2f)"
              % (cell[0], cell[1], rgb2[0], rgb2[1], rgb2[2], rgb3[0], rgb3[1], rgb3[2],
                 ratio[0], ratio[1], ratio[2], rows[-1]["luma_ratio"], align))
        if not args.keep:
            os.remove(two["shot"])
            os.remove(three)

    if not rows:
        print("nothing compared")
        return 1
    # A stop where the game put its camera somewhere else (a body pushed out of a cell it cannot stand in) shows a
    # different place in the two views: it correlates with nothing and must not steer the brightness average.
    aligned = [row for row in rows if row["align"] >= args.align]
    if len(aligned) < len(rows):
        print("%d of %d stops did not line up (match < %.2f) and are left out of the means"
              % (len(rows) - len(aligned), len(rows), args.align))
    rows = aligned or rows
    mean2 = np.mean([row["rgb2"] for row in rows], axis=0)
    mean3 = np.mean([row["rgb3"] for row in rows], axis=0)
    ratio = mean3 / np.maximum(mean2, 1e-3)
    luma_ratio = float(np.mean([row["luma_ratio"] for row in rows]))
    print("\n%d stops: 2D mean %5.1f %5.1f %5.1f   3D mean %5.1f %5.1f %5.1f   ratio %.2f %.2f %.2f"
          % (len(rows), mean2[0], mean2[1], mean2[2], mean3[0], mean3[1], mean3[2], ratio[0], ratio[1], ratio[2]))
    print("brightness ratio 3D/2D: mean %.2f, per-stop mean %.2f  (1.00 = the 3D view draws the level as bright)"
          % (float(ratio.mean()), luma_ratio))
    with open(os.path.join(args.out, "report.csv"), "w", encoding="utf-8") as handle:
        handle.write("x,y,r2d,g2d,b2d,r3d,g3d,b3d,ratio_r,ratio_g,ratio_b,luma_ratio,align\n")
        for row in rows:
            handle.write("%d,%d,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.3f,%.3f,%.3f,%.3f,%.3f\n"
                         % (row["x"], row["y"], row["rgb2"][0], row["rgb2"][1], row["rgb2"][2],
                            row["rgb3"][0], row["rgb3"][1], row["rgb3"][2],
                            row["ratio"][0], row["ratio"][1], row["ratio"][2], row["luma_ratio"],
                            row["align"]))
    print("report: %s/report.csv" % args.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
