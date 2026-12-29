"""Where the game's files live, without assuming a `GTA2 DATA` folder next to the repository.

The port chooses its game folder in this order (port/setup/setup.cpp, GameFolder): `--data <folder>`, `$GTA2_DIR`,
`$RECOMPLAUNCHER_DATA`, the current or executable folder if it holds `data/fstyle.sty`, else the per-user folder
the first-start setup fills (`~/.local/share/reG2-3D/` on Linux, `%APPDATA%\\reG2-3D\\` on Windows,
`~/Library/Application Support/reG2-3D/` on macOS). The game data lives in `data/` inside that folder; the tools read
the same variables and the same per-user location.
"""
import os
import sys


# reG2-3D's own folder, then upstream reG2's (ours up to 0.1.3), used only while the first holds no game data
USER_FOLDERS = ("reG2-3D", "reG2")


def per_user_game_dirs():
    """The per-user folders that may hold the game data, the one the first-start setup fills first."""
    home = os.path.expanduser("~")
    if sys.platform == "win32":
        base = os.environ.get("APPDATA") or os.path.join(home, "AppData", "Roaming")
        return [os.path.join(base, name) for name in USER_FOLDERS]
    if sys.platform == "darwin":
        return [os.path.join(home, "Library", "Application Support", name) for name in USER_FOLDERS]
    base = os.environ.get("XDG_DATA_HOME") or os.path.join(home, ".local", "share")
    dirs = [os.path.join(base, name) for name in USER_FOLDERS]
    flatpak = os.path.join(home, ".var", "app", "io.github.reG2_project.reG2", "data", "reG2-3D")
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
    """The game folder: an explicit path, `$GTA2_DIR`, `$RECOMPLAUNCHER_DATA`, else the first per-user folder with
    the game data."""
    if override:
        return as_game_folder(override)
    for name in ("GTA2_DIR", "RECOMPLAUNCHER_DATA"):
        value = os.environ.get(name)
        if value:
            return as_game_folder(value)
    dirs = per_user_game_dirs()
    for path in dirs:
        if os.path.isfile(os.path.join(path, "data", "fstyle.sty")):
            return path
    return dirs[0]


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
