#!/usr/bin/env python3
"""Whether the hands hold each gun as hands do: no skin inside the gun, the other hand or its own fingers, no gap, no wrung joint.

It starts hidden, silent games of its own in copies of a game folder, takes each weapon in first person (at the hip and over the
sights) and in a pretended headset, and measures the posed skin itself (`grips write`, port/vr/grip_check.hpp):

    python3 tools/audit/gripcheck.py --game <game folder> [--runtime release/release-linux] [--weapons 0,3] [--views hip,aim,vr]

`deep` is the millimetres (of a real hand) the skin is inside something, `gap` how far a finger or the palm is from everything.
The exit code is 1 when something is past the limits below. With --tune the numbers of one hold are looked for:

    python3 tools/audit/gripcheck.py --game <folder> --weapons 0 --tune REG2_VR_OVERTUNE --start 0.1,0.2,.. --step 0.1,0.1,..

It changes the numbers through the switch of that name, measures every try in all the views and keeps the best one.
"""
import argparse
import concurrent.futures
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gameapi import Game  # noqa: E402

NAMES = {0: "pistol", 1: "smg", 2: "launcher", 3: "shocker", 6: "shotgun", 8: "flamethrower", 9: "silenced smg", 10: "two pistols"}
WELLS = (1, 2, 9)  # the left hand upright round something under the gun
TWO_HANDS = (0, 1, 2, 3, 6, 8, 9)  # the left one is on the gun too; in the headset not on 0 and 3
# Millimetres. Flesh gives: what is pressed against a hard thing is flat there, which a drawn skin shows as being inside it.
DEEP = {"gun": 4.0, "hand": 3.0, "own": 3.0}
GAP = {"palm": 4.0, "index": 8.0, "middle": 3.0, "ring": 3.0, "little": 6.0, "thumb": 4.0}
# Degrees a joint may be from rest in a hold (joint_limits.hpp has what it can do at most).
GUARD = (9.0, 26.0)  # the middle finger from the trigger: nearer it is inside the guard, further the hand hangs low on the grip
PULL = 5.0  # the first finger from the trigger when the gun is on its target
SIZE = {1: 1.2, 9: 1.2, 2: 1.3, 6: 1.1}  # those with a larger grip than a hand's
# The thumb of a hand on a grip: this far out on its own side, its end along the barrel (the cosine) and not hanging down, and the
# palm no higher over the fist than this, or the arm is before the sights.
THUMB = (12.0, 0.45, -0.35)
HIGH = 20.0
# The thumb of that hand closes round it: the end this near to it, past its middle to the other side and no further back than this.
WRAP = (3.0, 0.0, -22.0)
FALL = 0.45  # of the left hand round a magazine or a front grip: how much the forearm falls to the elbow (the sine)
EASY = {"wrist to palm": (-25, 25), "wrist to thumb": (-25, 15), "hand twist": (-35, 35)}


class Run:
    """One game with one view kind."""
    alive = []

    def __init__(self, args, port, headset, env=None):
        self.headset = headset
        self.port = port
        self.folder = tempfile.mkdtemp(prefix="gripcheck_", dir=args.work)
        game = os.path.join(self.folder, "game")
        shutil.copytree(args.game, game, symlinks=True)
        path = os.path.join(game, "gta2_registry.ini")
        text = open(path, encoding="utf-8", errors="replace").read()
        values = {"port_3d_renderer": 0, "port_vr_headset": 1 if headset else 0, "start_mode": 0, "window_width": 640, "window_height": 360,
                  "port_window_width": 640, "port_window_height": 360, "port_vr_carry": 1}
        for key, value in values.items():
            line = "%s = dword:%08x" % (key, value)
            text, found = re.subn(r"(?m)^%s = .*" % key, line, text)
            if not found:
                text = re.sub(r"(?m)^(port_3d_renderer = .*)", r"\1" + "\n" + line, text)
        open(path, "w", encoding="utf-8").write(text)
        settings = dict(os.environ, GTA2_DIR=game, GTA2_NO_SOUND="1", SDL_AUDIODRIVER="dummy", GTA2_NO_MESSAGEBOX="1", REG2_3D_HIDDEN="1",
                        REG2_3D_VULKAN="0", REG2_3D_NOKEY="1", REG2_3D_STARTGUARD="0", REG2_3D_API=str(port), REG2_3D_TIER="full",
                        REG2_3D_WEATHER="clear")
        if headset:
            settings.update(REG2_VR_FAKE="0,0,0,0,0,0", REG2_VR_FAKE_LEFT="10,-15,10,-0.35,-0.42,-0.30",
                            REG2_VR_FAKE_RIGHT="0,0,0,0.14,-0.20,-0.42", REG2_VR_FAKE_KEYS="rg")
        settings.update(env or {})
        self.log = open(os.path.join(self.folder, "log"), "w")
        self.process = subprocess.Popen([os.path.join(os.path.abspath(args.runtime), "reG23D")], cwd=game, env=settings, stdout=self.log, stderr=self.log)
        Run.alive.append(self)
        self.game = None
        for _ in range(400):
            try:
                self.game = Game(port, timeout=30)
                break
            except OSError:
                if self.process.poll() is not None:
                    raise SystemExit("the game ended: see %s" % self.log.name)
                time.sleep(0.1)
        time.sleep(1.5)
        if not headset:
            self.game.tp(100.5, 236.5)
            self.game.view("eye")
            time.sleep(1.0)
        self.game.cmd("grips on")
        self.view = None
        self.weapon = None

    def close(self):
        if self not in Run.alive:
            return
        Run.alive.remove(self)
        try:
            self.game.cmd("quit")
            self.process.wait(6)
        except Exception:  # noqa: BLE001 (it is ours, and it is to end whatever it is doing)
            self.process.kill()
            self.process.wait()
        self.log.close()
        shutil.rmtree(self.folder, ignore_errors=True)

    def take(self, weapon, view):
        if weapon != self.weapon:
            self.game.cmd("weapon %d 90" % weapon)
            self.weapon = weapon
            self.view = None
            time.sleep(1.2)
        if view == self.view:
            return
        if self.headset:
            # A long gun carried in both hands, the left one where it can take hold of it.
            both = weapon in (1, 2, 6, 8, 9)
            left = "10,-15,10,0.09,-0.24,-0.66" if both else ("0,0,0,-0.14,-0.20,-0.42" if weapon == 10 else "10,-15,10,-0.35,-0.42,-0.30")
            self.game.cmd("env REG2_VR_FAKE_LEFT %s" % left)
            self.game.cmd("env REG2_VR_FAKE_KEYS rg")
            time.sleep(0.2)
            self.game.cmd("env REG2_VR_FAKE_KEYS %s" % ("rg lg" if both or weapon == 10 else "rg"))
            time.sleep(0.8)
        else:
            self.game.cmd("mouse 320 180 %s" % ("rdown" if view == "aim" else "rup"))
            time.sleep(0.9)
        self.view = view

    def measure(self, weapon, view):
        self.take(weapon, view)
        path = os.path.join(self.folder, "grips.tsv")
        for attempt in range(200):
            try:
                self.game.cmd("grips write " + path)
                held = next(int(line.split("\t")[1]) for line in open(path, encoding="utf-8") if line.startswith("gun\t"))
                if held == weapon:
                    break
                problem = RuntimeError("asked for weapon %d, the hands have %d" % (weapon, held))
            except RuntimeError as error:  # the hands are not on the gun yet
                problem = error
            if attempt == 199:
                raise problem
            if attempt % 50 == 49:
                self.game.cmd("weapon %d 90" % weapon)
            time.sleep(0.02)
        out = {"in": {}, "gap": {}, "near": {}, "joint": {}, "thumb": {}}
        for line in open(path, encoding="utf-8"):
            row = line.rstrip("\n").split("\t")
            if row[0] == "in":
                out["in"][row[1], row[2], row[3]] = (float(row[6]), int(row[5]), int(row[4]), float(row[7]))
            elif row[0] == "gap":
                out["gap"][row[1], row[2]] = float(row[3])
                out["near"][row[1], row[2]] = float(row[4])
            elif row[0] == "thumb":
                out["thumb"][row[1]] = tuple(float(x) for x in row[2:])
            elif row[0] == "wrap":
                out["wrap"] = tuple(float(x) for x in row[1:])
            elif row[0] == "trigger":
                out["trigger"] = (float(row[1]), float(row[2]))
            elif row[0] == "joint":
                out["joint"][row[1], row[2]] = (float(row[3]), float(row[4]), float(row[5]))
        return out


def holds(weapon, view, side):
    """Whether that hand is on a gun."""
    return side == "R" or weapon == 10 or (weapon in TWO_HANDS and not (view == "vr" and weapon in (0, 3)))


def thumbs(weapon, view, got):
    """-> [(the hand, mm out on the gun's left side, how much its end goes ahead and up, how high the palm is)], the hands on a grip"""
    sides = "LR" if weapon in (0, 3) and view != "vr" else "R"
    return [(side,) + tuple(got["thumb"][side][i] for i in (0, 4, 5, 6)) for side in sides]


def faults(weapon, view, got):
    """-> [(how far past the limit as a share of it, text)]"""
    out = []
    for (side, part, what), (deep, count, _, _) in got["in"].items():
        if holds(weapon, view, side) and deep > DEEP[what] and count > 2:  # one or two are a ray through an edge
            out.append((deep / DEEP[what] - 1, "%s %s %.1f mm in %s (%d points)" % (side, part, deep, {"own": "its own fingers", "hand": "the other arm"}.get(what, "the gun"), count)))
    for (side, part), gap in got["gap"].items():
        if holds(weapon, view, side) and part in GAP and gap > GAP[part]:
            out.append((gap / GAP[part] - 1, "%s %s %.1f mm off" % (side, part, gap)))
    fall = got["thumb"]["L"][7]
    if weapon in WELLS and fall < FALL:
        out.append((1 + FALL - fall, "L elbow too high, the forearm falls %.2f" % fall))
    off, left, ahead = got["wrap"]
    if weapon in WELLS and (off > WRAP[0] or left > WRAP[1] or ahead < WRAP[2]):
        out.append((1.0, "L thumb not round what it holds (%.1f mm off, its end %.0f mm left of the middle, %.0f ahead)" % (off, left, ahead)))
    for side, out_, ahead, up, high in thumbs(weapon, view, got):
        if out_ < THUMB[0] or ahead < THUMB[1] or up < THUMB[2]:
            out.append((1.0, "%s thumb round behind the grip or down (%.0f mm out, %.2f ahead, %.2f up)" % (side, out_, ahead, up)))
        if high > HIGH:
            out.append((high / HIGH, "%s palm %.0f mm over the fist, before the sights" % (side, high)))
    index, middle = got["trigger"]
    if middle < GUARD[0]:
        out.append((1 - middle / GUARD[0], "R middle %.1f mm from the trigger, in the guard" % middle))
    if middle > GUARD[1] * SIZE.get(weapon, 1.0):
        out.append((middle / GUARD[1] - 1, "R middle %.1f mm from the trigger, low on the grip" % middle))
    if view == "aim" and index > PULL:
        out.append((index / PULL - 1, "R index %.1f mm from the trigger it pulls" % index))
    for (side, name), (value, low, high) in got["joint"].items():
        if holds(weapon, view, side) and name in EASY:
            low, high = EASY[name]
            if not low <= value <= high:
                out.append((0.05 * max(low - value, value - high), "%s %s %.0f degrees (%d to %d)" % (side, name, value, low, high)))
    return sorted(out, reverse=True)


def cost(weapon, view, got):
    """One number for the search: millimetres inside, then millimetres off, then degrees."""
    total = 0.0
    for (side, part, what), (deep, count, points, mean) in got["in"].items():
        if holds(weapon, view, side):
            over = max(deep - 0.5 * DEEP[what], 0.0)
            total += over * over * 0.5 + 12.0 * count * mean / max(points, 1)
    for (side, part), gap in got["gap"].items():
        if holds(weapon, view, side) and part in GAP:
            total += 0.6 * max(gap - 0.5 * GAP[part], 0.0) ** 1.5
    if weapon in WELLS:
        off, left, ahead = got["wrap"]
        total += 2.0 * max(off - 0.5 * WRAP[0], 0.0) ** 1.5 + 0.15 * max(left - WRAP[1] + 6.0, 0.0) ** 2 + 0.05 * max(WRAP[2] + 6.0 - ahead, 0.0) ** 2
        total += 200.0 * max(FALL + 0.12 - got["thumb"]["L"][7], 0.0) ** 2
    for _, out_, ahead, up, high in thumbs(weapon, view, got):
        total += 60.0 * max(THUMB[2] + 0.2 - up, 0.0) ** 2 + 0.05 * max(high - 0.5 * HIGH, 0.0) ** 2
        total += 0.05 * max(THUMB[0] + 8.0 - out_, 0.0) ** 2 + 60.0 * max(THUMB[1] + 0.25 - ahead, 0.0) ** 2
    index, middle = got["trigger"]
    total += 2.0 * max(1.2 * GUARD[0] - middle, 0.0) ** 2 + 0.25 * max(middle - 0.8 * GUARD[1] * SIZE.get(weapon, 1.0), 0.0) ** 2
    if view == "aim":
        total += 0.5 * max(index - 0.5 * PULL, 0.0) ** 2
    for side in "LR":
        if holds(weapon, view, side):
            total -= 10.0 * got["near"][side, "palm"] + 2.0 * sum(got["near"][side, p] for p in ("middle", "ring", "little", "thumb"))
    for (side, name), (value, low, high) in got["joint"].items():
        if holds(weapon, view, side) and name in EASY:
            total += (value / 7.0) ** 2 + max(EASY[name][0] - value, value - EASY[name][1], 0.0) ** 2 * 0.1
    return total


def open_runs(args, views, base):
    runs = {}
    if "vr" in views:
        runs["vr"] = started(args, base, True)
    if "hip" in views or "aim" in views:
        runs["hip"] = runs["aim"] = started(args, base + 1, False)
    return runs


def started(args, port, headset):
    """A game; a second try when it ended at once (seen: Mesa's "command stream overflowed" with many games at a time)."""
    before = list(Run.alive)
    try:
        return Run(args, port, headset)
    except (OSError, SystemExit) as error:
        print("the game on port %d ended (%s), once more" % (port, error), file=sys.stderr)
        for run in [r for r in Run.alive if r not in before and r.port == port]:
            run.close()
        return Run(args, port, headset)


def close_all():
    """Every game this script started and that still runs."""
    for run in list(Run.alive):
        run.close()


def check(args, weapons, views, base):
    runs = open_runs(args, views, base)
    try:
        return {(w, v): runs[v].measure(w, v) for w in weapons for v in views}
    finally:
        for run in set(runs.values()):
            run.close()


def tune(args, weapon, views):
    """Tries round the best so far, each worker with its own games; the step gets smaller as tries fail."""
    start = [float(x) for x in args.start.split(",")]
    step = [float(x) for x in args.step.split(",")]
    teams = [open_runs(args, views, args.port + 2 * i) for i in range(args.jobs)]
    # Each view is taken once; after that only the numbers change. Over the sights and at the hip the same game is used: the sights
    # decide, and the hip is measured at the end.
    search = [v for v in views if not (v == "hip" and "aim" in views)]

    def attempt(team, values):
        text = ",".join("%.5f" % v for v in values)
        for run in set(team.values()):
            run.game.cmd("env %s %s" % (args.tune, text))
            run.game.cmd("grips refit")
        return sum(cost(weapon, v, team[v].measure(weapon, v)) for v in search)

    rng = random.Random(1)
    began = time.time()
    try:
        for team in teams:
            for v in search:
                team[v].take(weapon, v)
        best, least = start, attempt(teams[0], start)
        print("start %.2f  %s" % (least, args.start))
        size, tries = 1.0, 0
        with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
            while time.time() - began < args.seconds and size > 0.04:
                picks = []
                for _ in teams:
                    some = [rng.random() < 0.5 for _ in best]
                    picks.append([b + (rng.gauss(0, 1) * s * size if on or not any(some) else 0.0) for b, s, on in zip(best, step, some)])
                got = list(pool.map(attempt, teams, picks))
                tries += len(got)
                i = min(range(len(got)), key=lambda k: got[k])
                if got[i] < least - 1e-3:
                    best, least, size = picks[i], got[i], min(size * 1.15, 1.5)
                    print("%5.0f s %4d  %.2f  %s" % (time.time() - began, tries, least, ",".join("%.4f" % v for v in best)), flush=True)
                else:
                    size *= 0.93
        print("%d tries" % tries)
        attempt(teams[0], best)
        return best, {(weapon, v): teams[0][v].measure(weapon, v) for v in views}
    finally:
        for team in teams:
            for run in set(team.values()):
                run.close()


def report(results, full):
    bad = 0
    for (weapon, view), got in results.items():
        found = faults(weapon, view, got)
        bad += bool(found)
        print("%-5s %-13s %-4s cost %6.2f" % ("FAIL" if found else "ok", NAMES.get(weapon, weapon), view, cost(weapon, view, got)))
        for _, text in found:
            print("        " + text)
        if full:
            print("      trigger to index %.1f, to middle %.1f" % got["trigger"])
            for side in "LR":
                if holds(weapon, view, side):
                    print("      %s deep %s | gap %s | near palm %.2f | %s" % (
                        side, " ".join("%s:%s" % (p[:3], "/".join("%.1f" % got["in"][side, p, w][0] for w in ("gun", "hand", "own")))
                                       for p in ("index", "middle", "ring", "little", "thumb", "palm", "forearm")),
                        " ".join("%s:%.1f" % (p[:3], got["gap"][side, p]) for p in GAP), got["near"][side, "palm"],
                        " ".join("%s:%.0f" % (n, got["joint"][side, n][0]) for n in EASY)))
    return bad


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--game", required=True, help="a game folder; it is copied")
    parser.add_argument("--runtime", default="release/release-linux")
    parser.add_argument("--weapons", default=",".join(str(w) for w in NAMES))
    parser.add_argument("--views", default="hip,aim,vr")
    parser.add_argument("--work", default=None, help="where the copies go (the system's temporary folder)")
    parser.add_argument("--port", type=int, default=7700)
    parser.add_argument("--jobs", type=int, default=4, help="games (pairs of them) at a time")
    parser.add_argument("--full", action="store_true", help="every number")
    parser.add_argument("--tune")
    parser.add_argument("--start")
    parser.add_argument("--step")
    parser.add_argument("--seconds", type=float, default=50)
    args = parser.parse_args()
    weapons, views = [int(w) for w in args.weapons.split(",")], args.views.split(",")
    if args.tune:
        best, results = tune(args, weapons[0], views)
        print("best: %s=%s" % (args.tune, ",".join("%.4f" % v for v in best)))
        return 1 if report(results, True) else 0
    shares = [weapons[i::args.jobs] for i in range(min(args.jobs, len(weapons)))]
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        results = {}
        for got in pool.map(lambda item: check(args, item[1], views, args.port + 2 * item[0]), enumerate(shares)):
            results.update(got)
    bad = report({key: results[key] for key in sorted(results)}, args.full)
    print("gripcheck: %d of %d holds past the limits" % (bad, len(results)))
    return 1 if bad else 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    finally:
        close_all()
