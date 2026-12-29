"""The World workspace: the 3D map editor (tools/editor3d) on the project's level or on a map of the game."""
import argparse
import os

from PySide6 import QtCore

import levelgen
import mapeditor3d
from workspaces import Workspace


class World(Workspace):
    id, title, hint, order = "world", "Świat", "Mapa w 3D: oglądanie i malowanie ścian", 20

    def build(self):
        args = argparse.Namespace(map=None, data=self.sdk.data, edits=None, rebuild_atlas=False, mesh=None)
        self.editor = mapeditor3d.EditorWindow(args, embedded=True)
        self.editor.setWindowFlags(QtCore.Qt.WindowType.Widget)
        self.editor.models_wanted.connect(lambda: self.sdk.show_workspace("models"))
        self.shown = None  # what the editor has open: (gmp, its time)
        file_menu = self.editor.menuBar().actions()[0].menu()
        level = file_menu.addAction("Otwórz poziom projektu")
        level.triggered.connect(lambda: self.open_project_level(True))
        file_menu.insertAction(file_menu.actions()[0], level)
        self._menus = [a.menu() for a in self.editor.menuBar().actions()]
        self.editor.menuBar().hide()
        return self.editor

    def menus(self):
        return self._menus

    def open_project_level(self, asked=False):
        project = self.sdk.project
        if not project.built():
            if asked:
                self.sdk.message("Projekt nie ma jeszcze poziomu — wygeneruj go w zakładce Poziom")
            return False
        gmp = project.path("build", "testmap.gmp")
        now = (gmp, os.stat(gmp).st_mtime_ns)
        if now != self.shown or asked:
            os.makedirs(project.path("edits"), exist_ok=True)
            if not self.editor.open_level("testmap", gmp, levelgen.STYLE, project.path("build", "testmap.scr"),
                                          project.edits_path()):
                return False
            self.shown = now
            self.editor.goto_spawn()
        return True

    def activated(self):
        if self.editor.map is None or self.showing_project():
            if not self.open_project_level() and self.editor.map is None and self.editor.map_name:
                self.editor.open_map(self.editor.map_name)
        self.editor.view.setFocus()

    def showing_project(self):
        """Whether the open map is a project's level and not one of the game's."""
        return self.shown is not None and self.editor.map.path == self.shown[0]

    def project_changed(self):
        if self.widget is not None and self.widget.isVisible():
            self.activated()

    def closing(self):
        if self.widget is not None:
            self.editor.close()
        return True


WORKSPACE = World
