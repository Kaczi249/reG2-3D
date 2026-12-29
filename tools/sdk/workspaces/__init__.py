"""The SDK's workspaces: every module of this folder that defines a class `WORKSPACE` is one tab of the tool.

To add one drop a module here:

    class Sounds(Workspace):
        id, title, hint, order = "sounds", "Dźwięki", "Dźwięki poziomu", 50

        def build(self):                # called once, when the tab is first opened; -> the widget
            return QtWidgets.QListWidget()

        def activated(self): ...        # each time the tab is shown
        def project_changed(self): ...  # another project was opened, or its level was generated again

    WORKSPACE = Sounds

`self.sdk` is the main window (app.SdkWindow): `project`, `message(text)`, `show_workspace(id)`, `play()`, and the
signals `level_changed` and `game_changed` (`game` is the running game or None).
"""
import importlib
import pkgutil


class Workspace:
    id, title, hint, order = "", "", "", 100

    def __init__(self, sdk):
        self.sdk = sdk
        self.widget = None

    def open(self):
        if self.widget is None:
            self.widget = self.build()
        return self.widget

    def build(self):
        raise NotImplementedError

    def menus(self):
        """QMenus the main menu bar shows while the workspace is in front."""
        return []

    def activated(self):
        pass

    def deactivated(self):
        pass

    def project_changed(self):
        pass

    def before_play(self):
        """The game is about to start: save what it reads; -> False to stop it."""
        return True

    def leaving_project(self):
        """Another project comes, or the window closes: ask about what is not saved; -> False to stay."""
        return True

    def closing(self):
        """The window closes; -> False to keep it open."""
        return True


def discover():
    """The workspace classes in tab order."""
    found = []
    for module in pkgutil.iter_modules(__path__):
        cls = getattr(importlib.import_module(__name__ + "." + module.name), "WORKSPACE", None)
        if cls:
            found.append(cls)
    return sorted(found, key=lambda c: (c.order, c.id))
