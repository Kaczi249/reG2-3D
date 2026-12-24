#!/usr/bin/env python3
"""Runs the fill rule over map files and writes one fill file per map.

    autofill.py [<map.gmp> ...] [--data DIR] [--assets DIR]

Without file arguments every *.gmp in the data folder is scanned. Each map gets its own file:
<data>/facefills_<map>.csv, plus a copy in <assets>/facefills/<map>.csv (the repo copy the build ships into
<runtime>/assets). The map (.gmp) and style (.sty) files are never written.

The rule is mapeditor3d.auto_fill: the faces the top-down picture never draws but the 3D view shows — the
underside of a lid with open room below it, the underside of an opaque lid over an open storey (a road deck seen
from the street below), and under a bridge deck the tile-0 lids, walls and diagonal faces.
"""
import argparse
import glob
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mapeditor3d as ed  # noqa: E402


def default_data_dir():
    return os.environ.get("GTA2_DIR") or os.environ.get("RECOMPLAUNCHER_DATA") or \
        os.path.expanduser("~/.local/share/reG2/data")


def scan(gmp, out_paths, alphas=None):
    name = os.path.splitext(os.path.basename(gmp))[0]
    folder = os.path.dirname(os.path.abspath(gmp))
    alphas = alphas if alphas is not None else {}
    try:
        style, _ = ed.resolve_map(folder, name)
    except RuntimeError as error:
        print("%-10s %s — bez atlasu kafli" % (name, error))
        style = None
    if style is not None and style not in alphas:
        alphas[style] = ed.style_alpha(folder, style)
    m = ed.MapData(gmp)
    edits = ed.auto_fill(m, alphas.get(style))
    for out in out_paths:
        ed.write_edits(out, edits)
    counts = {}
    for e in edits:
        counts[e["kind"]] = counts.get(e["kind"], 0) + 1
    detail = " ".join("%s %d" % (k, counts[k]) for k in sorted(counts))
    print("%-10s %6d faces  %s" % (name, len(edits), detail))
    return name, len(edits)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("maps", nargs="*", help="map .gmp files (default: every *.gmp in the data folder)")
    parser.add_argument("--data", default=None, help="game data folder (default: per-user reG2 data)")
    parser.add_argument("--assets", default=None, help="assets folder for the shipped copy (default: <repo>/assets)")
    args = parser.parse_args(argv)
    data = args.data or default_data_dir()
    assets = args.assets or os.path.join(os.path.dirname(os.path.dirname(HERE)), "assets")
    maps = args.maps or sorted(glob.glob(os.path.join(data, "*.gmp")))
    total = 0
    alphas = {}
    for gmp in maps:
        name = os.path.splitext(os.path.basename(gmp))[0]
        outs = [os.path.join(os.path.dirname(os.path.abspath(gmp)), "facefills_%s.csv" % name),
                os.path.join(assets, "facefills", "%s.csv" % name)]
        total += scan(gmp, outs, alphas)[1]
    print("%d maps, %d faces" % (len(maps), total))
    return 0


if __name__ == "__main__":
    sys.exit(main())
