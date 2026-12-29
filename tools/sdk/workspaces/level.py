"""The Level workspace: the generator's settings, a plan of the result, and the way into the game."""
import random

from PySide6 import QtCore, QtGui, QtWidgets

import levelgen
from workspaces import Workspace

LABELS = {
    "size": ("Rozmiar", {"small": "mały", "medium": "średni", "large": "duży"}),
    "islands": ("Wyspy", {"auto": "z ziarna"}),
    "river": ("Rzeka", {"auto": "z ziarna", "yes": "tak", "no": "nie"}),
    "flyovers": ("Estakady", {"auto": "z ziarna", "no": "bez"}),
    "character": ("Charakter", {"auto": "z ziarna", "mixed": "mieszany", "downtown": "śródmieście", "residential": "osiedla",
                                "industrial": "przemysł"}),
}
LOTS = {"downtown": "wieżowce", "shops": "sklepy", "mixed": "zabudowa", "homes": "domy", "park": "parki", "docks": "doki",
        "civic": "ratusz", "carpark": "parkingi", "green": "skwery"}


class Worker(QtCore.QThread):
    """Generates in the background, so that the window stays alive."""

    done = QtCore.Signal(object, str)

    def __init__(self, project, parent=None):
        super().__init__(parent)
        self.project = project

    def run(self):
        try:
            self.done.emit(self.project.generate(), "")
        except Exception as error:  # whatever it is, the window has to say it
            self.done.emit(None, str(error) or type(error).__name__)


class Plan(QtWidgets.QWidget):
    """The level from above."""

    def __init__(self, parent=None):
        super().__init__(parent)
        self.image = None
        self.setMinimumSize(320, 320)

    def show_bytes(self, data):
        size = levelgen.SIZE
        self.image = QtGui.QImage(data, size, size, size * 3, QtGui.QImage.Format.Format_RGB888).copy() if data else None
        self.update()

    def paintEvent(self, _event):
        painter = QtGui.QPainter(self)
        painter.fillRect(self.rect(), QtGui.QColor(24, 28, 34))
        if self.image is None:
            painter.setPen(QtGui.QColor(150, 160, 172))
            painter.drawText(self.rect(), QtCore.Qt.AlignmentFlag.AlignCenter, "Wpisz ziarno i naciśnij „Generuj”")
            return
        side = min(self.width(), self.height())
        box = QtCore.QRect((self.width() - side) // 2, (self.height() - side) // 2, side, side)
        painter.drawImage(box, self.image)


class Level(Workspace):
    id, title, hint, order = "level", "Poziom", "Generator poziomu z ziarna", 10

    def build(self):
        self.worker = None
        self.sdk.game_changed.connect(self.enable)
        root = QtWidgets.QWidget()
        row = QtWidgets.QHBoxLayout(root)
        side = QtWidgets.QWidget()
        side.setFixedWidth(330)
        column = QtWidgets.QVBoxLayout(side)
        column.setContentsMargins(0, 0, 0, 0)
        row.addWidget(side)
        self.plan = Plan()
        row.addWidget(self.plan, 1)

        form = QtWidgets.QFormLayout()
        column.addLayout(form)
        seed_row = QtWidgets.QHBoxLayout()
        self.seed = QtWidgets.QLineEdit()
        self.seed.setMaxLength(64)
        self.seed.setPlaceholderText("liczba albo dowolny tekst")
        self.seed.returnPressed.connect(self.generate)
        self.dice = QtWidgets.QPushButton("Losuj")
        self.dice.setToolTip("Nowe losowe ziarno i od razu nowy poziom")
        self.dice.clicked.connect(self.roll)
        seed_row.addWidget(self.seed, 1)
        seed_row.addWidget(self.dice)
        form.addRow("Ziarno", seed_row)
        self.boxes = {}
        for name, (label, words) in LABELS.items():
            box = QtWidgets.QComboBox()
            for value in levelgen.CHOICES[name]:
                box.addItem(words.get(value, value), value)
            self.boxes[name] = box
            form.addRow(label, box)

        self.go = QtWidgets.QPushButton("Generuj")
        self.go.setDefault(True)
        self.go.clicked.connect(self.generate)
        self.look = QtWidgets.QPushButton("Obejrzyj w 3D")
        self.look.clicked.connect(self.open_in_world)
        self.start = QtWidgets.QPushButton("Zagraj")
        self.start.clicked.connect(self.sdk.play)
        for button in (self.go, self.look, self.start):
            button.setMinimumHeight(34)
            column.addWidget(button)
        self.text = QtWidgets.QLabel()
        self.text.setWordWrap(True)
        self.text.setTextInteractionFlags(QtCore.Qt.TextInteractionFlag.TextSelectableByMouse)
        self.text.setAlignment(QtCore.Qt.AlignmentFlag.AlignTop)
        column.addWidget(self.text, 1)
        self.show_project()
        return root

    # -- the form ----------------------------------------------------------------------------------------------------

    def settings(self):
        return levelgen.Settings(seed=self.seed.text(), **{name: box.currentData() for name, box in self.boxes.items()})

    def show_project(self):
        project = self.sdk.project
        self.seed.setText(project.settings.seed)
        for name, box in self.boxes.items():
            box.setCurrentIndex(box.findData(getattr(project.settings, name)))
        info = project.built()
        try:
            self.plan.show_bytes(open(project.path("build", "plan.rgb"), "rb").read() if info else None)
        except OSError:
            self.plan.show_bytes(None)
        self.describe(info)
        self.enable()

    def describe(self, info):
        if not info:
            self.text.setText("Projekt nie ma jeszcze poziomu.")
            return
        s = info["summary"]
        lines = ["<b>Ziarno %s</b>" % escape(info["generator"]["seed"]),
                 "Charakter: %s" % LABELS["character"][1][s["character"]],
                 "Wyspy: %d, mosty przez cieśniny: %d" % (s["islands"], s["bridges"]),
                 "Rzeka: %s, estakady: %d" % ("tak" if s["river"] else "nie", s["flyovers"]),
                 "Skrzyżowania: %d (ze światłami %d)" % (s["junctions"], s["signals"]),
                 "Budynki: %d, latarnie i neony: %d" % (s["buildings"], s["lamps"]),
                 "Zaparkowane auta: %d, znajdźki: %d" % (s["cars"], s["pickups"]),
                 "Działki: " + ", ".join("%s %d" % (LOTS[k], n) for k, n in s["lots"].items())]
        faults = info["faults"]
        lines.append("<br><span style='color:#e06c5a'>Kontrola mapy: błędów %d</span>" % len(faults) if faults
                     else "<br><span style='color:#7fb069'>Kontrola mapy: bez błędów</span>")
        lines += [escape(f) for f in faults[:8]]
        self.text.setText("<br>".join(lines))

    def enable(self):
        busy, playing = self.worker is not None, self.sdk.game is not None
        self.go.setEnabled(not busy)
        self.dice.setEnabled(not busy)
        self.go.setText("Generuję…" if busy else "Generuj")
        built = bool(self.sdk.project.built())
        self.look.setEnabled(built and not busy)
        self.start.setEnabled(built and not busy and not playing)
        self.start.setText("Gra działa…" if playing else "Zagraj")

    # -- the work ----------------------------------------------------------------------------------------------------

    def roll(self):
        self.seed.setText(str(random.SystemRandom().randrange(10 ** 9)))
        self.generate()

    def generate(self):
        if self.worker is not None:
            return
        self.sdk.project.settings = self.settings()
        self.worker = Worker(self.sdk.project, self.widget)
        self.worker.done.connect(self.generated)
        self.worker.start()
        self.enable()

    def generated(self, result, error):
        self.worker.wait()
        project, self.worker = self.worker.project, None
        if error:
            self.sdk.message("Nie udało się wygenerować poziomu: %s" % error)
        elif project is self.sdk.project:
            self.sdk.message("Poziom gotowy: ziarno %s" % project.settings.seed)
            self.sdk.level_generated()
        self.show_project()

    def open_in_world(self):
        world = self.sdk.show_workspace("world")
        world.open_project_level(True)

    def project_changed(self):
        if self.widget is not None:
            self.show_project()

    def closing(self):
        if self.widget is not None and self.worker is not None:
            self.worker.wait()
        return True


def escape(text):
    return text.replace("&", "&amp;").replace("<", "&lt;")


WORKSPACE = Level
