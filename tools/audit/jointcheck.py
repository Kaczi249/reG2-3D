#!/usr/bin/env python3
"""Which joints of the drawn bodies leave their range, by what the body does.

The game measures every body it poses between `joints on` and `joints write <file>` (test API, REG2_3D_API=<port>; the ranges
are in port/3D/joint_limits.hpp). This script adds up the files of several runs and prints what is out of range:

    python3 tools/audit/gameapi.py "joints on"
    ... play the scene ...
    python3 tools/audit/gameapi.py "joints write /tmp/walk.tsv"
    python3 tools/audit/jointcheck.py /tmp/walk.tsv [more.tsv ...] [--least 5]

`out` is the share of the poses past the range, `far` the share far past it, `worst` the most degrees past it. The two `clear
of` measures are millimetres between the forearm's skin and the trunk or the thigh; under 0 the arm is inside.
"""
import argparse


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("files", nargs="+")
    parser.add_argument("--least", type=float, default=5.0, help="leave out joints whose worst pose is nearer the range than this")
    args = parser.parse_args()
    rows = {}
    for path in args.files:
        with open(path, encoding="utf-8") as file:
            for line in file.read().splitlines()[1:]:
                doing, poses, joint, side, out, far, worst, low, mean, high, start, end = line.split("\t")
                poses = int(poses)
                row = rows.setdefault((doing, joint, side), {"n": 0, "out": 0.0, "far": 0.0, "worst": 0.0, "low": 1e9,
                                                             "sum": 0.0, "high": -1e9, "range": (start, end)})
                row["n"] += poses
                row["out"] += poses * float(out)
                row["far"] += poses * float(far)
                row["worst"] = max(row["worst"], float(worst))
                row["low"] = min(row["low"], float(low))
                row["sum"] += poses * float(mean)
                row["high"] = max(row["high"], float(high))
    last = None
    for (doing, joint, side), row in sorted(rows.items(), key=lambda item: (item[0][0], -item[1]["out"] / max(item[1]["n"], 1))):
        count = row["n"]
        if not count or row["worst"] < args.least or row["out"] / count < 1.0:
            continue
        if doing != last:
            print(f"== {doing}: {count} poses")
            last = doing
        print(f"  {joint:15s} {side}  out {row['out'] / count:5.1f}%  far {row['far'] / count:5.1f}%  worst {row['worst']:6.1f}"
              f"   low {row['low']:7.1f}  mean {row['sum'] / count:7.1f}  high {row['high']:7.1f}"
              f"   range {row['range'][0]} to {row['range'][1]}")
    if last is None:
        print("nothing out of range")


if __name__ == "__main__":
    main()
