#!/usr/bin/env python3
"""Checks that a build's shaders are sound: every one the game builds, on both renderers, against this machine's
driver and against the reference compiler.

    python3 tools/audit/check_shaders.py --game <game folder> [--runtime release/release-linux] [--keep <folder>]

The game folder must be one a test may play in (its own registry and player folder, data/ linked): the game is
started there hidden and silent, once per row of RUNS. Each run walks the views and the hours so the programs built
on demand are built, then asks the game for its tally (the test API's `shaders`, port/3D/shader_common.hpp): a program
or a pipeline the driver refused fails the check. The OpenGL runs also write every program's sources
(REG2_3D_SHADERDUMP), with the desktop header the driver compiled and with the phones' GLSL ES header, and each
is compiled with glslangValidator: a driver that is lenient here does not hide a shader another one refuses.
The Vulkan modules themselves are validated when they are built (spirv-val, port/cmake3d.cmake).

Exit 0 when nothing failed. The sources of a failed check stay in the folder --keep names (a temporary one otherwise).
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gameapi import Game  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PORT = 4833
# name, the environment, whether the sources are dumped
RUNS = (
    ("opengl", {"REG2_3D_VULKAN": "0"}, True),
    ("opengl, the phones' profile", {"REG2_3D_VULKAN": "0", "REG2_3D_LOW": "1"}, True),
    ("vulkan", {"REG2_3D_VULKAN": "1"}, False),
    ("vulkan, path tracing", {"REG2_3D_VULKAN": "1", "REG2_3D_PATHTRACE": "1"}, False),
)
# What makes the game build the programs it builds on demand.
WALK = ("view tpp", "hour 12", "hour 19", "hour 23", "topdown on", "topdown off", "view 2d", "hour 12", "view tpp")


def play(binary, game_dir, env, dump, log_path):
    """-> the game's tally line, or None when the game did not come up."""
    run_env = dict(os.environ, GTA2_DIR=game_dir, GTA2_NO_SOUND="1", REG2_3D_HIDDEN="1", REG2_3D_STARTGUARD="0",
                   GTA2_NO_MESSAGEBOX="1", REG2_3D_API=str(PORT), **env)
    if dump:
        run_env["REG2_3D_SHADERDUMP"] = dump
    with open(log_path, "wb") as log:
        process = subprocess.Popen([binary], cwd=game_dir, env=run_env, stdout=log, stderr=subprocess.STDOUT)
    try:
        game = None
        for _ in range(60):
            time.sleep(1.0)
            if process.poll() is not None:
                return None
            try:
                game = Game(port=PORT, timeout=60)
                if "frame=" in game.state():
                    break
            except OSError:
                game = None
        if game is None:
            return None
        time.sleep(5.0)
        for command in WALK:
            try:
                game.cmd(command)
            except RuntimeError:
                pass
            time.sleep(1.5)
        tally = game.cmd("shaders")
        try:
            game.quit()
        except (RuntimeError, OSError):
            pass
        return tally
    finally:
        try:
            process.wait(timeout=15)
        except subprocess.TimeoutExpired:
            process.terminate()  # the one this script started
            process.wait()


def compile_sources(folder, validator):
    """-> (how many compiled, [(file, the compiler's words)])."""
    bad, count = [], 0
    for name in sorted(os.listdir(folder)):
        stage = name.rsplit(".", 1)[-1]
        if stage not in ("vert", "frag"):
            continue
        count += 1
        done = subprocess.run([validator, "-S", stage, os.path.join(folder, name)], capture_output=True, text=True)
        if done.returncode != 0:
            words = [line for line in done.stdout.splitlines() if line.startswith("ERROR")]
            bad.append((name, "; ".join(words[:3]) or done.stdout.strip()[:300]))
    return count, bad


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--game", required=True, help="a game folder a test may play in")
    parser.add_argument("--runtime", default=os.path.join(ROOT, "release", "release-linux"))
    parser.add_argument("--keep", help="where the sources and the logs are left")
    args = parser.parse_args()
    binary = os.path.join(os.path.abspath(args.runtime), "reG23D")
    validator = shutil.which("glslangValidator") or shutil.which("glslang")
    if not os.path.isfile(binary):
        raise SystemExit("check_shaders: no %s" % binary)
    work = os.path.abspath(args.keep) if args.keep else tempfile.mkdtemp(prefix="reg2-shaders-")
    os.makedirs(work, exist_ok=True)
    failed = 0
    for number, (name, env, dumps) in enumerate(RUNS):
        dump = os.path.join(work, "run%d" % number) if dumps else None
        if dump:
            shutil.rmtree(dump, ignore_errors=True)
            os.makedirs(dump)
        tally = play(binary, os.path.abspath(args.game), env, dump, os.path.join(work, "run%d.log" % number))
        if tally is None:
            print("FAIL  %s: the game did not start (run%d.log)" % (name, number))
            failed += 1
            continue
        ok = tally.startswith("ok")
        failed += 0 if ok else 1
        print("%s  %s: %s" % ("ok  " if ok else "FAIL", name, tally.split(" ", 1)[1]))
        if dump and validator:
            count, bad = compile_sources(dump, validator)
            # The header this run's driver compiled is the build's own; the other header is the same body as a
            # phone (or a desktop) would get it.
            for file, words in bad:
                print("FAIL    %s: %s" % (file, words))
            failed += len(bad)
            print("%s    reference compiler: %d sources, %d refused" % ("ok  " if not bad else "FAIL", count, len(bad)))
        elif dump:
            print("skip    no glslangValidator: the sources were not compiled a second time")
    if failed:
        print("check_shaders: %d failed; sources and logs in %s" % (failed, work))
        return 1
    if not args.keep:
        shutil.rmtree(work, ignore_errors=True)
    print("check_shaders: all sound")
    return 0


if __name__ == "__main__":
    sys.exit(main())
