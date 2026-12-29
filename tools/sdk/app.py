"""The SDK's window: one project, one tab per workspace (see workspaces/__init__.py)."""
import os
import sys

from PySide6 import QtCore, QtGui, QtWidgets
from PySide6.QtOpenGLWidgets import QOpenGLWidget

import project as projects
import workspaces


class SdkWindow(QtWidgets.QMainWindow):
    level_changed = QtCore.Signal()
    game_changed = QtCore.Signal()  # the game was started or it ended

    def __init__(self, project, data=None):
        super().__init__()
        self.project, self.data = project, data
        self.game = None
        self.game_watch = QtCore.QTimer(self)
        self.game_watch.timeout.connect(self.watch_game)
        self.resize(1480, 920)
        self.pages = QtWidgets.QStackedWidget()
        self.setCentralWidget(self.pages)
        # A window that gets its first OpenGL widget while it is open is made anew by Qt and blinks: this one is there from the start.
        seed = QOpenGLWidget(self)
        seed.setGeometry(0, 0, 1, 1)
        seed.lower()
        self.modules = {}
        self.current = None
        self.build_menu()
        tabs = QtWidgets.QToolBar("Moduły")
        tabs.setMovable(False)
        tabs.setToolButtonStyle(QtCore.Qt.ToolButtonStyle.ToolButtonTextOnly)
        self.addToolBar(tabs)
        group = QtGui.QActionGroup(self)
        self.tabs = {}
        for n, cls in enumerate(workspaces.discover()):
            action = QtGui.QAction(cls.title, self, checkable=True)
            action.setToolTip("%s (F%d)" % (cls.hint, n + 1))
            action.setShortcut(QtGui.QKeySequence("F%d" % (n + 1)))
            action.triggered.connect(lambda _=False, i=cls.id: self.show_workspace(i))
            group.addAction(action)
            tabs.addAction(action)
            self.tabs[cls.id] = action
            self.modules[cls.id] = cls(self)
        font = tabs.font()
        font.setPointSizeF(font.pointSizeF() * 1.15)
        tabs.setFont(font)
        self.statusBar()
        self.retitle()

    def build_menu(self):
        menu = self.menuBar().addMenu("Projekt")
        for text, keys, slot in (("Nowy…", "Ctrl+N", self.new_project), ("Otwórz…", "Ctrl+Shift+O", self.open_project),
                                 (None, None, None), ("Koniec", "Ctrl+Q", self.close)):
            if text is None:
                menu.addSeparator()
                continue
            action = menu.addAction(text)
            action.setShortcut(QtGui.QKeySequence(keys))
            action.triggered.connect(lambda _=False, s=slot: s())

    def retitle(self):
        self.setWindowTitle("%s — reG2-3D SDK" % self.project.name)

    def message(self, text):
        self.statusBar().showMessage(text, 15000)

    # -- workspaces ----------------------------------------------------------------------------------------------------

    def show_workspace(self, name):
        module = self.modules[name]
        if module is self.current:
            return module
        if module.widget is None:
            QtWidgets.QApplication.setOverrideCursor(QtCore.Qt.CursorShape.WaitCursor)
            try:
                self.pages.addWidget(module.open())
                for menu in module.menus():
                    self.menuBar().addMenu(menu)
            finally:
                QtWidgets.QApplication.restoreOverrideCursor()
        if self.current is not None:
            self.current.deactivated()
        self.current = module
        for other in self.modules.values():
            if other.widget is not None:
                for menu in other.menus():
                    menu.menuAction().setVisible(other is module)
        self.tabs[name].setChecked(True)
        self.pages.setCurrentWidget(module.widget)
        module.activated()
        return module

    def level_generated(self):
        self.remember()
        for module in self.modules.values():
            module.project_changed()
        self.level_changed.emit()

    # -- the game ------------------------------------------------------------------------------------------------------

    def play(self):
        """The game on the project's level, with everything that is open in the workspaces saved first."""
        if self.game is not None or not all(m.before_play() for m in self.modules.values()):
            return
        try:
            self.game = self.project.play()
        except projects.ScriptError as error:
            self.message("Skrypty mają błędy: %s" % error.problems[0])
            self.show_workspace("scripts").show_problems(error.problems)
            return
        except Exception as error:  # whatever it is, the window has to say it
            self.message("Gra nie wystartowała: %s" % error)
            return
        self.game_watch.start(500)
        self.message("Gra uruchomiona na tym poziomie")
        self.game_changed.emit()

    def watch_game(self):
        code = self.game.poll()
        if code is not None:
            self.game_watch.stop()
            self.game = None
            self.message("Gra zakończona" if code == 0 else "Gra zakończyła się błędem (kod %d)" % code)
            self.game_changed.emit()

    # -- projects ------------------------------------------------------------------------------------------------------

    def remember(self):
        settings().setValue("project", self.project.folder)

    def set_project(self, project):
        if not all([m.leaving_project() for m in self.modules.values()]):
            return
        self.project = project
        self.remember()
        self.retitle()
        for module in self.modules.values():
            module.project_changed()

    def new_project(self):
        name, ok = QtWidgets.QInputDialog.getText(self, "Nowy projekt", "Nazwa projektu:")
        if not ok or not name.strip():
            return
        folder = os.path.join(projects.projects_dir(), projects.folder_name(name))
        try:
            self.set_project(projects.Project.create(folder, name.strip(), data=self.data))
            self.message("Projekt w folderze %s" % folder)
        except OSError as error:
            QtWidgets.QMessageBox.warning(self, "Nowy projekt", "Nie udało się utworzyć projektu:\n%s" % error)

    def open_project(self):
        start = projects.projects_dir() if os.path.isdir(projects.projects_dir()) else os.path.expanduser("~")
        path, _ = QtWidgets.QFileDialog.getOpenFileName(self, "Otwórz projekt", start, "Projekt SDK (%s)" % projects.FILE)
        if not path:
            return
        try:
            self.set_project(projects.Project.load(path, self.data))
        except (OSError, ValueError, KeyError) as error:
            QtWidgets.QMessageBox.warning(self, "Otwórz projekt", "To nie jest projekt SDK:\n%s" % error)

    def closeEvent(self, event):
        if all([m.leaving_project() for m in self.modules.values()]) and all([m.closing() for m in self.modules.values()]):
            event.accept()
        else:
            event.ignore()


def settings():
    return QtCore.QSettings("reG2-3D", "SDK")


def first_project(data=None):
    """The project of the last time, else a fresh one; it gets its folder when its level is generated."""
    last = settings().value("project")
    if last:
        try:
            return projects.Project.load(last, data)
        except (OSError, ValueError, KeyError):
            pass
    folder = os.path.join(projects.projects_dir(), "Mój poziom")
    try:
        return projects.Project.load(folder, data)
    except (OSError, ValueError, KeyError):
        return projects.Project(folder, "Mój poziom", projects.levelgen.Settings(), data)


def make_application():
    QtCore.QCoreApplication.setAttribute(QtCore.Qt.ApplicationAttribute.AA_UseDesktopOpenGL)
    fmt = QtGui.QSurfaceFormat()
    fmt.setVersion(3, 3)
    fmt.setProfile(QtGui.QSurfaceFormat.OpenGLContextProfile.CoreProfile)
    fmt.setDepthBufferSize(24)
    fmt.setSamples(4)
    QtGui.QSurfaceFormat.setDefaultFormat(fmt)
    app = QtWidgets.QApplication(sys.argv[:1])
    app.setApplicationName("reG2-3D SDK")
    return app


def run(project=None, workspace="level", data=None):
    app = make_application()
    window = SdkWindow(project or first_project(data), data)
    window.show_workspace(workspace)
    window.show()
    return app.exec()
