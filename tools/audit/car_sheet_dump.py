#!/usr/bin/env python3
"""Dump the runtime car livery sheet of every car model, for the model viewer (`tools/models/modelviewer.py`).

The sheet texture the 3D cars are painted with does not exist until the game runs: `BuildCarSheet`
(models3d_draw.cpp) builds it per sprite, from that sprite's livery scan. `REG2_3D_CARSHEETDBG=1` makes the game
write that texture out (`/tmp/carsheet_NNN_WxH.rgba`: "RGBA", width, height as uint32 LE, then width*height uint32
pixels 0xAABBGGRR). This tool starts the game on the model test stand (`REG2_3D_TESTMODEL=1`, `REG2_3D_TESTCAR`,
`REG2_3D_TESTSKIN`), one car per run, and stores the first sheet it writes under `<out>/livery_<sprite>.rgba` — the
name the model viewer looks up by the car's sprite index (the car spec's `sprite`), so a car selected in the viewer
wears its own livery.

    python3 tools/audit/car_sheet_dump.py --out /tmp/reg2-livery              # all 83 cars
    python3 tools/audit/car_sheet_dump.py --out /tmp/reg2-livery --cars 0,56  # a few
    python3 tools/audit/car_sheet_dump.py --out /tmp/reg2-livery --skip-existing

The sheet is dumped at a fixed 16x upload scale (`--scale`, 1..16): the game would otherwise pick a tier from the car's
size on screen at the test stand's camera, and a long bus came out at 4x.

Then: `python3 tools/models/modelviewer.py --livery /tmp/reg2-livery`
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)
import _gamedata
import argparse
import glob
import json
import os
import re
import shutil
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SHEET_DIR = "/tmp"  # where REG2_3D_CARSHEETDBG writes carsheet_NNN_WxH.rgba


def car_specs(specs_root):
    """[(car number, name, sprite index)] for every car spec that names its sprite."""
    folder = os.path.join(specs_root, "cars")
    out = []
    for path in sorted(glob.glob(os.path.join(folder, "car_spec_*.json"))):
        number = os.path.basename(path)[len("car_spec_"):-len(".json")]
        try:
            with open(path, "r", encoding="utf-8") as handle:
                spec = json.load(handle)
        except (OSError, ValueError):
            continue
        sprite = spec.get("sprite")
        if sprite is None or not number.isdigit():
            continue
        out.append((int(number), spec.get("name") or ("car_" + number), int(sprite)))
    return out


def find_game(explicit):
    if explicit:
        return os.path.abspath(explicit)
    for rel in (("release", "release-linux", "reG23D"), ("release", "release-windows", "reG23D.exe")):
        path = os.path.join(ROOT, *rel)
        if os.path.isfile(path):
            return path
    raise SystemExit("No game binary under release/release-linux or release/release-windows; pass --game <binary>")


def game_folder(explicit):
    """Where the game is started from: the test folder beside the per-user one when it exists (its own registry has
    skip_frontend), else the per-user reG2 folder."""
    if explicit:
        return os.path.abspath(explicit)
    base = _gamedata.game_dir()
    test = os.path.join(base, "test")
    return test if os.path.isdir(test) else base


SHEET_LINE_RE = re.compile(r"\[carsheet\] (0x[0-9a-f]+) (\d+)x(\d+) scale (\d+) .*src (\d+)x(\d+).*-> (\S+\.rgba)")


def dump_one(binary, folder, out_path, timeout):
    """Run the game once on the test stand and store the test car's largest sheet. Returns the source file or None.

    Every sprite on screen gets its sheet built twice — first at the 4x fallback, then at the tier (16x asked here) —
    and the city's own cars build theirs as well. The test car is the first sheet built (its `[carsheet]` line is the
    first in the log); its key pointer identifies its later, larger builds.
    """
    for stale in glob.glob(os.path.join(SHEET_DIR, "carsheet_*.rgba")):
        try:
            os.remove(stale)
        except OSError:
            pass
    env = dict(os.environ)
    env.update({
        "SDL_AUDIODRIVER": "dummy", "GTA2_NO_MESSAGEBOX": "1", "REG2_3D_HIDDEN": "1", "REG2_3D_NOKEY": "1",
        "REG2_3D_TESTMODEL": "1", "REG2_3D_TESTCAR": str(dump_one.car), "REG2_3D_TESTSKIN": str(dump_one.sprite),
        "REG2_3D_CARSHEETDBG": "1", "REG2_3D_CARTEXSCALE": str(dump_one.scale),
    })
    log_path = out_path + ".log"
    log = open(log_path, "wb")
    proc = subprocess.Popen([binary], cwd=folder, env=env, stdout=log, stderr=subprocess.STDOUT)
    picked = None
    try:
        deadline = time.time() + timeout
        key = None
        while time.time() < deadline and proc.poll() is None:
            time.sleep(0.25)
            try:
                with open(log_path, "r", encoding="utf-8", errors="replace") as handle:
                    text = handle.read()
            except OSError:
                continue
            hits = [m for m in SHEET_LINE_RE.finditer(text) if os.path.isfile(m.group(7))]
            if not hits:
                continue
            # The first sheet built is the test car's; take its largest build (the 4x pass is followed by the tier).
            key = hits[0].group(1)
            time.sleep(0.8)
            with open(log_path, "r", encoding="utf-8", errors="replace") as handle:
                text = handle.read()
            hits = [m for m in SHEET_LINE_RE.finditer(text) if os.path.isfile(m.group(7)) and m.group(1) == key]
            if hits:
                best = max(hits, key=lambda m: int(m.group(2)) * int(m.group(3)))
                picked = best.group(7)
            break
        if picked:
            shutil.copyfile(picked, out_path)
    finally:
        try:
            proc.terminate()
            proc.wait(timeout=5)
        except Exception:
            try:
                proc.kill()
            except Exception:
                pass
        log.close()
    return picked


def main():
    parser = argparse.ArgumentParser(description="Dump the runtime car livery sheets for the model viewer")
    parser.add_argument("--out", default="", help="folder for the livery_<sprite>.rgba sheets (default /tmp/reg2-livery)")
    parser.add_argument("--specs", default=os.path.join(ROOT, "assets", "specs"), help="folder of the car specs")
    parser.add_argument("--game", default="", help="the game binary (default release/release-linux/reG23D)")
    parser.add_argument("--data", default="", help="the game folder to start the game from (default the test folder)")
    parser.add_argument("--cars", default="", help="comma separated car numbers (default every car)")
    parser.add_argument("--skip-existing", action="store_true", help="keep sheets that are already there")
    parser.add_argument("--timeout", type=float, default=40.0, help="seconds to wait for one car's sheet")
    parser.add_argument("--scale", type=int, default=16, help="the sheet upload scale to ask for (1..16, default 16)")
    args = parser.parse_args()

    out = os.path.abspath(args.out) if args.out else "/tmp/reg2-livery"
    os.makedirs(out, exist_ok=True)
    binary = find_game(args.game)
    folder = game_folder(args.data)
    specs = {number: (name, sprite) for number, name, sprite in car_specs(args.specs)}
    cars = [int(x) for x in args.cars.split(",") if x.strip()] if args.cars else sorted(specs)
    print("reG2-3D livery sheets: %d cars -> %s" % (len(cars), out))
    print("Binary: %s" % binary)
    print("Game folder: %s" % folder)
    done = 0
    for number in cars:
        if number not in specs:
            print("  car %3d: no spec" % number)
            continue
        name, sprite = specs[number]
        target = os.path.join(out, "livery_%d.rgba" % sprite)
        if args.skip_existing and os.path.isfile(target):
            done += 1
            continue
        dump_one.car, dump_one.sprite, dump_one.scale = number, sprite, max(1, min(16, args.scale))
        started = time.time()
        found = dump_one(binary, folder, target, args.timeout)
        if found:
            done += 1
            print("  car %3d %-22s sprite %3d -> %s (%.1f s)" % (number, name, sprite, os.path.basename(target),
                                                               time.time() - started))
            try:
                os.remove(target + ".log")
            except OSError:
                pass
        else:
            print("  car %3d %-22s sprite %3d: NO SHEET in %.0f s (see %s.log)" %
                  (number, name, sprite, args.timeout, os.path.basename(target)))
        sys.stdout.flush()
    print("Done: %d of %d sheets in %s" % (done, len(cars), out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
