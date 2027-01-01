#!/usr/bin/env python3
"""Compares a recorded game with its replay, step by step.

Both games write a line a step with REG2_3D_STEPTRACE=<file> (port/src/step_input.cpp): the input word, the player's
place, turn, car and weapon, and a sum over every ped and car. The recording needs do_release_replay in the registry's
Debug section, the replay play_replay (and do_exit_after_replay).

    python3 tools/audit/replaycheck.py recorded.txt replayed.txt

Prints how many steps both have, how many differ and the first that does; exits with 1 if any does.
"""
import sys


def read(path):
    steps = {}
    with open(path, encoding="utf-8") as file:
        for line in file:
            tick, rest = line.rstrip("\n").split(" ", 1)
            steps[int(tick)] = rest  # a pause asks for the same step again: the last one counts
    return steps


def main():
    recorded, replayed = read(sys.argv[1]), read(sys.argv[2])
    both = sorted(set(recorded) & set(replayed))
    wrong = [tick for tick in both if recorded[tick] != replayed[tick]]
    print("recorded %d steps, replayed %d, both %d, different %d" % (len(recorded), len(replayed), len(both), len(wrong)))
    if wrong:
        print("first at step %d:\n  recorded %s\n  replayed %s" % (wrong[0], recorded[wrong[0]], replayed[wrong[0]]))
    return 1 if wrong or not both else 0


if __name__ == "__main__":
    sys.exit(main())
