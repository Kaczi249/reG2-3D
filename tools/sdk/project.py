"""An SDK project: one level of your own, in a folder of its own.

    project.json                    the name and the generator's settings
    build/testmap.gmp/.mis/.scr     the level, written by `generate`; `level.json` beside it tells what it was made from,
                                    `plan.rgb` is its plan (256 x 256 RGB)
    edits/facefills_<level>.csv     faces painted in the World workspace; <level> names the settings they were painted on, so
                                    another seed starts without them and the old seed gets them back
    scripts/*.mis                   your own scripts and missions, compiled together with the level's (levelscripts.py)
    game/                           the isolated game folder `play` and `tour` start: links to the game data, the level,
                                    saves and settings of its own

The game data itself is only read. What a later workspace adds gets a folder beside these and a step in `prepare_game`.
"""
import json
import os
import re
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _gamedata  # noqa: E402
import _toolpaths  # noqa: E402,F401
import levelgen  # noqa: E402
from levelscripts import LevelScripts, ScriptError  # noqa: E402
from gmpfile import MapFile  # noqa: E402  (tools/editor3d)

FORMAT = 1
FILE = "project.json"


def projects_dir():
    """Where new projects go: beside the per-user reG2 folder, not in it."""
    return os.path.join(os.path.dirname(_gamedata.per_user_game_dirs()[0]), "reG2-SDK")


def list_projects():
    root = projects_dir()
    if not os.path.isdir(root):
        return []
    return sorted(os.path.join(root, n) for n in os.listdir(root) if os.path.isfile(os.path.join(root, n, FILE)))


def folder_name(name):
    return re.sub(r"[^\w\- ]+", "", name).strip() or "level"


class Project:
    def __init__(self, folder, name, settings, data=None):
        self.folder, self.name, self.settings = os.path.abspath(folder), name, settings
        self.data = data  # the game folder; None = the one the tools find themselves
        self.scripts = LevelScripts(self)

    # -- on disk -----------------------------------------------------------------------------------------------------

    @classmethod
    def create(cls, folder, name=None, settings=None, data=None):
        if os.path.isfile(os.path.join(folder, FILE)):
            raise FileExistsError("there is a project already: %s" % folder)
        project = cls(folder, name or os.path.basename(os.path.abspath(folder)), settings or levelgen.Settings(), data)
        project.save()
        return project

    @classmethod
    def load(cls, folder, data=None):
        if os.path.basename(folder) == FILE:
            folder = os.path.dirname(folder)
        info = json.load(open(os.path.join(folder, FILE), encoding="utf-8"))
        if info.get("format", 0) > FORMAT:
            raise ValueError("%s was made by a newer SDK" % folder)
        return cls(folder, info["name"], levelgen.Settings.from_dict(info["generator"]), data)

    def save(self):
        os.makedirs(self.folder, exist_ok=True)
        path = os.path.join(self.folder, FILE)
        with open(path + ".new", "w", encoding="utf-8") as out:
            json.dump({"format": FORMAT, "name": self.name, "generator": self.settings.to_dict()}, out, indent=2, ensure_ascii=False)
            out.write("\n")
        os.replace(path + ".new", path)

    def path(self, *parts):
        return os.path.join(self.folder, *parts)

    @property
    def data_dir(self):
        return os.path.join(_gamedata.game_dir(self.data), "data")

    # -- the level ---------------------------------------------------------------------------------------------------

    def generate(self):
        """Builds the level from the settings; -> levelgen.Result."""
        source = os.path.join(self.data_dir, levelgen.STYLE + ".gmp")
        if not os.path.isfile(source):
            raise FileNotFoundError("game data not found: %s" % source)
        result = levelgen.generate(self.settings, MapFile.read(source))
        self.save()
        os.makedirs(self.path("build"), exist_ok=True)
        if os.path.isfile(self.path("build", "level.json")):  # written last: without it the folder holds no level
            os.remove(self.path("build", "level.json"))
        result.map.write(self.path("build", "testmap.gmp"))
        with open(self.path("build", "testmap.mis"), "w", encoding="ascii", newline="\n") as out:
            out.write(result.script)
        with open(self.path("build", "testmap.scr"), "wb") as out:
            out.write(levelgen.compile_script(result.script))
        with open(self.path("build", "plan.rgb"), "wb") as out:
            out.write(result.preview)
        with open(self.path("build", "level.json"), "w", encoding="utf-8", newline="\n") as out:
            json.dump({"level": self.settings.digest(), "generator": self.settings.to_dict(), "summary": result.summary,
                       "faults": result.faults, "spots": result.spots}, out, indent=1)
        return result

    def built(self):
        """What the level in build/ was made from (level.json), or None."""
        try:
            info = json.load(open(self.path("build", "level.json"), encoding="utf-8"))
        except (OSError, ValueError):
            return None
        return info if all(os.path.isfile(self.path("build", "testmap" + e)) for e in (".gmp", ".scr")) else None

    def up_to_date(self):
        info = self.built()
        return bool(info) and info["level"] == self.settings.digest()

    def edits_path(self):
        """The hand painted faces of the level in build/."""
        info = self.built()
        return self.path("edits", "facefills_%s.csv" % info["level"]) if info else None

    # -- the game ----------------------------------------------------------------------------------------------------

    def prepare_game(self):
        """Puts the built level into the project's own game folder; -> that folder."""
        import run_testmap  # tools/testmap
        if not self.built():
            raise RuntimeError("the level has not been generated yet")
        if not os.path.isdir(self.data_dir):
            raise FileNotFoundError("game data not found: %s" % self.data_dir)
        fills, edits = self.path("build", "facefills_testmap.csv"), self.edits_path()
        if os.path.isfile(edits):
            shutil.copyfile(edits, fills)
        elif os.path.isfile(fills):
            os.remove(fills)
        run_testmap.prepare_profile(self.path("game"), self.data_dir, self.path("build"))
        self.scripts.install(self.path("game", "data"))
        return self.path("game")

    @staticmethod
    def game_binary(binary=None):
        import run_testmap
        binary = binary or run_testmap.default_binary()
        if not os.path.isfile(binary):
            raise FileNotFoundError("no game to start: %s (build it with tools/build3d.sh)" % binary)
        return binary

    def play(self, binary=None):
        """Starts the game on the level; -> the process."""
        import run_testmap
        binary = self.game_binary(binary)
        return run_testmap.play(binary, self.prepare_game())

    def tour(self, binary=None, hour=12.0):
        """Photographs the level's viewpoints with a hidden game into game/shots; -> 0 if all went well."""
        import run_testmap
        binary = self.game_binary(binary)
        return run_testmap.tour(binary, self.prepare_game(), self.built()["spots"], hour=hour)
