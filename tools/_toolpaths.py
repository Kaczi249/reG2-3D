"""Adds the tool folders (`atlas`, `cars`, `models`, `audit`, `editor3d`, `testmap`) to `sys.path`.

The scripts share modules across folders (the car tools import `atlas` and `vehicle_types`, the audits import each
other), so every script under `tools/` starts with a two-line prelude that imports this file:

    import os, sys
    sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    import _toolpaths  # noqa: F401  (adds the folders below to sys.path)

Running a script adds only its own folder to `sys.path`; this is what makes the other folders' modules importable.
"""
import os
import sys

_TOOLS = os.path.dirname(os.path.abspath(__file__))
for _name in ("atlas", "cars", "models", "audit", "editor3d", "testmap"):
    _path = os.path.join(_TOOLS, _name)
    if os.path.isdir(_path) and _path not in sys.path:
        sys.path.append(_path)
