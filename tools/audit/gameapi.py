#!/usr/bin/env python3
"""Drives a running reG2-3D from a script.

Start the game with REG2_3D_API=<port> and it opens a command socket on 127.0.0.1: one line in, one line out
(see port/src/testapi.hpp and ApiCommand in port/src/frame3d.cpp for the command list). Every command is answered
before the next one is read, so "teleport, then screenshot" happens in the order written here.

    from gameapi import Game
    with Game(4599) as game:
        game.tp(84.5, 243.4)
        game.view('tpp')
        game.yaw(4.33)
        game.dist(4.0)
        print(game.state())
        game.screenshot('/tmp/view.png')

As a command line tool it sends one command per argument and prints the answers:

    python3 tools/audit/gameapi.py state
    python3 tools/audit/gameapi.py tp 84.5 243.4 view tpp shot /tmp/a.png
"""

import os
import sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit on sys.path)

import socket
import sys


class Game:
    def __init__(self, port=4599, host="127.0.0.1", timeout=60.0):
        self.sock = socket.create_connection((host, port), timeout=timeout)
        self.file = self.sock.makefile("rw", encoding="utf-8", newline="\n")

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    def close(self):
        try:
            self.file.close()
        finally:
            self.sock.close()

    def cmd(self, text):
        """Sends one command and returns its "ok ..." answer; raises on "err ..."."""
        self.file.write(text + "\n")
        self.file.flush()
        answer = self.file.readline().strip()
        if not answer:
            raise RuntimeError("no answer to %r (the game stopped answering)" % text)
        if answer.startswith("err"):
            raise RuntimeError(answer)
        return answer

    # The commands, one method each so a test reads as the game's own vocabulary.
    def state(self):
        return self.cmd("state")

    def tp(self, x, y, z=None):
        return self.cmd("tp %g %g" % (x, y) if z is None else "tp %g %g %g" % (x, y, z))

    def view(self, mode):
        """'tpp' (behind the back) or '2d' (the classic top-down frame)."""
        return self.cmd("view %s" % mode)

    def cam(self, x=None, y=None, z=None):
        """Look at a cell instead of the player; no arguments puts the camera back on him."""
        return self.cmd("cam off" if x is None else "cam %g %g %g" % (x, y, z))

    def yaw(self, radians):
        return self.cmd("yaw %g" % radians)

    def pitch(self, radians):
        return self.cmd("pitch %g" % radians)

    def dist(self, cells):
        return self.cmd("dist %g" % cells)

    def camera_auto(self):
        return self.cmd("camera auto")

    def camfree(self, on):
        return self.cmd("camfree %d" % (1 if on else 0))

    def topdown(self, dist=None):
        """The audit camera: straight above the character, north up (exactly vertical when `dist` is given)."""
        return self.cmd("topdown on" if dist is None else "topdown on %g" % dist)

    def topdown_off(self):
        return self.cmd("topdown off")

    def hour(self, hour):
        return self.cmd("hour %g" % hour)

    def key(self, scancode, down):
        return self.cmd("key %d %d" % (scancode, 1 if down else 0))

    def screenshot(self, path):
        """The next composed frame, written to `path` (PNG) before the answer comes back."""
        return self.cmd("shot %s" % path)

    def quit(self):
        return self.cmd("quit")


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    with Game(port=int(argv[1]) if argv[1].isdigit() else 4599) as game:
        rest = argv[2:] if argv[1].isdigit() else argv[1:]
        line = None
        for word in rest:
            line = (line + " " + word) if line else word
        print(game.cmd(line))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
