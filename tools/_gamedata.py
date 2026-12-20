"""Where the game's files live, without assuming a `GTA2 DATA` folder next to the repository.

The port chooses its game folder in this order (port/setup/setup.cpp, GameFolder): `--data <folder>`, `$GTA2_DIR`,
`$RECOMPLAUNCHER_DATA`, the current or executable folder if it holds `data/fstyle.sty`, else the per-user folder
the first-start setup fills (`~/.local/share/reG2/` on Linux, `%APPDATA%\\reG2\\` on Windows,
`~/Library/Application Support/reG2/` on macOS). The game data lives in `data/` inside that folder; the tools read
the same variables and the same per-user location.
"""
import os
import sys


def per_user_game_dirs():
    """The per-user reG2 folder(s) where the first-start setup installs the game data."""
    home = os.path.expanduser("~")
    if sys.platform == "win32":
        base = os.environ.get("APPDATA") or os.path.join(home, "AppData", "Roaming")
        return [os.path.join(base, "reG2")]
    if sys.platform == "darwin":
        return [os.path.join(home, "Library", "Application Support", "reG2")]
    base = os.environ.get("XDG_DATA_HOME") or os.path.join(home, ".local", "share")
    dirs = [os.path.join(base, "reG2")]
    flatpak = os.path.join(home, ".var", "app", "io.github.reG2_project.reG2", "data", "reG2")
    if flatpak not in dirs:
        dirs.append(flatpak)
    return dirs


def as_game_folder(path):
    """The folder holding `data/`; accepts the game folder or its `data` folder itself."""
    path = os.path.abspath(os.path.expanduser(str(path)))
    if os.path.isfile(os.path.join(path, "fstyle.sty")):
        return os.path.dirname(path)
    return path


def game_dir(override=None):
    """The game folder: an explicit path, `$GTA2_DIR`, `$RECOMPLAUNCHER_DATA`, else the per-user reG2 folder."""
    if override:
        return as_game_folder(override)
    for name in ("GTA2_DIR", "RECOMPLAUNCHER_DATA"):
        value = os.environ.get(name)
        if value:
            return as_game_folder(value)
    return as_game_folder(per_user_game_dirs()[0])


def game_roots():
    """Every place the game data may be: the environment variables, then the per-user reG2 folder(s)."""
    roots = []
    for name in ("GTA2_DIR", "RECOMPLAUNCHER_DATA"):
        value = os.environ.get(name)
        if value:
            path = as_game_folder(value)
            if path not in roots:
                roots.append(path)
    for path in per_user_game_dirs():
        path = as_game_folder(path)
        if path not in roots:
            roots.append(path)
    return roots
