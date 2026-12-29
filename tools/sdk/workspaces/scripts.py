"""The Scripts workspace: an editor for the project's scripts and missions, checked while they are written, with the game's own
scripts beside it to learn from."""
import os
import re

from PySide6 import QtCore, QtGui, QtWidgets

import _gamedata
import levelscripts
import scripttemplates
from missionscript import ScriptError, commands
from missionscript.compiler import KEYWORDS, KINDS
from workspaces import Workspace

INK = {"paper": "#1d2127", "text": "#d7dbe0", "margin": "#7b8490", "keyword": "#d58fd6", "order": "#7fb5e6", "question": "#e2b86b",
       "declaration": "#6fc7b0", "text_value": "#a5c77f", "number": "#d9a07a", "comment": "#7d8794", "fault": "#e06c5a"}
GROUPS = {"!": "polecenia", "?": "pytania (IF, WHILE)", "": "deklaracje"}


def colour(name):
    return QtGui.QColor(INK[name])


class Highlighter(QtGui.QSyntaxHighlighter):
    WORDS = re.compile(r'//.*|"(?:[^"\\]|\\.)*"?|\b0[xX][0-9a-fA-F]+\b|\b\d+(?:\.\d+)?\b|\b[A-Za-z_]\w*\b|/\*')

    def __init__(self, document):
        super().__init__(document)
        self.formats = {}
        for name in ("keyword", "order", "question", "declaration", "text_value", "number", "comment"):
            self.formats[name] = QtGui.QTextCharFormat()
            self.formats[name].setForeground(colour(name))
        self.formats["comment"].setFontItalic(True)

    def highlightBlock(self, text):
        self.setCurrentBlockState(0)
        at = 0
        if self.previousBlockState() == 1:  # inside /* ... */
            end = text.find("*/")
            if end < 0:
                self.setCurrentBlockState(1)
                self.setFormat(0, utf16(text), self.formats["comment"])
                return
            at = end + 2
            self.setFormat(0, utf16(text[:at]), self.formats["comment"])
        while (found := self.WORDS.search(text, at)):
            word, at = found.group(), found.end()
            if word == "/*":
                end = text.find("*/", at)
                at = len(text) if end < 0 else end + 2
                if end < 0:
                    self.setCurrentBlockState(1)
                kind = "comment"
            else:
                kind = self.kind(word)
            if kind:
                self.setFormat(utf16(text[:found.start()]), utf16(text[found.start():at]), self.formats[kind])

    @staticmethod
    def kind(word):
        if word[0] == '"':
            return "text_value"
        if word.startswith("//"):
            return "comment"
        if word[0].isdigit():
            return "number"
        upper = word.upper()
        if upper in KEYWORDS:
            return "keyword"
        if upper in commands.BY_NAME:
            return {"!": "order", "?": "question", "#": "keyword"}.get(commands.BY_NAME[upper][0].kind, "declaration")
        return None


def utf16(text):
    """The length as Qt counts it."""
    return len(text.encode("utf-16-le")) // 2


class Margin(QtWidgets.QWidget):
    def __init__(self, editor):
        super().__init__(editor)
        self.editor = editor

    def sizeHint(self):
        return QtCore.QSize(self.editor.margin_width(), 0)

    def paintEvent(self, event):
        self.editor.paint_margin(event)


class Editor(QtWidgets.QPlainTextEdit):
    """One script: line numbers, colours, marked faults, words offered while one is typed."""

    def __init__(self, text="", read_only=False, parent=None):
        super().__init__(parent)
        font = QtGui.QFontDatabase.systemFont(QtGui.QFontDatabase.SystemFont.FixedFont)
        font.setPointSizeF(max(font.pointSizeF(), 10.0))
        self.setFont(font)
        self.setLineWrapMode(QtWidgets.QPlainTextEdit.LineWrapMode.NoWrap)
        self.setTabStopDistance(4 * self.fontMetrics().horizontalAdvance(" "))
        palette = self.palette()
        palette.setColor(QtGui.QPalette.ColorRole.Base, colour("paper"))
        palette.setColor(QtGui.QPalette.ColorRole.Text, colour("text"))
        self.setPalette(palette)
        self.faults = {}  # line -> what is wrong
        self.words = []
        self.setPlainText(text)
        self.document().setModified(False)
        self.setReadOnly(read_only)
        if read_only:
            self.setTextInteractionFlags(QtCore.Qt.TextInteractionFlag.TextSelectableByMouse |
                                         QtCore.Qt.TextInteractionFlag.TextSelectableByKeyboard)
        self.highlighter = Highlighter(self.document())
        self.margin = Margin(self)
        self.blockCountChanged.connect(self.place_margin)
        self.updateRequest.connect(self.scroll_margin)
        self.completer = QtWidgets.QCompleter([], self)
        self.completer.setWidget(self)
        self.completer.setCaseSensitivity(QtCore.Qt.CaseSensitivity.CaseInsensitive)
        self.completer.activated.connect(self.complete)
        self.place_margin()

    # -- the margin --------------------------------------------------------------------------------------------------

    def margin_width(self):
        return self.fontMetrics().horizontalAdvance("9" * max(3, len(str(self.blockCount())))) + 18

    def place_margin(self, _count=0):
        self.setViewportMargins(self.margin_width(), 0, 0, 0)
        box = self.contentsRect()
        self.margin.setGeometry(box.left(), box.top(), self.margin_width(), box.height())

    def scroll_margin(self, rect, dy):
        if dy:
            self.margin.scroll(0, dy)
        else:
            self.margin.update(0, rect.y(), self.margin.width(), rect.height())

    def resizeEvent(self, event):
        super().resizeEvent(event)
        self.place_margin()

    def paint_margin(self, event):
        painter = QtGui.QPainter(self.margin)
        painter.fillRect(event.rect(), colour("paper").darker(112))
        painter.setFont(self.font())
        block = self.firstVisibleBlock()
        top = self.blockBoundingGeometry(block).translated(self.contentOffset()).top()
        while block.isValid() and top <= event.rect().bottom():
            height = self.blockBoundingRect(block).height()
            line = block.blockNumber() + 1
            if line in self.faults:
                painter.fillRect(QtCore.QRectF(0, top, 4, height), colour("fault"))
            painter.setPen(colour("fault") if line in self.faults else colour("margin"))
            painter.drawText(QtCore.QRectF(0, top, self.margin.width() - 8, height), QtCore.Qt.AlignmentFlag.AlignRight, str(line))
            top += height
            block = block.next()

    def mark(self, problems):
        """Shows the faults of this file: (line, column, text)."""
        self.faults, marks = {}, []
        for line, column, text in problems:
            block = self.document().findBlockByNumber(line - 1)
            if not block.isValid():
                continue
            self.faults.setdefault(line, text)
            source = block.text()
            word = re.compile(r'"[^"]*"?|\w+|\S').match(source, min(max(column - 1, 0), len(source)))
            cursor = QtGui.QTextCursor(block)
            start, end = word.span() if word else (len(source) - len(source.lstrip()), len(source))
            cursor.setPosition(block.position() + utf16(source[:start]))
            cursor.setPosition(block.position() + utf16(source[:end]), QtGui.QTextCursor.MoveMode.KeepAnchor)
            mark = QtWidgets.QTextEdit.ExtraSelection()
            mark.cursor = cursor
            mark.format.setUnderlineStyle(QtGui.QTextCharFormat.UnderlineStyle.WaveUnderline)
            mark.format.setUnderlineColor(colour("fault"))
            marks.append(mark)
        self.setExtraSelections(marks)
        self.margin.update()

    def viewportEvent(self, event):
        if event.type() == QtCore.QEvent.Type.ToolTip:
            line = self.cursorForPosition(event.pos()).blockNumber() + 1
            QtWidgets.QToolTip.showText(event.globalPos(), self.faults.get(line, ""), self)
            return True
        return super().viewportEvent(event)

    def go_to(self, line, column=1):
        block = self.document().findBlockByNumber(max(0, line - 1))
        if block.isValid():
            cursor = QtGui.QTextCursor(block)
            cursor.setPosition(block.position() + min(max(column - 1, 0), max(block.length() - 1, 0)))
            self.setTextCursor(cursor)
            self.centerCursor()
            self.setFocus()

    # -- writing -------------------------------------------------------------------------------------------------------

    def word_before(self):
        cursor = self.textCursor()
        text = cursor.block().text()[:cursor.positionInBlock()]
        if text.count('"') % 2 or "//" in text:
            return ""
        found = re.search(r"[A-Za-z_]\w*$", text)
        return found.group() if found else ""

    def keyPressEvent(self, event):
        popup = self.completer.popup()
        keys = QtCore.Qt.Key
        if popup.isVisible() and event.key() in (keys.Key_Return, keys.Key_Enter, keys.Key_Escape, keys.Key_Tab, keys.Key_Backtab):
            event.ignore()  # the list takes them
            return
        if self.isReadOnly():
            super().keyPressEvent(event)
            return
        asked = event.key() == keys.Key_Space and event.modifiers() & QtCore.Qt.KeyboardModifier.ControlModifier
        if event.key() in (keys.Key_Return, keys.Key_Enter):
            line = self.textCursor().block().text()[:self.textCursor().positionInBlock()]
            first = (re.match(r"\s*(\w+)", line) or [None, ""])[1].upper()
            deeper = first in ("IF", "ELSEIF", "ELSE", "WHILE", "WHILE_EXEC", "EXEC", "FUNCTION", "LEVELSTART", "MISSIONSTART", "MISSION")
            self.textCursor().insertText("\n" + re.match(r"\s*", line).group() + "    " * deeper)
            self.ensureCursorVisible()
            return
        if event.key() == keys.Key_Tab and not self.textCursor().hasSelection():
            self.textCursor().insertText(" " * (4 - self.textCursor().positionInBlock() % 4))
            return
        if event.key() in (keys.Key_Tab, keys.Key_Backtab):
            self.indent(event.key() == keys.Key_Backtab)
            return
        if not asked:
            super().keyPressEvent(event)
        word = self.word_before()
        if asked or (len(word) >= 3 and event.text() and (event.text().isalnum() or event.text() == "_")):
            self.offer(word)
        else:
            popup.hide()

    def indent(self, back):
        cursor = self.textCursor()
        first, last = (self.document().findBlock(p).blockNumber() for p in (cursor.selectionStart(), cursor.selectionEnd()))
        cursor.beginEditBlock()
        for number in range(first, last + 1):
            block = self.document().findBlockByNumber(number)
            edit = QtGui.QTextCursor(block)
            if back:
                spaces = min(4, len(block.text()) - len(block.text().lstrip(" ")))
                edit.movePosition(QtGui.QTextCursor.MoveOperation.Right, QtGui.QTextCursor.MoveMode.KeepAnchor, spaces)
                edit.removeSelectedText()
            else:
                edit.insertText("    ")
        cursor.endEditBlock()

    def offer(self, word):
        found = [w for w in self.words if w.lower().startswith(word.lower())]
        if not found or [w.lower() for w in found] == [word.lower()]:
            self.completer.popup().hide()
            return
        self.completer.setModel(QtCore.QStringListModel(found, self.completer))
        self.completer.setCompletionPrefix(word)
        popup = self.completer.popup()
        popup.setCurrentIndex(self.completer.completionModel().index(0, 0))
        box = self.cursorRect()
        box.translate(self.margin_width(), 0)
        box.setWidth(popup.sizeHintForColumn(0) + popup.verticalScrollBar().sizeHint().width() + 12)
        self.completer.complete(box)

    def complete(self, word):
        cursor = self.textCursor()
        cursor.movePosition(QtGui.QTextCursor.MoveOperation.Left, QtGui.QTextCursor.MoveMode.KeepAnchor, len(self.word_before()))
        cursor.insertText(word)
        self.setTextCursor(cursor)

    def insert(self, text):
        self.textCursor().insertText(text)
        self.setFocus()


class NewMission(QtWidgets.QDialog):
    """What a new job is to be, and what it is called."""

    def __init__(self, taken, parent=None):
        super().__init__(parent)
        self.setWindowTitle("Nowa misja")
        self.taken = {t.lower() for t in taken}
        form = QtWidgets.QFormLayout(self)
        self.kind = QtWidgets.QComboBox()
        for key, (label, _) in scripttemplates.JOBS.items():
            self.kind.addItem(label, key)
        self.name = QtWidgets.QLineEdit()
        self.name.setMaxLength(20)
        self.name.setValidator(QtGui.QRegularExpressionValidator(QtCore.QRegularExpression("[A-Za-z][A-Za-z0-9_]*")))
        self.title = QtWidgets.QLineEdit()
        self.title.setMaxLength(60)
        form.addRow("Rodzaj", self.kind)
        form.addRow("Nazwa w skrypcie", self.name)
        form.addRow("Tytuł na ekranie", self.title)
        self.said = QtWidgets.QLabel()
        self.said.setStyleSheet("color: %s" % INK["fault"])
        form.addRow(self.said)
        buttons = QtWidgets.QDialogButtonBox(QtWidgets.QDialogButtonBox.StandardButton.Ok |
                                             QtWidgets.QDialogButtonBox.StandardButton.Cancel)
        self.ok = buttons.button(QtWidgets.QDialogButtonBox.StandardButton.Ok)
        self.ok.setText("Utwórz")
        buttons.button(QtWidgets.QDialogButtonBox.StandardButton.Cancel).setText("Anuluj")
        buttons.accepted.connect(self.accept)
        buttons.rejected.connect(self.reject)
        form.addRow(buttons)
        self.kind.currentIndexChanged.connect(self.suggest)
        self.name.textChanged.connect(self.check)
        self.suggest()

    def suggest(self):
        kind, n = self.kind.currentData(), 1
        while "%s%d" % (kind, n) in self.taken:
            n += 1
        self.name.setText("%s%d" % (kind, n))
        self.title.setText(self.kind.currentText())

    def check(self):
        name = self.name.text()
        fault = "" if name else "podaj nazwę"
        if name.lower() in self.taken or name.upper() in commands.BY_NAME or name.upper() in KEYWORDS:
            fault = "ta nazwa jest już zajęta"
        self.said.setText(fault)
        self.ok.setEnabled(not fault)


class Scripts(Workspace):
    id, title, hint, order = "scripts", "Skrypty", "Skrypty i misje poziomu", 40

    def build(self):
        self.program, self.problems = None, []
        self.menu = None
        root = QtWidgets.QSplitter()
        root.addWidget(self.build_left())
        middle = QtWidgets.QSplitter(QtCore.Qt.Orientation.Vertical)
        self.tabs = QtWidgets.QTabWidget()
        self.tabs.setTabsClosable(True)
        self.tabs.setMovable(True)
        self.tabs.setDocumentMode(True)
        self.tabs.tabCloseRequested.connect(self.close_tab)
        self.tabs.currentChanged.connect(self.tab_shown)
        middle.addWidget(self.tabs)
        bottom = QtWidgets.QWidget()
        column = QtWidgets.QVBoxLayout(bottom)
        column.setContentsMargins(4, 2, 4, 2)
        self.usage = QtWidgets.QLabel(" ")
        self.usage.setTextFormat(QtCore.Qt.TextFormat.RichText)
        column.addWidget(self.usage)
        self.faults = QtWidgets.QListWidget()
        self.faults.itemActivated.connect(self.go_to_fault)
        self.faults.itemClicked.connect(self.go_to_fault)
        column.addWidget(self.faults)
        middle.addWidget(bottom)
        middle.setSizes([650, 150])
        root.addWidget(middle)
        root.addWidget(self.build_right())
        root.setStretchFactor(1, 1)
        root.setSizes([210, 900, 330])
        self.wait = QtCore.QTimer(root)
        self.wait.setSingleShot(True)
        self.wait.setInterval(350)
        self.wait.timeout.connect(self.check)
        self.sdk.game_changed.connect(self.enable)
        self.list_files()
        self.open_first()
        self.check()
        return root

    def build_left(self):
        side = QtWidgets.QWidget()
        column = QtWidgets.QVBoxLayout(side)
        column.setContentsMargins(4, 4, 0, 4)
        self.files = QtWidgets.QTreeWidget()
        self.files.setHeaderHidden(True)
        self.files.itemActivated.connect(self.open_item)
        self.files.itemClicked.connect(self.open_item)
        self.files.setContextMenuPolicy(QtCore.Qt.ContextMenuPolicy.CustomContextMenu)
        self.files.customContextMenuRequested.connect(self.file_menu)
        column.addWidget(self.files, 1)
        for text, tip, slot in (("Nowa misja…", "Gotowa, działająca misja do przerobienia", self.new_mission),
                                ("Nowy plik…", "Pusty plik skryptu", self.new_file),
                                ("Zapisz (Ctrl+S)", "Zapisuje wszystkie otwarte skrypty", self.save_all)):
            button = QtWidgets.QPushButton(text)
            button.setToolTip(tip)
            button.clicked.connect(lambda _=False, s=slot: s())
            column.addWidget(button)
        save = QtGui.QShortcut(QtGui.QKeySequence("Ctrl+S"), side)
        save.activated.connect(self.save_all)
        self.start = QtWidgets.QPushButton("Zagraj")
        self.start.setMinimumHeight(34)
        self.start.clicked.connect(self.sdk.play)
        column.addWidget(self.start)
        return side

    def build_right(self):
        tabs = QtWidgets.QTabWidget()
        page = QtWidgets.QWidget()
        column = QtWidgets.QVBoxLayout(page)
        column.setContentsMargins(4, 4, 4, 4)
        self.search = QtWidgets.QLineEdit()
        self.search.setPlaceholderText("Szukaj polecenia: nazwa albo opis")
        self.search.setClearButtonEnabled(True)
        self.search.textChanged.connect(self.list_commands)
        column.addWidget(self.search)
        self.orders = QtWidgets.QTreeWidget()
        self.orders.setHeaderHidden(True)
        self.orders.currentItemChanged.connect(lambda item, _: self.explain(item))
        self.orders.itemDoubleClicked.connect(self.insert_command)
        column.addWidget(self.orders, 1)
        self.help = QtWidgets.QLabel("Dwuklik wstawia polecenie do skryptu.")
        self.help.setWordWrap(True)
        self.help.setTextInteractionFlags(QtCore.Qt.TextInteractionFlag.TextSelectableByMouse)
        self.help.setMinimumHeight(110)
        self.help.setAlignment(QtCore.Qt.AlignmentFlag.AlignTop)
        column.addWidget(self.help)
        tabs.addTab(page, "Polecenia")
        self.known = QtWidgets.QTreeWidget()
        self.known.setHeaderHidden(True)
        self.known.setToolTip("Dwuklik wstawia nazwę do skryptu")
        self.known.itemDoubleClicked.connect(self.insert_name)
        tabs.addTab(self.known, "Nazwy")
        self.list_commands("")
        return tabs

    # -- files -----------------------------------------------------------------------------------------------------------

    @property
    def scripts(self):
        return self.sdk.project.scripts

    def list_files(self):
        self.files.clear()

        def group(title, names, opened):
            top = QtWidgets.QTreeWidgetItem([title])
            top.setFlags(QtCore.Qt.ItemFlag.ItemIsEnabled)
            self.files.addTopLevelItem(top)
            for name, key in names:
                item = QtWidgets.QTreeWidgetItem([name])
                item.setData(0, QtCore.Qt.ItemDataRole.UserRole, key)
                top.addChild(item)
            top.setExpanded(opened)
        group("Projekt", [(n, ("own", n)) for n in reversed(self.scripts.files())], True)
        group("Z generatora", [("obiekty poziomu", ("made", levelscripts.LEVEL)), ("miejsca na mapie", ("made", levelscripts.PLACES))], True)
        try:
            game = levelscripts.game_scripts(self.data_dir())
        except OSError:
            game = {}
        group("Skrypty gry (do podglądu)", [(n, ("game", n)) for n in game], False)

    def data_dir(self):
        return os.path.join(_gamedata.game_dir(self.sdk.data), "data")

    def open_item(self, item, _column=0):
        key = item.data(0, QtCore.Qt.ItemDataRole.UserRole)
        if key:
            self.open_file(tuple(key))

    def find(self, key):
        return next((n for n in range(self.tabs.count()) if self.tabs.widget(n).key == key), -1)

    def open_file(self, key):
        """Shows a file: ("own", name), ("made", part) or ("game", script); -> its editor or None."""
        at = self.find(key)
        if at < 0:
            QtWidgets.QApplication.setOverrideCursor(QtCore.Qt.CursorShape.WaitCursor)
            try:
                editor = Editor(self.text_of(key), key[0] != "own")
            except (OSError, ValueError, RuntimeError) as error:
                self.sdk.message("Nie udało się otworzyć %s: %s" % (key[1], error))
                return None
            finally:
                QtWidgets.QApplication.restoreOverrideCursor()
            editor.key = key
            editor.words = self.words()
            editor.textChanged.connect(self.wait.start)
            editor.document().modificationChanged.connect(lambda _=False: self.name_tabs())
            editor.cursorPositionChanged.connect(self.show_usage)
            at = self.tabs.addTab(editor, key[1])
            self.name_tabs()
            self.mark_faults()
        self.tabs.setCurrentIndex(at)
        return self.tabs.widget(at)

    def text_of(self, key):
        if key[0] == "own":
            return self.scripts.read(key[1])
        if key[0] == "game":
            return levelscripts.game_source(self.data_dir(), key[1])
        script, places = self.scripts.load_level()
        return script if key[1] == levelscripts.LEVEL else places.source()

    def editors(self, kind="own"):
        return [e for e in (self.tabs.widget(n) for n in range(self.tabs.count())) if e.key[0] == kind]

    def name_tabs(self):
        for n in range(self.tabs.count()):
            editor = self.tabs.widget(n)
            self.tabs.setTabText(n, editor.key[1] + (" •" if editor.document().isModified() else ""))
            self.tabs.setTabToolTip(n, "tylko do odczytu" if editor.isReadOnly() else os.path.join(self.scripts.folder, editor.key[1]))

    def close_tab(self, at):
        editor = self.tabs.widget(at)
        if editor.document().isModified() and not self.ask_about([editor]):
            return
        self.tabs.removeTab(at)
        editor.deleteLater()
        self.wait.start()

    def open_first(self):
        names = self.scripts.files()
        if names:
            self.open_file(("own", names[-1]))

    def tab_shown(self, _at):
        self.show_usage()

    def save_all(self):
        """-> whether all is on the disk now."""
        for editor in self.editors():
            if editor.document().isModified():
                try:
                    self.scripts.write(editor.key[1], editor.toPlainText())
                except OSError as error:
                    self.sdk.message("Nie udało się zapisać %s: %s" % (editor.key[1], error))
                    return False
                editor.document().setModified(False)
        return True

    def ask_about(self, editors):
        """Unsaved scripts: save, drop or stay; -> False to stay."""
        buttons = QtWidgets.QMessageBox.StandardButton
        box = QtWidgets.QMessageBox(QtWidgets.QMessageBox.Icon.Question, "Skrypty",
                                    "Niezapisane zmiany: %s" % ", ".join(e.key[1] for e in editors),
                                    buttons.Save | buttons.Discard | buttons.Cancel, self.widget)
        for button, text in ((buttons.Save, "Zapisz"), (buttons.Discard, "Odrzuć"), (buttons.Cancel, "Anuluj")):
            box.button(button).setText(text)
        answer = box.exec()
        if answer == buttons.Save:
            return self.save_all()
        return answer == buttons.Discard

    def make_file(self, name, text):
        """A new script file; -> its editor or None."""
        if os.path.exists(os.path.join(self.scripts.folder, name)):
            self.sdk.message("Plik %s już jest" % name)
            return None
        try:
            if not os.path.isfile(self.sdk.project.path("project.json")):
                self.sdk.project.save()
            self.scripts.write(name, text)
        except OSError as error:
            self.sdk.message("Nie udało się utworzyć %s: %s" % (name, error))
            return None
        self.list_files()
        editor = self.open_file(("own", name))
        self.check()
        return editor

    def file_menu(self, place):
        item = self.files.itemAt(place)
        key = item.data(0, QtCore.Qt.ItemDataRole.UserRole) if item else None
        if key and key[0] == "own":
            menu = QtWidgets.QMenu(self.files)
            menu.addAction("Przenieś do kosza…").triggered.connect(lambda _=False: self.remove_file(key[1]))
            menu.exec(self.files.viewport().mapToGlobal(place))

    def remove_file(self, name):
        answer = QtWidgets.QMessageBox.question(self.widget, "Skrypty", "Przenieść %s do kosza?" % name)
        if answer != QtWidgets.QMessageBox.StandardButton.Yes:
            return
        if not QtCore.QFile.moveToTrash(os.path.join(self.scripts.folder, name)):
            self.sdk.message("Nie udało się przenieść %s do kosza" % name)
            return
        at = self.find(("own", name))
        if at >= 0:
            editor = self.tabs.widget(at)
            self.tabs.removeTab(at)
            editor.deleteLater()
        self.list_files()
        self.check()

    def new_file(self):
        name, ok = QtWidgets.QInputDialog.getText(self.widget, "Nowy plik", "Nazwa pliku:")
        name = re.sub(r"\.mis$", "", re.sub(r"[^\w\- ]+", "", name.replace(".mis", ""))).strip()
        if ok and name:
            self.make_file(name + ".mis", scripttemplates.MAIN if name + ".mis" == levelscripts.MAIN else "// %s\n" % name)

    def new_mission(self):
        if not self.sdk.project.built():
            self.sdk.message("Najpierw wygeneruj poziom (F1): misja potrzebuje jego miejsc")
            return
        taken = {os.path.splitext(n)[0] for n in self.scripts.files()}
        if self.program:
            taken |= {name for _, name, *_ in self.program.symbols}
        dialog = NewMission(taken, self.widget)
        if dialog.exec():
            self.add_mission(dialog.kind.currentData(), dialog.name.text(), dialog.title.text())

    def add_mission(self, kind, name, title):
        source = "\n".join(self.texts().values())
        if not re.search(r"\bDECLARE_MISSION\b", source, re.I):  # what every job needs once
            if levelscripts.MAIN in self.scripts.files():
                source += scripttemplates.MAIN
                if not self.make_file("misje.mis", scripttemplates.MAIN):
                    return None
            elif not self.make_file(levelscripts.MAIN, scripttemplates.MAIN):
                return None
        return self.make_file(name + ".mis", scripttemplates.job(kind, name, title, source))

    # -- checking ----------------------------------------------------------------------------------------------------------

    def texts(self):
        """What every script of the project says now, saved or not."""
        now = {e.key[1]: e.toPlainText() for e in self.editors()}
        return {name: now[name] if name in now else self.scripts.read(name) for name in self.scripts.files()}

    def check(self):
        self.wait.stop()
        self.enable()
        if not self.sdk.project.built():
            self.program = None
            self.show_problems([], "Projekt nie ma jeszcze poziomu: wygeneruj go w zakładce Poziom (F1).")
            return
        if not self.scripts.files():
            self.show_problems([], "Projekt nie ma jeszcze skryptów. „Nowa misja…” tworzy gotową, działającą misję.")
        try:
            self.program = self.scripts.compile(self.texts())
        except ScriptError as error:
            self.show_problems(error.problems)
            return
        except (OSError, ValueError, RuntimeError) as error:
            self.show_problems([], str(error))
            return
        if self.scripts.files():
            p = self.program
            self.show_problems(p.warnings, "Bez błędów: poleceń %d, misji %d, tekstów %d" % (p.commands, len(p.missions), len(p.texts)))
        self.list_names()
        words = self.words()
        for editor in self.editors():
            editor.words = words

    def show_problems(self, problems, summary=""):
        """Faults or warnings (missionscript Problem, or a text) in the list and in the editors."""
        self.problems = [p for p in problems if not isinstance(p, str)]
        self.faults.clear()
        if summary:
            self.faults.addItem(summary)
        for problem in problems:
            item = QtWidgets.QListWidgetItem(str(problem))
            if not isinstance(problem, str):
                item.setData(QtCore.Qt.ItemDataRole.UserRole, (problem.file, problem.line, problem.column))
            item.setForeground(colour("question" if summary else "fault"))
            self.faults.addItem(item)
        self.mark_faults()

    def mark_faults(self):
        for editor in self.editors():
            editor.mark([(p.line, p.column, p.text) for p in self.problems if p.file == editor.key[1]])

    def go_to_fault(self, item):
        place = item.data(QtCore.Qt.ItemDataRole.UserRole)
        if place:
            name, line, column = place
            editor = self.open_file(("made" if name in (levelscripts.LEVEL, levelscripts.PLACES) else "own", name))
            if editor:
                editor.go_to(line, column)

    # -- help ----------------------------------------------------------------------------------------------------------------

    def words(self):
        found = {n for n in commands.BY_NAME} | KEYWORDS | set(commands.names("any"))
        if self.program:
            found |= {name for _, name, *_ in self.program.symbols}
        return sorted(found, key=str.lower)

    def list_commands(self, text):
        self.orders.clear()
        wanted = text.lower().split()
        groups = {}
        for name, forms in sorted(commands.BY_NAME.items()):
            kind = forms[0].kind
            if kind == "#" or not all(w in (name + " " + " ".join(f.help for f in forms)).lower() for w in wanted):
                continue
            groups.setdefault(kind if kind in "!?" else "", []).append((name, forms))
        for kind, title in GROUPS.items():
            top = QtWidgets.QTreeWidgetItem(["%s (%d)" % (title, len(groups.get(kind, [])))])
            self.orders.addTopLevelItem(top)
            for name, forms in groups.get(kind, []):
                item = QtWidgets.QTreeWidgetItem([name])
                item.setToolTip(0, forms[0].help)
                item.setData(0, QtCore.Qt.ItemDataRole.UserRole, name)
                top.addChild(item)
            top.setExpanded(bool(wanted))

    @staticmethod
    def describe(name):
        lines = []
        for form in commands.BY_NAME[name]:
            lines.append("<b>%s</b><br>%s" % (escape(form.usage()), escape(form.help)))
            values = [describe_value(f) for f, _ in form.args]
            if any(values):
                lines.append("<span style='color:%s'>%s</span>" % (INK["margin"], escape("; ".join(v for v in values if v))))
        return "<br>".join(lines)

    def explain(self, item):
        name = item.data(0, QtCore.Qt.ItemDataRole.UserRole) if item else None
        if name:
            self.help.setText(self.describe(name))

    def show_usage(self):
        """The command of the line the cursor is on."""
        editor = self.tabs.currentWidget()
        if editor is None:
            self.usage.setText(" ")
            return
        cursor = editor.textCursor()
        line = cursor.block().text()
        before = [w for w in re.finditer(r"[A-Za-z_]\w*", line) if w.group().upper() in commands.BY_NAME]
        word = next((w for w in reversed(before) if w.start() <= cursor.positionInBlock()), before[0] if before else None)
        if word is None:
            self.usage.setText(" ")
            return
        forms = commands.BY_NAME[word.group().upper()]
        self.usage.setText(" &nbsp;albo&nbsp; ".join("<b>%s</b>" % escape(f.usage()) for f in forms) + " — " + escape(forms[0].help))

    def own_editor(self):
        editor = self.tabs.currentWidget()
        if editor is None or editor.isReadOnly():
            self.sdk.message("Otwórz własny skrypt, żeby coś do niego wstawić")
            return None
        return editor

    def insert_command(self, item, _column=0):
        name = item.data(0, QtCore.Qt.ItemDataRole.UserRole)
        editor = self.own_editor() if name else None
        if editor:
            editor.insert(commands.BY_NAME[name][0].usage())

    def list_names(self):
        opened = {self.known.topLevelItem(n).text(0).split(" (")[0] for n in range(self.known.topLevelItemCount())
                  if self.known.topLevelItem(n).isExpanded()} or {"misja", "stała"}
        self.known.clear()
        groups = {}
        for kind, name, line, file, mission in self.program.symbols:
            groups.setdefault(KINDS.get(kind, kind), []).append((name, line, file, mission))
        for kind in sorted(groups):
            top = QtWidgets.QTreeWidgetItem(["%s (%d)" % (kind, len(groups[kind]))])
            self.known.addTopLevelItem(top)
            for name, line, file, mission in groups[kind]:
                item = QtWidgets.QTreeWidgetItem([name + (" — w misji %s" % mission if mission else "")])
                item.setToolTip(0, "%s, wiersz %d" % (file, line))
                item.setData(0, QtCore.Qt.ItemDataRole.UserRole, name)
                top.addChild(item)
            top.setExpanded(kind in opened)

    def insert_name(self, item, _column=0):
        name = item.data(0, QtCore.Qt.ItemDataRole.UserRole)
        editor = self.own_editor() if name else None
        if editor:
            editor.insert(name)

    # -- the window ------------------------------------------------------------------------------------------------------------

    def enable(self):
        playing = self.sdk.game is not None
        self.start.setEnabled(bool(self.sdk.project.built()) and not playing)
        self.start.setText("Gra działa…" if playing else "Zagraj")

    def before_play(self):
        return self.widget is None or self.save_all()

    def leaving_project(self):
        if self.widget is None:
            return True
        changed = [e for e in self.editors() if e.document().isModified()]
        return not changed or self.ask_about(changed)

    def project_changed(self):
        if self.widget is None:
            return
        folder = self.scripts.folder
        same = getattr(self, "shown_folder", folder) == folder
        for n in reversed(range(self.tabs.count())):  # another project's files go, and so does what the last level gave
            editor = self.tabs.widget(n)
            if editor.key[0] == "made" or editor.key[0] == "own" and not same:
                self.tabs.removeTab(n)
                editor.deleteLater()
        self.shown_folder = folder
        self.list_files()
        if not same:
            self.open_first()
        self.check()

    def activated(self):
        self.shown_folder = self.scripts.folder


def describe_value(f):
    """What a value of a command has to be, for the help."""
    if f.type in "rRl" and f.names:
        return "%s: %s" % (f.name, KINDS.get(f.names, f.names))
    if f.names in commands.LISTS:
        words = list(commands.names(f.names))
        return "%s: %s%s" % (f.name, ", ".join(words[:14]), ", …" if len(words) > 14 else "")
    return ""


def escape(text):
    return text.replace("&", "&amp;").replace("<", "&lt;")


WORKSPACE = Scripts
