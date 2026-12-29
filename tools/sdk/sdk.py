#!/usr/bin/env python3
"""reG2-3D SDK: the level generator, the 3D map editor, the model viewer and the mission scripts in one tool.

    python3 tools/sdk/sdk.py                                  the window (needs PySide6 and numpy)
    python3 tools/sdk/sdk.py --workspace models               ... on another tab: level, world, models, scripts
    python3 tools/sdk/sdk.py generate <folder> --seed 1234    makes the project if it is new, builds its level, checks it
    python3 tools/sdk/sdk.py check <folder>                   builds it again in memory: is the level in build/ still that one?
    python3 tools/sdk/sdk.py compile <folder>                 the project's scripts: their faults, line by line
    python3 tools/sdk/sdk.py decompile ste                    a script of the game (or a .scr file) as source, with its jobs
    python3 tools/sdk/sdk.py play <folder>                    the game on the level
    python3 tools/sdk/sdk.py tour <folder>                    screenshots of the level's viewpoints from a hidden game

A project is a folder (project.py); the generator is levelgen.py; a tab of the window is a module in workspaces/. The game
data is only read. The commands need no more than Python itself.
"""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _toolpaths  # noqa: E402,F401
import _gamedata  # noqa: E402
import levelgen  # noqa: E402
import levelscripts  # noqa: E402
from missionscript import ScriptError  # noqa: E402
from project import FILE, Project  # noqa: E402


def report(result):
    for key, value in result.summary.items():
        print("%-10s %s" % (key, ", ".join("%s %d" % kv for kv in value.items()) if isinstance(value, dict) else value))
    for fault in result.faults:
        print("  WRONG  " + fault)
    print("map check: %s" % ("%d faults" % len(result.faults) if result.faults else "clean"))
    return 1 if result.faults else 0


def generate(args):
    chosen = {name: getattr(args, name) for name in ("seed", *levelgen.CHOICES) if getattr(args, name) is not None}
    if os.path.isfile(os.path.join(args.folder, FILE)):
        project = Project.load(args.folder, args.data)
        project.settings = levelgen.Settings.from_dict({**project.settings.to_dict(), **chosen})
    else:
        project = Project.create(args.folder, args.name, levelgen.Settings(**chosen), args.data)
    return report(project.generate())


def check(args):
    project = Project.load(args.folder, args.data)
    if not project.up_to_date():
        print("the level in build/ is not the one of the project's settings: generate it")
        return 1
    result = levelgen.generate(project.settings, levelgen.MapFile.read(os.path.join(project.data_dir, levelgen.STYLE + ".gmp")))
    built = levelgen.MapFile.read(project.path("build", "testmap.gmp"))
    same = (built.columns, built.zones, built.extra) == (result.map.columns, result.map.zones, result.map.extra) \
        and open(project.path("build", "testmap.mis"), encoding="ascii").read() == result.script
    print("build/ holds exactly what the seed gives" if same else "build/ DIFFERS from what the seed gives")
    return report(result) or (0 if same else 1)


def compile_project(args):
    project = Project.load(args.folder, args.data)
    try:
        program = project.scripts.compile()
    except ScriptError as error:
        print(error)
        return 1
    for warning in program.warnings:
        print("uwaga: %s" % warning)
    print("%d files, %d commands, %d missions, %d texts" % (len(project.scripts.files()), program.commands,
                                                            len(program.missions), len(program.texts)))
    return 0


def decompile(args):
    """Prints the source of a script; the game's own files are only read."""
    text = levelscripts.game_source(os.path.join(_gamedata.game_dir(args.data), "data"), args.script)
    if args.out:
        with open(args.out, "w", encoding="utf-8", newline="\n") as out:
            out.write(text)
    else:
        sys.stdout.write(text)
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--data", default=None, help="game folder (default: $GTA2_DIR, $RECOMPLAUNCHER_DATA or the per-user reG2 folder)")
    parser.add_argument("--project", default=None, help="the project the window opens (default: the last one)")
    parser.add_argument("--workspace", default="level", choices=("level", "world", "models", "scripts"))
    commands = parser.add_subparsers(dest="command")
    make = commands.add_parser("generate", help="build a project's level")
    make.add_argument("folder")
    make.add_argument("--name", default=None)
    make.add_argument("--seed", default=None, help="a number or any text")
    for name, values in levelgen.CHOICES.items():
        make.add_argument("--" + name, choices=values, default=None)
    commands.add_parser("check", help="check the level and that the seed still gives it").add_argument("folder")
    commands.add_parser("compile", help="check a project's scripts").add_argument("folder")
    show = commands.add_parser("decompile", help="a script of the game as source")
    show.add_argument("script", help="its name (ste, bil, wil, ...) or a .scr file")
    show.add_argument("--out", default=None, help="write it to this file")
    for name, text in (("play", "play the level"), ("tour", "photograph the level with a hidden game")):
        sub = commands.add_parser(name, help=text)
        sub.add_argument("folder")
        sub.add_argument("--binary", default=None, help="reG23D to run (default: release/release-<host>/reG23D)")
    args = parser.parse_args(argv)
    try:
        if args.command == "generate":
            return generate(args)
        if args.command == "check":
            return check(args)
        if args.command == "compile":
            return compile_project(args)
        if args.command == "decompile":
            return decompile(args)
        if args.command == "play":
            return Project.load(args.folder, args.data).play(args.binary).wait()
        if args.command == "tour":
            return Project.load(args.folder, args.data).tour(args.binary)
        project = Project.load(args.project, args.data) if args.project else None
    except (OSError, ValueError, KeyError, RuntimeError, ScriptError) as error:
        print("error: %s" % error, file=sys.stderr)
        return 1
    try:
        import app
    except ImportError as error:
        print("the window needs PySide6 and numpy (pip install PySide6 numpy): %s" % error, file=sys.stderr)
        return 1
    return app.run(project, args.workspace, args.data)


if __name__ == "__main__":
    sys.exit(main())
