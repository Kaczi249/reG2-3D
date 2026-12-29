#!/usr/bin/env python3
"""Runs a reG2-3D test map in a hidden game instance and photographs its areas.

`--map gallery` (the default) is the element gallery of make_testmap.py, `--map city` the town of make_testcity.py,
`--map archipelago` districts of the three original cities joined by bridges (make_archipelago.py).

Builds the map, prepares an isolated game folder (a `data/` folder of links plus our
testmap.gmp/.scr, and a registry with `skip_frontend` on the test map), starts `reG23D` hidden with
`REG2_3D_API`, teleports to every spot of the map's `SPOTS`, takes a screenshot and a `pick` of the frame centre,
then quits. `--play` instead opens the map in a normal window and leaves the game to you.

    python3 tools/testmap/run_testmap.py                       # build + run, shots in /tmp/reg2_testmap/shots
    python3 tools/testmap/run_testmap.py --spot water --spot tower
    python3 tools/testmap/run_testmap.py --map city --play
    python3 tools/testmap/run_testmap.py --no-build --binary release/release-windows/reG23D.exe
"""
import argparse
import os
import shutil
import socket
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import _gamedata  # noqa: E402
import _toolpaths  # noqa: E402,F401
import make_archipelago  # noqa: E402
import make_testcity  # noqa: E402
import make_testmap  # noqa: E402
from gameapi import Game  # noqa: E402

MAPS = {"gallery": make_testmap, "city": make_testcity, "archipelago": make_archipelago}
MAP_FILES = ("testmap.gmp", "testmap.scr", "testmap.mis", "testmap.sty", "facefills_testmap.csv")
SOUND_OF = "bil"  # the sound bank for a map with its own style: the game looks for one of the style's name

DEBUG_SECTION = r"[HKLM\SOFTWARE\DMA Design Ltd\GTA2\Debug]"
DEBUG_KEYS = {
    "mapname": "sz:testmap.gmp",
    "scriptname": "sz:testmap.scr",
    "stylename": "sz:bil.sty",
    "skip_frontend": "dword:00000001",
}


def link_or_copy(src, dst):
    if os.path.lexists(dst):
        os.remove(dst)
    try:
        os.symlink(src, dst)  # POSIX
    except (OSError, NotImplementedError):
        try:
            os.link(src, dst)  # Windows hard link: no administrator needed, same volume
        except OSError:
            shutil.copy2(src, dst)


def link_sounds(source, folder):
    """A real folder of links, so that the bank for testmap.sty never lands in the game's own Audio folder."""
    if os.path.islink(folder):
        os.remove(folder)
    os.makedirs(folder, exist_ok=True)
    for name in os.listdir(source):
        link_or_copy(os.path.join(source, name), os.path.join(folder, name))
        stem, ext = os.path.splitext(name)
        if stem.lower() == SOUND_OF:
            link_or_copy(os.path.join(source, name), os.path.join(folder, "testmap" + ext.lower()))


def write_registry(path, base_lines, style):
    """The base registry with the Debug section pointing at the test map."""
    out, in_debug, written, seen = [], False, False, False
    values = dict(DEBUG_KEYS, stylename="sz:" + style)
    for line in base_lines:
        stripped = line.strip()
        if stripped.startswith("[") and stripped.endswith("]"):
            if in_debug:
                for key, value in values.items():
                    if key not in written:
                        out.append("%s = %s" % (key, value))
            in_debug = stripped.upper() == DEBUG_SECTION.upper()
            seen = seen or in_debug
            written = in_debug and ""
            out.append(line)
            continue
        if in_debug and "=" in line:
            key = line.split("=", 1)[0].strip().lower()
            if key in values:
                out.append("%s = %s" % (key, values[key]))
                written = written + " " + key if written else key
                continue
        out.append(line)
    if in_debug:
        for key, value in values.items():
            if key not in written:
                out.append("%s = %s" % (key, value))
    elif not seen:
        out.append("")
        out.append(DEBUG_SECTION)
        for key, value in values.items():
            out.append("%s = %s" % (key, value))
    open(path, "w", encoding="ascii", newline="\r\n").write("\n".join(out) + "\n")


def prepare_profile(profile, data_dir, build_dir):
    data = os.path.join(profile, "data")
    os.makedirs(data, exist_ok=True)
    os.makedirs(os.path.join(profile, "player"), exist_ok=True)
    for name in MAP_FILES:  # nothing of an earlier build stays
        if os.path.lexists(os.path.join(data, name)):
            os.remove(os.path.join(data, name))
    for name in os.listdir(data_dir):
        if name.lower() == "audio":
            link_sounds(os.path.join(data_dir, name), os.path.join(data, name))
        elif name not in MAP_FILES:
            link_or_copy(os.path.join(data_dir, name), os.path.join(data, name))
    for name in MAP_FILES:
        if os.path.isfile(os.path.join(build_dir, name)):
            shutil.copy2(os.path.join(build_dir, name), os.path.join(data, name))
    style = "testmap.sty" if os.path.isfile(os.path.join(data, "testmap.sty")) else DEBUG_KEYS["stylename"][3:]

    registry = os.path.join(profile, "gta2_registry.ini")
    base = registry if os.path.isfile(registry) else None
    if base is None:
        game_folder = os.path.dirname(data_dir)
        for candidate in (os.path.join(game_folder, "test", "gta2_registry.ini"),
                          os.path.join(game_folder, "gta2_registry.ini")):
            if os.path.isfile(candidate):
                base = candidate
                break
    base_lines = open(base, encoding="latin1").read().splitlines() if base else ["[HKLM\\SOFTWARE\\DMA Design Ltd\\GTA2\\Debug]"]
    write_registry(registry, base_lines, style)


def wait_for_port(port, timeout, proc=None):
    deadline = time.time() + timeout
    while time.time() < deadline:
        if proc is not None and proc.poll() is not None:
            return False
        try:
            with socket.create_connection(("127.0.0.1", port), timeout=1):
                return True
        except OSError:
            time.sleep(0.5)
    return False


def default_binary():
    host = "windows" if sys.platform == "win32" else "linux"
    root = os.path.dirname(os.path.dirname(HERE))
    return os.path.join(root, "release", "release-" + host, "reG23D" + (".exe" if host == "windows" else ""))


def play(binary, profile):
    """Starts the game on the profile's map in a window of its own; -> the process."""
    env = {k: v for k, v in os.environ.items() if not k.startswith("REG2_3D_")}
    env["GTA2_DIR"] = profile
    # A cache of its own, and with it the mark of an unfinished start: a map that is being tried must not switch the 3D
    # view of the installed game off (see tour).
    env["REG2_3D_SHADERCACHE_DIR"] = os.path.join(profile, "shadercache")
    os.makedirs(env["REG2_3D_SHADERCACHE_DIR"], exist_ok=True)
    return subprocess.Popen([binary], cwd=profile, env=env)


def tour(binary, profile, spots, port=4671, timeout=90.0, hour=12.0):
    """A hidden game that visits every spot (name -> x, y, yaw, pitch, distance[, z]) and photographs it; -> 0 if all went well."""
    shots = os.path.join(profile, "shots")
    os.makedirs(shots, exist_ok=True)
    log_path = os.path.join(profile, "run.log")
    shaders = os.path.join(profile, "shadercache")
    os.makedirs(shaders, exist_ok=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith("REG2_3D_")}
    env.update({
        "SDL_AUDIODRIVER": "dummy",
        "GTA2_NO_SOUND": "1",
        "GTA2_NO_MESSAGEBOX": "1",
        "REG2_3D_HIDDEN": "1",
        "REG2_3D_NOKEY": "1",
        "REG2_3D_API": str(port),
        "GTA2_DIR": profile,
        # The shader cache holds the mark of an unfinished start, by which the next one may leave the 3D view out: the
        # test keeps its own, so that it neither reads nor sets the mark of a game that is being played.
        "REG2_3D_SHADERCACHE_DIR": shaders,
        "REG2_3D_STARTGUARD": "0",
    })
    log = open(log_path, "w", encoding="utf-8")
    proc = subprocess.Popen([binary], cwd=profile, env=env, stdout=log, stderr=subprocess.STDOUT)
    failed = 0
    try:
        if not wait_for_port(port, timeout, proc):
            print("the API port %d never opened (log: %s), game exit %s" % (port, log_path, proc.poll()))
            failed = 1
        else:
            with Game(port) as game:
                print(game.state())
                game.hour(hour)
                for name, (x, y, yaw, pitch, dist, *z) in spots.items():
                    game.view("tpp")
                    game.tp(x, y, *z)
                    game.yaw(yaw)
                    game.pitch(pitch)
                    game.dist(dist)
                    time.sleep(0.4)
                    game.screenshot(os.path.join(shots, name + ".png"))
                    print("%-10s %s" % (name, game.state()))
                    print("           %s" % game.cmd("pick 0.5 0.55"))
                game.quit()
    finally:
        try:
            proc.wait(timeout=20)
        except subprocess.TimeoutExpired:
            proc.terminate()
            proc.wait(timeout=10)
        log.close()

    text = open(log_path, encoding="utf-8", errors="replace").read()
    for key in ("world baked", "geometry check", "waterdbg", "Fatal", "error", "Error"):
        hits = [line for line in text.splitlines() if key in line]
        for line in hits[:6]:
            print("  log:", line.strip())
    print("shots in %s, log %s, exit %s" % (shots, log_path, proc.returncode))
    return failed or (0 if proc.returncode in (0, None) else 1)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--map", choices=sorted(MAPS), default="gallery")
    parser.add_argument("--play", action="store_true", help="open the map in a window with sound and input, no screenshots")
    parser.add_argument("--profile", default=None, help="isolated game folder (data links + registry; default: /tmp/reg2_test<map>)")
    parser.add_argument("--build", default=None, help="folder for the generated map (default: <profile>/build)")
    parser.add_argument("--data", default=None, help="game folder with the game data (default: the per-user reG2 folder)")
    parser.add_argument("--binary", default=None, help="reG23D to run (default: release/release-<host>/reG23D)")
    parser.add_argument("--port", type=int, default=4671)
    parser.add_argument("--timeout", type=float, default=90.0, help="seconds to wait for the API port")
    parser.add_argument("--spot", action="append", default=[], help="only these spots (repeatable)")
    parser.add_argument("--no-build", action="store_true", help="reuse the map already in <build>")
    parser.add_argument("--hour", type=float, default=12.0)
    args = parser.parse_args(argv)
    level = MAPS[args.map]
    if args.profile is None:
        args.profile = "/tmp/reg2_testmap" if args.map == "gallery" else "/tmp/reg2_test" + args.map

    game_folder = _gamedata.game_dir(args.data)
    data_dir = os.path.join(game_folder, "data")
    if not os.path.isdir(data_dir):
        parser.error("game data folder not found: %s" % data_dir)
    args.binary = args.binary or default_binary()
    build = args.build or os.path.join(args.profile, "build")

    if not args.no_build:
        if level.main(["--out", build] + (["--data", args.data] if args.data else [])):
            print("the map has faults (see above), running it all the same")
    prepare_profile(args.profile, data_dir, build)

    if args.play:
        return play(args.binary, args.profile).wait()
    return tour(args.binary, args.profile, {name: level.SPOTS[name] for name in args.spot or level.SPOTS}, args.port,
                args.timeout, args.hour)


if __name__ == "__main__":
    sys.exit(main())
