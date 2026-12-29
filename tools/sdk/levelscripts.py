"""A project's own scripts: what they are compiled from, the places of the level they can name, and the files for the game.

    scripts/*.mis       yours; they share their names, and their LEVELSTART parts run one after another, main.mis last
    build/testmap.mis   the generator's part: the player p1, the parked cars car_NN, the pickups gen_NN
    (in memory)         the places, constants worked out from the finished map, so that a script fits every seed:

        place_start                 where the player starts
        place_near_1 .. 4           pavement a short walk from there, the nearest first
        place_far_1 .. 6            pavement far from there and from one another
        place_road_1 .. 6           a lane of a straight street, the nearest first, and place_road_1_angle .. its direction
"""
import math
import os
import re
import shutil

import _toolpaths  # noqa: F401
import check_map  # tools/testmap
from gmpfile import SIZE, MapFile, ground_type, slope_code, tile_of  # tools/editor3d
from missionscript import ScriptError, commands, compile_script, decompiler, gametext
from missionscript.compiler import Problem

LEVEL, PLACES = "poziom", "miejsca"  # the names of the parts that are not the user's, as messages and the window show them
MAIN = "main.mis"
GANG_ZONE = 14
ANGLES = {1: 270, 2: 90, 4: 180, 8: 0}  # the way of a lane (block arrows) -> the angle a script gives a car
STEPS = {1: (-1, 0), 2: (1, 0), 4: (0, -1), 8: (0, 1)}


def ground(m, x, y):
    """The z of the highest ground at a point, or None."""
    column = m.get_column(int(x), int(y))
    if column:
        offset, blocks = column
        for k in reversed(range(len(blocks))):
            if tile_of(blocks[k][4]) and ground_type(blocks[k]):
                return float(offset + k + 1)
    return None


class Places:
    """The places of a level, the same ones each time."""

    def __init__(self, m, start):
        self.m, self.start = m, start
        self.found = {"place_start": self.point(start)}
        self.angles = {}
        level = ground(m, *start)
        flat = {(x, y) for x in range(4, SIZE - 4) for y in range(4, SIZE - 4)
                if ground(m, x, y) == level and not slope_code(self.block(x, y)) and check_map.open_ground(m, x + 0.5, y + 0.5) is None}
        steps = self.walk(flat, (int(start[0]), int(start[1])))
        road = {c for c in steps if ground_type(self.block(*c)) == 1}
        # the edge of a pavement, with room around
        kerb = [c for c in steps if c not in road and any((c[0] + dx, c[1] + dy) in road for dx, dy in STEPS.values())
                and sum((c[0] + dx, c[1] + dy) in steps for dx in (-1, 0, 1) for dy in (-1, 0, 1)) >= 7]
        kerb.sort(key=lambda c: (steps[c], c))
        taken = [start]
        near = self.pick([c for c in kerb if steps[c] >= 6], taken, 4, 5)
        self.name("place_near_%d", near)
        lanes = [c for c in sorted(road, key=lambda c: (steps[c], c)) if steps[c] >= 8 and self.straight(c, road)]
        streets = self.pick(lanes, list(near), 6, 14)
        self.name("place_road_%d", streets)
        for n, c in enumerate(streets, 1):
            self.angles["place_road_%d_angle" % n] = ANGLES[self.arrow(c)]
        far, others = [], [start]
        for _ in range(6):
            if not kerb:
                break
            best = max(kerb, key=lambda c: (min(math.dist(c, o) for o in others), c))
            far.append(best)
            others.append(best)
        self.name("place_far_%d", far)

    def block(self, x, y):
        offset, blocks = self.m.get_column(x, y)
        return next(b for b in reversed(blocks) if tile_of(b[4]) and ground_type(b))

    def arrow(self, c):
        return self.block(*c)[5] & 15

    def straight(self, c, road):
        """A lane with one way on, the same for two cells before and behind: no junction, no bend."""
        way = self.arrow(c)
        if way not in STEPS:
            return False
        dx, dy = STEPS[way]
        return all((c[0] + dx * n, c[1] + dy * n) in road and self.arrow((c[0] + dx * n, c[1] + dy * n)) == way
                   for n in (-2, -1, 1, 2))

    def point(self, place):
        return (place[0], place[1], ground(self.m, *place) or 2.0)

    def name(self, pattern, cells):
        for n, (x, y) in enumerate(cells, 1):
            self.found[pattern % n] = self.point((x + 0.5, y + 0.5))

    @staticmethod
    def pick(cells, taken, count, apart):
        out = []
        for c in cells:
            if len(out) < count and all(math.dist(c, t) >= apart for t in taken):
                out.append(c)
                taken.append(c)
        return out

    @staticmethod
    def walk(cells, start):
        """How many steps away each cell is that can be reached on foot."""
        steps, line = {start: 0}, [start]
        for c in line:
            for dx, dy in STEPS.values():
                n = (c[0] + dx, c[1] + dy)
                if n in cells and n not in steps:
                    steps[n] = steps[c] + 1
                    line.append(n)
        return steps

    def source(self):
        lines = ["CONST %s = (%s, %s, %s)" % (name, *p) for name, p in self.found.items()]
        lines += ["CONST %s = %d" % pair for pair in self.angles.items()]
        return "\n".join(lines) + "\n"


class LevelScripts:
    """The scripts of a project (project.Project) on the level in its build/."""

    def __init__(self, project):
        self.project = project
        self.level = None  # (what the files were, the level's script, Places)

    @property
    def folder(self):
        return self.project.path("scripts")

    def files(self):
        """The names of the script files in the order they are compiled in."""
        if not os.path.isdir(self.folder):
            return []
        names = [n for n in os.listdir(self.folder) if n.lower().endswith(".mis") and os.path.isfile(os.path.join(self.folder, n))]
        return sorted(names, key=lambda n: (n == MAIN, n.lower(), n))

    def read(self, name):
        with open(os.path.join(self.folder, name), encoding="utf-8-sig") as source:
            return source.read()

    def write(self, name, text):
        os.makedirs(self.folder, exist_ok=True)
        path = os.path.join(self.folder, name)
        with open(path + ".new", "w", encoding="utf-8", newline="\n") as out:
            out.write(text)
        os.replace(path + ".new", path)

    def load_level(self):
        """-> (the generator's script, Places); read again only when the level is another one."""
        if not self.project.built():
            raise RuntimeError("the level has not been generated yet")
        paths = [self.project.path("build", "testmap" + e) for e in (".mis", ".gmp")]
        state = [(p, os.stat(p).st_mtime_ns, os.path.getsize(p)) for p in paths]
        if not self.level or self.level[0] != state:
            script = open(paths[0], encoding="ascii").read()
            start = re.search(r"PLAYER_PED\s+\w+\s*=\s*\(\s*([\d.]+)\s*,\s*([\d.]+)", script)
            self.level = (state, script, Places(MapFile.read(paths[1]), (float(start.group(1)), float(start.group(2)))))
        return self.level[1:]

    def compile(self, texts=None):
        """All of it as one program -> missionscript.Program, or ScriptError. `texts`: {file: what it says now}, for files
        that are being edited; without it they are read."""
        script, places = self.load_level()
        if texts is None:
            texts = {name: self.read(name) for name in self.files()}
        program = compile_script((LEVEL, script), (PLACES, places.source()), *texts.items(),
                                 ground=lambda x, y: ground(places.m, x, y))
        self.check(program, places.m)
        for number, text in program.texts.items():
            missing = gametext.encode(text)[1]
            if missing:
                program.warnings.append("tekst „%s”: gra nie ma znaków %s" % (text[:40], " ".join(missing)))
        return program

    @staticmethod
    def check(program, m):
        """What only the map can tell, and the game would end on: a gang's phone has to stand in a gang's zone."""
        problems, phones = [], {}
        colours = {v: n for n, v in commands.names("object").items() if n.startswith("PHONE_")}
        gangs = [z for z in m.zones if z[0] == GANG_ZONE]
        for made in program.made:
            colour = made.command.kind == "obj" and colours.get(made.values.get("model"))
            if not colour:
                continue
            x, y = (v / commands.FIX for v in made.values["pos"][:2])
            gang = next((z[5] for z in gangs if z[1] <= x < z[1] + z[3] and z[2] <= y < z[2] + z[4]), None)
            phones[gang, colour] = phones.get((gang, colour), 0) + 1
            if not gang:
                text = "%s to telefon gangu, a tu nie ma terenu gangu: użyj PHONE" % colour
            elif phones[gang, colour] > 2:
                text = "gang %s ma już dwa telefony %s, więcej nie może" % (gang, colour)
            else:
                continue
            problems.append(Problem(made.token.line, made.token.column, text, made.token.file))
        if problems:
            raise ScriptError(problems)

    def install(self, data):
        """Puts the program into the game folder's data; what is there before is a link to the game's file or an earlier build."""
        jobs = os.path.join(data, "testmap")
        if os.path.islink(jobs):
            raise RuntimeError("%s is a link, not a folder of the project" % jobs)
        if os.path.isdir(jobs):
            shutil.rmtree(jobs)
        if not self.files():
            return None  # the generator's own testmap.scr stays
        program = self.compile()
        with open(os.path.join(data, "testmap.scr"), "wb") as out:
            out.write(program.main)
        if program.missions:
            os.makedirs(jobs)
            for name, body in program.missions.items():
                with open(os.path.join(jobs, name + ".SCR"), "wb") as out:
                    out.write(body)
        if program.texts:
            for name in gametext.files(self.project.data_dir):
                gametext.add(os.path.join(self.project.data_dir, name), os.path.join(data, name), program.texts)
        return program


def game_scripts(data):
    """The scripts of the game: {name: path}; those that are a city and its jobs first."""
    found = {os.path.splitext(n)[0].lower(): os.path.join(data, n) for n in os.listdir(data) if n.lower().endswith(".scr")}
    folders = {n.lower() for n in os.listdir(data) if os.path.isdir(os.path.join(data, n))}
    return dict(sorted(found.items(), key=lambda kv: (kv[0] not in folders, kv[0])))


def game_source(data, script):
    """A script of the game as source, what its texts say beside them."""
    path = script if os.path.isfile(script) else game_scripts(data).get(os.path.splitext(script)[0].lower())
    if not path:
        raise ValueError("there is no script %s in %s" % (script, data))
    texts = os.path.join(data, "e.gxt")
    main, jobs = decompiler.read_files(path)
    return decompiler.decompile(main, jobs, gametext.script_texts(texts) if os.path.isfile(texts) else None)


__all__ = ["LevelScripts", "Places", "ScriptError", "ground", "MAIN", "LEVEL", "PLACES", "game_scripts",
           "game_source"]
