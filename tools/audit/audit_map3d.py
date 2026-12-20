"""Map-wide audit of the 3D view: every few cells the camera is put down, a frame is rendered and the pixels are
counted for the two signatures of a hole — the magenta of REG2_3D_HOLEVIEW (the sky below the horizon, which is
what the camera sees when a face is missing) and near-black (the void floor).

It rides on what the port already has: REG2_3D_SELFTEST teleports the player through a file of waypoints and
REG2_3D_FULLSHOT_EVERY writes one frame per waypoint. This script generates the waypoints, runs the binary headless,
and turns the pictures into a table of coordinates, so a hole can be looked up by its cell instead of hunted for by
driving around.

    python3 tools/audit/audit_map3d.py --step 32 --frames 5 --out /tmp/audit3d

Output: report.csv (x, y, magenta, dark, shot) and a summary of the worst cells on stdout.
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import _gamedata
import argparse
import os
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser(description="Render the whole map in the 3D view and count hole pixels.")
    parser.add_argument("--game", default="../release/release-linux/reG23D", help="the game binary")
    parser.add_argument("--data", default=None, help="game folder (default: $GTA2_DIR, $RECOMPLAUNCHER_DATA or the per-user reG2 folder)")
    parser.add_argument("--step", type=int, default=32, help="cells between stops")
    parser.add_argument("--frames", type=int, default=5, help="frames per stop")
    parser.add_argument("--out", default="/tmp/audit3d", help="folder for the frames and the report")
    parser.add_argument("--hour", default="12")
    parser.add_argument("--keep", action="store_true", help="keep the PNGs (they are deleted by default)")
    args = parser.parse_args()
    args.data = _gamedata.game_dir(args.data)
    if not os.path.isdir(args.data):
        parser.error("game folder not found: %s (set GTA2_DIR or RECOMPLAUNCHER_DATA, or pass --data)" % args.data)

    os.makedirs(args.out, exist_ok=True)
    for name in os.listdir(args.out):
        if name.endswith(".png") or name.endswith(".csv"):
            os.remove(os.path.join(args.out, name))

    stops = []
    for y in range(args.step // 2, 256, args.step):
        for x in range(args.step // 2, 256, args.step):
            stops.append((x, y))
    waypoints = os.path.join(args.out, "waypoints.txt")
    with open(waypoints, "w", encoding="utf-8") as handle:
        for x, y in stops:
            handle.write("%d %d 1.5 %d\n" % (x, y, args.frames))

    env = dict(os.environ)
    env.update({
        "REG2_3D_TPP": "1",
        "REG2_3D_HIDDEN": "1",
        "REG2_3D_NOKEY": "1",
        "REG2_3D_HOLEVIEW": "1",
        "REG2_3D_HOUR": args.hour,
        "REG2_3D_SELFTEST": waypoints,
        "REG2_3D_FULLSHOT": os.path.join(args.out, "shot.png"),
        "REG2_3D_FULLSHOT_EVERY": str(args.frames),
        # The first shot lands on the last frame of the first waypoint, then one per waypoint.
        "REG2_3D_FULLSHOT_FRAME": str(max(0, args.frames - 2)),
        "SDL_AUDIODRIVER": "dummy",
        "GTA2_NO_MESSAGEBOX": "1",
    })
    print("running %s over %d stops (%d frames each)" % (args.game, len(stops), args.frames))
    log = open(os.path.join(args.out, "run.log"), "w", encoding="utf-8")
    subprocess.run([args.game], cwd=args.data, env=env, stdout=log, stderr=subprocess.STDOUT,
                   timeout=max(600, len(stops) * args.frames // 2))
    log.close()

    try:
        from PIL import Image
    except ImportError:
        print("PIL is needed to read the frames", file=sys.stderr)
        return 1
    shots = sorted((f for f in os.listdir(args.out) if f.startswith("shot_") and f.endswith(".png")),
                   key=lambda n: int(n.split("_")[1].split(".")[0]))
    rows = []
    for index, name in enumerate(shots):
        if index >= len(stops):
            break
        image = Image.open(os.path.join(args.out, name)).convert("RGB").resize((320, 180))
        # Only the middle band of the frame: the void below the horizon (the map's own edge, water, the sky) always
        # fills the bottom, and counting it hid the holes that matter — a magenta patch in the middle of the picture.
        image = image.crop((60, 40, 260, 120))
        magenta = 0
        dark = 0
        for r, g, b in image.getdata():
            if r > 200 and g < 90 and b > 200:
                magenta += 1
            elif r < 14 and g < 14 and b < 14:
                dark += 1
        rows.append((stops[index][0], stops[index][1], magenta, dark, name))
        if not args.keep:
            os.remove(os.path.join(args.out, name))

    with open(os.path.join(args.out, "report.csv"), "w", encoding="utf-8") as handle:
        handle.write("x,y,magenta,dark,shot\n")
        for r in rows:
            handle.write("%d,%d,%d,%d,%s\n" % r)
    total = sum(r[2] for r in rows)
    bad = sorted(rows, key=lambda r: -(r[2] + r[3]))[:12]
    print("%d frames, %d magenta px in total; worst stops:" % (len(rows), total))
    for x, y, m, d, n in bad:
        print("  cell %3d,%3d  magenta %5d  dark %5d" % (x, y, m, d))
    print("report: %s/report.csv" % args.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
