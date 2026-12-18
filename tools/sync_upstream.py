#!/usr/bin/env python3
"""Updates this tree from the two upstreams without a git checkout.

The tree is a plain folder (no `.git`). What it is: the reG2 sources at the commit it was last synced to, plus our
3D/TPP layer (our own new files, and small hooks inside some upstream files). So the update works on files, not on
commits:

  * files the upstream has and we do not   -> new upstream files, copied as they are (with --apply);
  * files that differ and are not in OURS  -> upstream changed them and we never touched them: copied (--apply);
  * files in OURS                          -> both sides may have changed them: reported, never overwritten;
                                              with --apply the upstream version is written beside ours as
                                              `<path>.upstream` so the two can be compared and merged by hand.

gta2_re shares no history with reG2 (reG2 re-authored its commits) and is behind it, so it is only reported.

    python3 tools/sync_upstream.py               # fetch both upstreams and report
    python3 tools/sync_upstream.py --apply       # copy what is safe (never OURS)
    python3 tools/sync_upstream.py --remote gta2re
    python3 tools/sync_upstream.py --upstream-dir DIR   # use an already cloned upstream
"""
import argparse
import filecmp
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
UPSTREAMS = {
    "upstream": ("main", "https://github.com/reG2-project/reG2.git"),
    "gta2re": ("master", "https://github.com/CriminalRETeam/gta2_re.git"),
}
# The trees that are ours (never compared with upstream) and the build output.
OUR_TREES = ("assets", "docs-3d", "build", "build-cmake", "3rdParty", "reccmp", "fastlane")
# Upstream files we have edited (docs-3d/UPSTREAM-DIFF.md): a difference here is a conflict, not an update.
OURS = {
    "port/renderer/gl_renderer.cpp", "port/renderer/gl_renderer.hpp", "port/renderer/gbh_api.cpp",
    "port/renderer/renderer.hpp", "port/renderer/gl_funcs.hpp", "port/CMakeLists.txt",
    "port/src/frame_loop.cpp", "port/src/frame_loop.hpp", "port/src/twin_stick.cpp", "port/src/menu.cpp",
    "port/src/settings.cpp", "port/src/settings.hpp", "port/src/day_night.cpp", "port/src/day_night.hpp",
    "port/src/lights.cpp", "port/src/lights.hpp", "port/src/minimap.cpp", "port/src/fire_smoke.cpp",
    "port/compat/src/miles3d.cpp", "port/compat/src/miles3d.hpp", "port/compat/src/pad.cpp",
    "port/compat/src/dinput.cpp", "port/compat/src/window.cpp", "port/compat/src/main.cpp",
    "port/compat/src/port_platform.hpp", "Source/Hud.cpp", "Source/Light.hpp", "Source/MapRenderer.cpp",
    "Source/MapRenderer.hpp", "Source/sprite.cpp", "Source/TileAnimManager.hpp", "Source/sound_obj.cpp",
}
SKIP_DIRS = {".git", ".github", "__pycache__", "build", "build-cmake"}
SKIP_FILES = {".gitignore", ".gitmodules", ".gitattributes"}


def run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


def clone(key, into):
    branch, url = UPSTREAMS[key]
    if os.path.isdir(os.path.join(into, ".git")):
        run(["git", "-C", into, "fetch", "--depth", "1", "origin", branch])
        run(["git", "-C", into, "checkout", "-q", "FETCH_HEAD"])
        return into
    r = run(["git", "clone", "-q", "--depth", "1", "--branch", branch, url, into])
    if r.returncode != 0:
        raise SystemExit("clone %s failed: %s" % (url, r.stderr.strip()))
    return into


def walk(base):
    for root, dirs, files in os.walk(base):
        dirs[:] = [d for d in dirs if d not in SKIP_DIRS]
        for f in files:
            if f in SKIP_FILES:
                continue
            full = os.path.join(root, f)
            yield os.path.relpath(full, base).replace(os.sep, "/"), full


def compare(ours, up, apply):
    same = differ_ours = differ_free = new_up = 0
    free, conflicts, added = [], [], []
    up_files = {}
    for rel, full in walk(up):
        up_files[rel] = full
    for rel, up_full in sorted(up_files.items()):
        our_full = os.path.join(ours, rel)
        if not os.path.exists(our_full):
            new_up += 1
            added.append(rel)
            if apply:
                os.makedirs(os.path.dirname(our_full), exist_ok=True)
                shutil.copy2(up_full, our_full)
        elif filecmp.cmp(our_full, up_full, shallow=False):
            same += 1
        elif rel in OURS:
            differ_ours += 1
            conflicts.append(rel)
            if apply:
                shutil.copy2(up_full, our_full + ".upstream")
        else:
            differ_free += 1
            free.append(rel)
            if apply:
                shutil.copy2(up_full, our_full)
    return same, free, conflicts, added


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--apply", action="store_true", help="copy what is safe (never OURS), never a conflict")
    ap.add_argument("--remote", choices=["all", "upstream", "gta2re"], default="all")
    ap.add_argument("--upstream-dir", help="an already cloned upstream tree (for upstream)")
    args = ap.parse_args()

    base = tempfile.mkdtemp(prefix="reg2-sync-")
    try:
        if args.remote in ("all", "upstream"):
            up = args.upstream_dir or clone("upstream", os.path.join(base, "reG2"))
            same, free, conflicts, added = compare(ROOT, up, args.apply)
            print("[reG2]  %d identical, %d changed upstream-only, %d new upstream, %d need a look (ours)"
                  % (same, len(free), len(added), len(conflicts)))
            for rel in added[:40]:
                print("  + %s" % rel)
            if len(added) > 40:
                print("  ... %d more new" % (len(added) - 40))
            for rel in free[:40]:
                print("  ~ %s (upstream only)" % rel)
            if len(free) > 40:
                print("  ... %d more" % (len(free) - 40))
            for rel in conflicts:
                print("  ! %s (ours and upstream differ: merge by hand%s)"
                      % (rel, ", wrote %s.upstream" % rel if args.apply else ""))
        if args.remote in ("all", "gta2re"):
            re = clone("gta2re", os.path.join(base, "gta2_re"))
            only_re, differ = [], 0
            for rel, full in walk(re):
                our = os.path.join(ROOT, rel)
                if not os.path.exists(our):
                    only_re.append(rel)
                elif not filecmp.cmp(our, full, shallow=False):
                    differ += 1
            print("[gta2_re] %d paths differ, %d exist only there (report only, nothing copied)" % (differ, len(only_re)))
            for rel in only_re[:20]:
                print("  + %s" % rel)
    finally:
        shutil.rmtree(base, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
