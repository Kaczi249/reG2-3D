"""Texture audit: the same cells, seen from straight above in the 3D view and in the game's own top-down view.

The map and its tiles are taken as correct. What this looks for is where the 3D pass puts a tile on the wrong face,
turns it the wrong way, or shows the wrong tile altogether.

How the two pictures are made the same picture:

  * The 3D view is put straight over the character with a locked camera (`REG2_3D_TOPDOWN3D` + `REG2_3D_TOPDOWNDIST`)
    whose height follows from the zoom the game itself drew with, so one cell is as many pixels in both.
  * The game is walked through the same stops in its own top-down view (`REG2_2D_SELFTEST` + `REG2_2D_SHOT`), one
    process per stop: a character dropped somewhere new can be picked up by the mission script, and after that the
    frame on screen is a briefing picture rather than the map. One stop per run, and the run reports where the game
    actually put the character and where its camera ended up, so a stop that moved is dropped instead of compared.
  * What is left between the two pictures is a small offset — the game's view is not always centred on the
    character's feet — which the comparison searches over, with a small zoom.

    python3 tools/audit/audit_textures.py --step 32 --out /tmp/texaudit

Output: report.csv (x, y, score, zoom, shift, shots) and pair_<n>_<x>_<y>.png side-by-side crops for the worst stops.
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import _gamedata
import argparse
import math
import os
import re
import subprocess
import sys

import numpy as np
from PIL import Image

# The 3D camera's vertical field of view (frame3d.cpp, kFieldOfView) and its focus height above the feet
# (kFocusHeight): the two numbers that turn "one cell is this many pixels" into a camera height.
FIELD_OF_VIEW = 1.05
FOCUS_HEIGHT = 0.37
# The game's own projection (Camera::ProjectWorldToScreen_4B90E0): a cell is `mScreenScale.x / ((8 - z) + camZ)`
# pixels wide at height z.
PROJECT_NEAR = 8.0
# The camera height comes from the game's own projection, so the two pictures already agree about the size of a
# cell: the search only has to cover the little that is left (the 3D ground sits a kerb's depth lower on the road,
# and the game's camera is not always exactly over the character's feet).
ZOOM_RANGE = (0.97, 0.98, 0.99, 1.00, 1.01, 1.02, 1.03)
# A stop whose picture has no structure in it (a road, a rooftop) cannot say anything about textures: the best
# match is noise at any zoom. Such a stop is reported but left out of the ranking.
MIN_STRUCTURE = 10.0

STOP_RE = re.compile(r"\[topdown-audit\] stop (\d+) at (-?[\d.]+) (-?[\d.]+) wanted (-?[\d.]+) (-?[\d.]+) "
                     r"cam (-?[\d.]+) (-?[\d.]+) z (-?[\d.]+) zoom (-?[\d.]+) scale (-?[\d.]+)")


def open_cells(args, step):
    """The cells with ground at the character's level and nothing above it: a picture from straight above a
    character standing indoors is the roof, while the game's own view of the same spot is the room."""
    env = dict(os.environ)
    env.update({
        "REG2_3D_TPP": "1",
        "REG2_3D_HIDDEN": "1",
        "REG2_3D_NOKEY": "1",
        "REG2_3D_OPENSTEP": str(step),
        "REG2_3D_MAXFRAMES": "8",
        "SDL_AUDIODRIVER": "dummy",
        "GTA2_NO_MESSAGEBOX": "1",
    })
    result = subprocess.run([args.game], cwd=args.data, env=env, capture_output=True, text=True, timeout=600)
    cells = []
    for line in (result.stderr or "").splitlines():
        if line.startswith("[opencell] "):
            parts = line.split()
            if len(parts) == 3 and parts[1].isdigit():
                cells.append((int(parts[1]), int(parts[2])))
    return cells


def run_2d_stop(args, cell, index, out):
    """One stop of the game's own top-down view, in its own process."""
    waypoints = os.path.join(out, "stop.txt")
    with open(waypoints, "w", encoding="utf-8") as handle:
        handle.write("%d %d %.1f %d\n" % (cell[0], cell[1], args.z, args.frames))
    # The game numbers its own shots by the stop it is on ("base_0000.png"), so the base carries the stop's number
    # and the file that comes back has the count appended to it.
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
        "SDL_AUDIODRIVER": "dummy",
        "GTA2_NO_MESSAGEBOX": "1",
    })
    result = subprocess.run([args.game], cwd=args.data, env=env, capture_output=True, text=True, timeout=600)
    record = {"x": cell[0], "y": cell[1], "shot": shot, "ok": False}
    for line in (result.stderr or "").splitlines():
        match = STOP_RE.search(line)
        if match:
            record.update({
                "found_x": float(match.group(2)),
                "found_y": float(match.group(3)),
                "cam_x": float(match.group(6)),
                "cam_y": float(match.group(7)),
                "cam_z": float(match.group(8)),
                "zoom": float(match.group(9)),
                "scale": float(match.group(10)),
            })
            record["ok"] = True
    if record["ok"]:
        drift = max(abs(record["found_x"] - cell[0]), abs(record["found_y"] - cell[1]))
        far = max(abs(record["cam_x"] - cell[0]), abs(record["cam_y"] - cell[1]))
        record["ok"] = drift < 0.35 and far < 0.2 and os.path.exists(shot)
    return record


def pixels_per_cell(record, z):
    return record["scale"] / ((PROJECT_NEAR - z) + record["cam_z"])


def distance_for_pixels(pixels, height):
    """The 3D camera height above the feet that draws one cell in `pixels` pixels."""
    above = (height * 0.5) / (math.tan(FIELD_OF_VIEW * 0.5) * pixels)
    return above - FOCUS_HEIGHT


def run_3d(args, cells, distance, out):
    waypoints = os.path.join(out, "waypoints.txt")
    with open(waypoints, "w", encoding="utf-8") as handle:
        for x, y in cells:
            handle.write("%d %d %.1f %d\n" % (x, y, args.z, args.frames))
    env = dict(os.environ)
    env.update({
        "REG2_3D_TPP": "1",
        "REG2_3D_TOPDOWN3D": "1",
        "REG2_3D_TOPDOWNDIST": "%.3f" % distance,
        "REG2_3D_HIDDEN": "1",
        "REG2_3D_NOKEY": "1",
        "REG2_3D_HOUR": args.hour,
        "REG2_3D_SELFTEST": waypoints,
        "REG2_3D_FULLSHOT": os.path.join(out, "shot3d.png"),
        "REG2_3D_FULLSHOT_EVERY": str(args.frames),
        "REG2_3D_FULLSHOT_FRAME": str(max(0, args.frames - 2)),
        "SDL_AUDIODRIVER": "dummy",
        "GTA2_NO_MESSAGEBOX": "1",
    })
    env.pop("REG2_2D_SELFTEST", None)
    result = subprocess.run([args.game], cwd=args.data, env=env, capture_output=True, text=True, timeout=1800)
    with open(os.path.join(out, "run3d.log"), "w", encoding="utf-8") as handle:
        handle.write(result.stderr or "")


def square_crop(image, fraction, offset=(0.0, 0.0)):
    """A square crop about the middle of the frame; `fraction` and `offset` are of the shorter side, so the same
    numbers mean the same cells in a 2560x1440 frame and in a 1280x720 one."""
    w, h = image.size
    base = min(w, h)
    half = base * fraction * 0.5
    cx = w * 0.5 + offset[0] * base
    cy = h * 0.5 + offset[1] * base
    return image.crop((cx - half, cy - half, cx + half, cy + half))


def normalised(pixels):
    a = pixels - pixels.mean()
    norm = float(np.sqrt((a * a).sum())) or 1.0
    return a / norm


# The frame the comparison cuts out of the 3D picture, as a fraction of its shorter side.
CROP = 0.30


def structure(shot2d):
    """How much there is to compare: the spread of the game's own picture around the middle, after the grain of both
    pictures has been averaged away by the downscale. A bare road is a couple of shades and cannot tell two tiles
    apart."""
    grey = Image.open(shot2d).convert("L")
    crop = np.asarray(square_crop(grey, CROP).resize((96, 96), Image.BILINEAR), dtype=np.float32)
    return float(crop.std())


def compare(shot3d, shot2d, size=96, window_size=128, scales=ZOOM_RANGE):
    """Best normalised correlation of the 3D crop against the game's crop, over a small zoom and offset.

    The 3D template is always the same square. What the search changes is how much of the game's picture the
    matching window spans: `zoom` is how much wider a cell is drawn there than in the 3D view, so a zoom of 1.03
    means the 3D camera is 3% too high and the views will not line up until it is brought down. Both boxes are
    returned so the pair picture can cut the same cells out of both frames."""
    grey3d = Image.open(shot3d).convert("L")
    grey2d = Image.open(shot2d).convert("L")
    small = normalised(np.asarray(square_crop(grey3d, CROP).resize((size, size), Image.BILINEAR), dtype=np.float32))
    best = (-1.0, 1.0, 0, 0, CROP)
    for zoom in scales:
        # The window in the game's picture spans `zoom` times the fraction the template spans in the 3D one, plus
        # the room the offset needs: a template-sized window inside a larger one.
        span = CROP * zoom * window_size / size
        big = normalised(np.asarray(square_crop(grey2d, span).resize((window_size, window_size), Image.BILINEAR),
                                    dtype=np.float32))
        windows = np.lib.stride_tricks.sliding_window_view(big, (size, size))
        step = window_size - size + 1
        for dy in range(0, step, 2):
            for dx in range(0, step, 2):
                score = float((windows[dy, dx] * small).sum())
                if score > best[0]:
                    best = (score, zoom, dx, dy, span)
    score, zoom, dx, dy, span = best
    # Where the matched window sits in the game's picture, in the same units the crops use.
    middle = (window_size - size) * 0.5
    shift = ((dx - middle) / window_size * span, (dy - middle) / window_size * span)
    return score, zoom, (CROP, (0.0, 0.0)), (span * size / window_size, shift)


def main():
    parser = argparse.ArgumentParser(description="Compare the 3D top-down view with the game's own at the same cells.")
    parser.add_argument("--game", default="../release/release-linux/reG23D", help="the game binary")
    parser.add_argument("--data", default=None, help="game folder (default: $GTA2_DIR, $RECOMPLAUNCHER_DATA or the per-user reG2 folder)")
    parser.add_argument("--step", type=int, default=32, help="cells between stops")
    parser.add_argument("--frames", type=int, default=30, help="frames per stop")
    parser.add_argument("--z", type=float, default=2.0, help="waypoint height")
    parser.add_argument("--hour", default="18", help="the 3D view's hour (the game starts at 18:00)")
    parser.add_argument("--out", default="/tmp/texaudit", help="folder for the frames and the report")
    parser.add_argument("--worst", type=int, default=8, help="how many suspicious stops to save side by side")
    parser.add_argument("--keep", action="store_true", help="keep every frame, not only the worst")
    args = parser.parse_args()
    args.data = _gamedata.game_dir(args.data)
    if not os.path.isdir(args.data):
        parser.error("game folder not found: %s (set GTA2_DIR or RECOMPLAUNCHER_DATA, or pass --data)" % args.data)

    os.makedirs(args.out, exist_ok=True)
    for name in os.listdir(args.out):
        if name.endswith(".png") or name.endswith(".csv") or name.endswith(".log"):
            os.remove(os.path.join(args.out, name))

    cells = open_cells(args, args.step)
    if not cells:
        print("no open cells at step %d" % args.step, file=sys.stderr)
        return 1
    print("%d candidate cells" % len(cells))

    stops = []
    for index, cell in enumerate(cells):
        record = run_2d_stop(args, cell, index, args.out)
        stops.append(record)
        print("  2D stop %2d  %3d,%3d  %s" % (index, cell[0], cell[1],
                                              "ok" if record["ok"] else "dropped (the game moved it or the camera is not on it)"))
        sys.stdout.flush()

    good = [record for record in stops if record["ok"]]
    if not good:
        print("no usable stops", file=sys.stderr)
        return 1
    height = Image.open(good[0]["shot"]).size[1]
    pixels = pixels_per_cell(good[0], args.z)
    distance = distance_for_pixels(pixels, height)
    print("the game draws a cell in %.1f pixels (scale %.1f at camera z %.2f): 3D camera %.3f above the feet"
          % (pixels, good[0]["scale"], good[0]["cam_z"], distance))

    run_3d(args, [(record["x"], record["y"]) for record in good], distance, args.out)
    shots3d = sorted(f for f in os.listdir(args.out) if f.startswith("shot3d_") and f.endswith(".png"))
    print("%d 3D shots for %d stops" % (len(shots3d), len(good)))
    count = min(len(shots3d), len(good))
    rows = []
    for index in range(count):
        record = good[index]
        shot3d = os.path.join(args.out, shots3d[index])
        score, scale, box3d, box2d = compare(shot3d, record["shot"])
        rows.append((record["x"], record["y"], score, scale, box3d, box2d, shot3d, record["shot"],
                     structure(record["shot"])))

    with open(os.path.join(args.out, "report.csv"), "w", encoding="utf-8") as handle:
        handle.write("x,y,score,zoom,shift_x_cells,shift_y_cells,structure,shot3d,shot2d\n")
        cells = height / pixels
        for x, y, score, scale, _, box2d, shot3d, shot2d, spread in rows:
            handle.write("%d,%d,%.4f,%.2f,%.2f,%.2f,%.1f,%s,%s\n"
                         % (x, y, score, scale, box2d[1][0] * cells, box2d[1][1] * cells, spread, shot3d, shot2d))

    # Where the two views line up: the richest stop says it best. The height the 3D camera got comes from the game's
    # own projection, so this is the check that it did — a zoom or an offset that is not ~0 here means the camera is
    # at the wrong height or over the wrong place, and no stop below can be read as a texture difference.
    richest = max(rows, key=lambda row: row[8])
    x, y, score, scale, _, box2d, _, _, spread = richest
    print("alignment: cell %d,%d (structure %.0f) matches at score %.3f, zoom %.2f, offset %+.2f %+.2f cells"
          % (x, y, spread, score, scale, box2d[1][0] * height / pixels, box2d[1][1] * height / pixels))
    if abs(scale - 1.0) > 0.03:
        print("  WARNING: the views disagree about the size of a cell by %.0f%% — check the 3D camera height"
              % (abs(scale - 1.0) * 100))
    empty = [row for row in rows if row[8] < MIN_STRUCTURE]
    ranked = [row for row in rows if row[8] >= MIN_STRUCTURE]
    print("%d of %d stops had nothing to compare (flat picture)" % (len(empty), len(rows)))
    worst = sorted(ranked, key=lambda row: row[2])[:args.worst]
    print("lowest scores (a stop where the two views disagree most):")
    for x, y, score, scale, _, box2d, _, _, _ in worst:
        print("  cell %3d,%3d  score %.3f  zoom %.2f  view off by %+.2f %+.2f cells"
              % (x, y, score, scale, box2d[1][0] * height / pixels, box2d[1][1] * height / pixels))
    width = 900
    for index, (x, y, score, scale, box3d, box2d, shot3d, shot2d, _) in enumerate(worst):
        left = square_crop(Image.open(shot3d).convert("RGB"), *box3d).resize((width, width), Image.BILINEAR)
        right = square_crop(Image.open(shot2d).convert("RGB"), *box2d).resize((width, width), Image.BILINEAR)
        sheet = Image.new("RGB", (width * 2, width))
        sheet.paste(left, (0, 0))
        sheet.paste(right, (width, 0))
        sheet.save(os.path.join(args.out, "pair_%02d_%d_%d.png" % (index, x, y)))
    if not args.keep:
        for record in good[:count]:
            os.remove(record["shot"])
    print("report: %s/report.csv" % args.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
