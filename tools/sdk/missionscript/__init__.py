"""The mission script language of the SDK: compiler, decompiler, the table of the commands, the game's texts.

    commands.py     every command the game runs: its id, the layout of its body, its arguments, what it does
    compiler.py     .mis source -> the .scr files the game loads
    decompiler.py   a .scr of the game -> .mis source that compiles to the same program
    gametext.py     the game's text files (.gxt): the texts of a script beside the game's own
"""
from .compiler import Program, ScriptError, compile_script  # noqa: F401
