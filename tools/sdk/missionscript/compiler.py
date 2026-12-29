"""The compiler: mission script source -> the .scr files the game loads (Source/ScriptManager.cpp, ScriptManager::Load).

The language, in short (missionscript/README.md has it in full):

    PLAYER_PED p1 = (12.5, 40.5, 255.0) 0 0         a declaration: KIND name = values
    COUNTER stage
    FUNCTION talk                                   a part to GOSUB, or for a TRIGGER_... to start
        DISPLAY_BRIEF ("Bring the car back")        an order; a text in quotes, or a TEXT by name
    ENDFUNCTION
    LEVELSTART                                      runs when the level starts
        WHILE NOT IS_CHAR_IN_CAR (p1, car)          IF / ELSEIF / ELSE / ENDIF, WHILE / ENDWHILE, AND, OR, NOT, ( )
            DO_NOWT
        ENDWHILE
        stage = stage + 1
        LAUNCH_MISSION (harbour)
    LEVELEND
    MISSION harbour ... MISSIONSTART ... MISSIONEND ENDMISSION      a job, a file of its own that is loaded when launched

The layout of the main file: u16 mBasePointers[6000] (where each command is in the data, 0 = none), the data (65536 bytes),
the size of the string table and the table. Each command has a header: its own number, its type, the number of the next one,
and a flag: 1 = the game goes on with the next command in the same frame. A mission's file is a piece of those two tables,
put over them when the mission is launched; all missions of a script share the place.
"""
import re
import struct
from dataclasses import dataclass, field, replace

from . import commands as cmds

POINTERS, DATA, STRINGS = 6000, 65536, 5118
MISSION_POINTERS, MISSION_DATA, MISSIONS = 1536, 20000, 31
FIRST_OFFSET = 8  # offset 0 means "no command"
FIRST_STRING, FIRST_TEXT = 20000, 9001  # numbers for names and texts, past every command and past the game's own texts
FRAMES = {"DELAY_HERE", "DELAY"}
KEYWORDS = {"IF", "ELSEIF", "ELSE", "ENDIF", "WHILE", "WHILE_EXEC", "ENDWHILE", "EXEC", "ENDEXEC", "FUNCTION", "ENDFUNCTION",
            "RETURN", "GOSUB", "GOTO", "LEVELSTART", "LEVELEND", "MISSION", "ENDMISSION", "MISSIONSTART", "MISSIONEND", "AND",
            "OR", "NOT", "TRUE", "FALSE", "CONST", "TEXT"}
# Things the game's own scripts also use for one another: each keeps one number or one object.
SAME = [{"counter", "screen", "timer", "bonus"}, {"sound", "obj"}]


@dataclass
class Problem:
    line: int
    column: int
    text: str
    file: str = ""

    def __str__(self):
        return "%s%d: %s" % (self.file + ":" if self.file else "wiersz ", self.line, self.text)


class ScriptError(Exception):
    """The source has faults: `problems`, in the order of the lines."""

    def __init__(self, problems):
        self.problems = problems
        super().__init__("\n".join(str(p) for p in problems))


@dataclass
class Program:
    main: bytes
    missions: dict  # name -> bytes
    texts: dict  # number -> text
    warnings: list
    symbols: list  # (kind, name, line, file, mission or "")
    commands: int = 0
    made: list = field(default_factory=list)  # every command (Made) of the script and its missions


class _Fail(Exception):
    def __init__(self, token, text):
        self.token, self.text = token, text


# -- words ------------------------------------------------------------------------------------------------------------

@dataclass
class Token:
    kind: str  # name, number, text, sign, end (of the line), eof
    text: str
    line: int
    column: int
    file: str = ""
    value: object = None

    @property
    def word(self):
        return self.text.upper() if self.kind == "name" else self.text


_WORDS = re.compile(r"""(?P<space>[ \t\r\f\ufeff]+|//[^\n]*|/\*.*?\*/)|(?P<end>\n)|(?P<text>"(?:[^"\\\n]|\\.)*")
    |(?P<number>0[xX][0-9a-fA-F]+|\d+(?:\.\d+)?|\.\d+)|(?P<name>[A-Za-z_]\w*)|(?P<sign>\+\+|--|==|!=|<=|>=|[-+*/%<>=(),:])""", re.X | re.S)


def tokens(source, file=""):
    out, at, line, start, depth = [], 0, 1, 0, 0
    while at < len(source):
        found = _WORDS.match(source, at)
        if not found:
            token = Token("sign", source[at], line, at - start + 1, file)
            raise _Fail(token, "cudzysłów bez pary" if source[at] == '"' else "nieznany znak: %s" % source[at])
        kind, text = found.lastgroup, found.group()
        token = Token(kind, text, line, at - start + 1, file)
        if kind == "number":
            token.value = int(text, 16) if text[:2] in ("0x", "0X") else float(text) if "." in text else int(text)
        elif kind == "text":
            token.value = re.sub(r"\\(.)", lambda m: "\n" if m.group(1) == "n" else m.group(1), text[1:-1])
        if text in "()" and kind == "sign":
            depth = max(0, depth + (1 if text == "(" else -1))
        if kind == "end" and depth and _ends_command(source, found.end()):
            depth = 0  # a ")" was left out: the next command is a line of its own all the same
        if kind != "space" and not (kind == "end" and depth):
            out.append(token)
        lines = text.count("\n")
        if lines:
            line, start = line + lines, at + text.rfind("\n") + 1
        at = found.end()
    out.append(Token("end", "\n", line, at - start + 1, file))
    out.append(Token("eof", "", line, at - start + 1, file))
    return out


def _ends_command(source, at):
    """Whether the line at `at` starts a new command, seen from inside a parenthesis."""
    word = re.compile(r"[ \t]*([A-Za-z_]\w*)[ \t]*(\(?)").match(source, at)
    if not word:
        return False
    name = word.group(1).upper()
    return name in KEYWORDS - {"AND", "OR", "NOT", "TRUE", "FALSE"} or (name in cmds.BY_NAME and
                                                                        cmds.BY_NAME[name][0].kind != "?")


# -- the program that is being built ------------------------------------------------------------------------------------

class Label:
    def __init__(self):
        self.target = None  # the command it stands before


@dataclass(eq=False)
class Made:
    """One command of the file."""
    command: object
    id: int
    values: dict
    token: Token
    same_frame: bool = False
    next: object = None  # None = the one after it, a Label, or -1
    index: int = 0


@dataclass(eq=False)
class Name:
    """A name of the map, a gang or a mission, as the string table has it."""
    text: str
    type: int  # 10 a name, 21 a mission's file
    index: int = 0


@dataclass(eq=False)
class Symbol:
    kind: str  # a kind of commands.py, or function, mission, const, text, label
    name: str
    token: Token
    made: object = None
    value: object = None


@dataclass(eq=False)
class Scope:
    """The script itself, or one of its missions."""
    name: str
    parent: object = None
    symbols: dict = field(default_factory=dict)
    made: list = field(default_factory=list)
    labels: list = field(default_factory=list)  # placed, waiting for the next command
    level: list = field(default_factory=list)  # the parsed blocks of LEVELSTART or MISSIONSTART
    functions: list = field(default_factory=list)
    start: object = None
    symbol: object = None

    def find(self, name):
        return self.symbols.get(name) or (self.parent.find(name) if self.parent else None)


class Compiler:
    def __init__(self, ground=None, strict=True):
        self.ground, self.strict = ground, strict
        self.problems, self.warnings = [], []
        self.script = Scope("")
        self.missions = []
        self.names, self.texts, self.text_numbers = {}, {}, {}
        self.exec_depth = self.loop_depth = 0
        self.same_frame = False
        self.open_ends = set()  # the words that end the blocks around the one that is read

    def fault(self, token, text):
        problem = Problem(token.line, token.column, text, token.file)
        if problem not in self.problems:
            self.problems.append(problem)

    def warn(self, token, text):
        self.warnings.append(Problem(token.line, token.column, text, token.file))

    # -- reading ------------------------------------------------------------------------------------------------------

    def read(self, source, file=""):
        """One source file: its declarations, its functions, its part of LEVELSTART."""
        try:
            self.words = tokens(source, file)
        except _Fail as fail:
            self.fault(fail.token, fail.text)
            return
        self.at = 0
        self.items(self.script)

    @property
    def here(self):
        return self.words[self.at]

    def take(self):
        token = self.words[self.at]
        if token.kind != "eof":
            self.at += 1
        return token

    def sign(self, text):
        if self.here.kind == "sign" and self.here.text == text:
            return self.take()
        return None

    def need(self, text):
        found = self.sign(text)
        if not found:
            raise _Fail(self.here, "tu powinno być „%s”" % text)
        return found

    def need_name(self, what):
        if self.here.kind != "name":
            raise _Fail(self.here, "tu powinna być %s" % what)
        return self.take()

    def end_line(self):
        if self.here.kind not in ("end", "eof"):
            raise _Fail(self.here, "nadmiarowe słowo w wierszu: %s" % self.here.text)
        self.take()

    def skip_line(self):
        while self.here.kind not in ("end", "eof"):
            self.take()
        self.take()

    def blank(self):
        while self.here.kind == "end":
            self.take()

    def items(self, scope):
        """The outer level of the script or of a mission."""
        main = scope is self.script
        while True:
            self.blank()
            token = self.here
            word = token.word
            if token.kind == "eof":
                if not main:
                    self.fault(scope.symbol.token, "misja %s nie ma ENDMISSION" % scope.name)
                return
            try:
                if word == "FUNCTION":
                    self.take()
                    name = self.need_name("nazwa funkcji")
                    self.end_line()
                    function = self.declare(scope, "function", name)
                    scope.functions.append((function, self.block(("ENDFUNCTION",), token)))
                    self.close()
                elif word == ("LEVELSTART" if main else "MISSIONSTART"):
                    self.take()
                    self.end_line()
                    scope.start = scope.start or token
                    scope.level.append(self.block(("LEVELEND" if main else "MISSIONEND",), token))
                    self.close()
                elif word == "MISSION" and main:
                    self.take()
                    name = self.need_name("nazwa misji")
                    self.end_line()
                    if len(name.text) > 20:
                        self.fault(name, "nazwa misji ma mieć najwyżej 20 liter")
                    mission = Scope(name.text, scope)
                    mission.symbol = self.declare(scope, "mission", name, value=mission)
                    self.missions.append(mission)
                    self.items(mission)
                elif word == "ENDMISSION" and not main:
                    self.take()
                    self.end_line()
                    if not scope.start:
                        self.fault(token, "misja %s nie ma części MISSIONSTART ... MISSIONEND" % scope.name)
                    return
                elif word == "CONST":
                    self.take()
                    name = self.need_name("nazwa stałej")
                    self.need("=")
                    values = self.values(name)
                    if len(values) != 1:
                        raise _Fail(name, "stała ma jedną wartość")
                    self.declare(scope, "const", name, value=values[0])
                    self.end_line()
                elif word == "TEXT":
                    self.take()
                    self.read_text(scope)
                elif word in ("LEVELSTART", "MISSION") and not main:
                    self.fault(scope.symbol.token, "misja %s nie ma ENDMISSION" % scope.name)
                    return
                elif word in KEYWORDS:
                    raise _Fail(token, "%s nie ma tu swojego początku" % word)
                elif word in cmds.BY_NAME:
                    self.outer_command(scope, token)
                else:
                    raise _Fail(token, "nieznane słowo: %s" % token.text)
            except _Fail as fail:
                self.fault(fail.token, fail.text)
                self.skip_line()

    def close(self):
        """The word that ends a block, if the block has one."""
        if self.here.kind == "name":
            self.take()
            self.end_line()

    def declare(self, scope, kind, token, made=None, value=None):
        if token.word in KEYWORDS or token.word in cmds.BY_NAME:
            raise _Fail(token, "%s to słowo języka, wybierz inną nazwę" % token.text)
        before = scope.symbols.get(token.text)
        if before:
            raise _Fail(token, "nazwa %s jest już w wierszu %d" % (token.text, before.token.line))
        scope.symbols[token.text] = Symbol(kind, token.text, token, made, value)
        return scope.symbols[token.text]

    def read_text(self, scope):
        token = self.take()
        if token.kind not in ("name", "number"):
            raise _Fail(token, "TEXT nazwa = \"treść\" albo TEXT numer = \"treść\"")
        self.need("=")
        if self.here.kind != "text":
            raise _Fail(self.here, "treść tekstu musi być w cudzysłowie")
        body = self.take().value
        if token.kind == "number":
            if not isinstance(token.value, int) or not 0 < token.value < 65536:
                raise _Fail(token, "numer tekstu: od 1 do 65535")
            self.texts[token.value] = body
        else:
            self.declare(scope, "text", token, value=self.text_number(body))
        self.end_line()

    def text_number(self, body):
        if body not in self.text_numbers:
            number = FIRST_TEXT + len(self.text_numbers)
            self.text_numbers[body] = number
            self.texts[number] = body
        return self.text_numbers[body]

    def outer_command(self, scope, token):
        forms = cmds.BY_NAME[token.word]
        self.take()
        if forms[0].declares:
            name = self.need_name("nazwa")
            values = self.values(name) if self.sign("=") else []
            symbol = self.declare(scope, forms[0].kind, name)
            self.end_line()
            symbol.value = (token, values)  # made once every name is known
            scope.functions.append((symbol, None))
            return
        if forms[0].name not in cmds.AT_LOAD:
            raise _Fail(token, "%s działa tylko w LEVELSTART, w funkcji albo w misji" % token.word)
        if scope is not self.script:
            raise _Fail(token, "%s nie działa w misji: przenieś je przed LEVELSTART" % token.word)
        values = self.arguments()
        self.end_line()
        scope.functions.append((None, [("command", token, values)]))

    def arguments(self):
        """( ... ) after a command, or nothing."""
        opened = self.sign("(")
        if not opened:
            return []
        values = []
        while not self.sign(")"):
            if self.here.kind in ("end", "eof"):
                raise _Fail(self.here, "brakuje zamykającego nawiasu „)”")
            values.append(self.value())
            self.sign(",")
        return values

    def values(self, _token):
        """What stands after "=" up to the end of the line."""
        out = []
        while self.here.kind not in ("end", "eof"):
            out.append(self.value())
            self.sign(",")
        return out

    def value(self):
        """A number, a name, a text, (x, y[, z]) as ("point", token, [values]), or place + (x, y[, z])."""
        token = self.here
        if token.kind in ("end", "eof"):
            raise _Fail(token, "tu brakuje wartości")
        self.take()
        if token.kind == "sign" and token.text == "-" and self.here.kind == "number":
            number = self.take()
            return ("number", token, -number.value)
        if token.kind == "number":
            return ("number", token, token.value)
        if token.kind == "text":
            return ("text", token, token.value)
        if token.kind == "name":
            after = self.words[self.at + 1]
            if self.here.kind == "sign" and self.here.text in "+-" and after.kind == "sign" and after.text == "(":
                sign = self.take().text
                return ("offset", token, (token.text, sign, self.value()))
            return ("name", token, token.text)
        if token.kind == "sign" and token.text == "(":
            inner = []
            while not self.sign(")"):
                inner.append(self.value())
                self.sign(",")
            return ("point", token, inner)
        raise _Fail(token, "tu powinna być wartość")

    def block(self, ends, opener):
        """Statements up to one of the words `ends`, which stays to be read."""
        out = []
        outer, self.open_ends = self.open_ends, self.open_ends | set(ends)
        while True:
            self.blank()
            token = self.here
            word = token.word
            if token.kind == "name" and word in ends:
                break
            if token.kind == "eof" or word in outer or word in ("LEVELSTART", "MISSION", "ENDMISSION", "MISSIONSTART", "FUNCTION"):
                self.fault(opener, "%s nie ma swojego %s" % (opener.word, ends[-1]))
                place = (token.line, token.column, token.file)
                self.words[self.at:self.at] = [Token("name", ends[-1], *place), Token("end", "\n", *place)]  # as if it were there
                break
            try:
                out.append(self.statement(token, word))
            except _Fail as fail:
                self.fault(fail.token, fail.text)
                self.skip_line()
        self.open_ends = outer
        return out

    def statement(self, token, word):
        if token.kind == "sign" and token.text in ("++", "--"):
            self.take()
            name = self.need_name("nazwa licznika")
            self.end_line()
            return ("step", name, token.text)
        if token.kind != "name":
            raise _Fail(token, "tu powinno być polecenie")
        self.take()
        if word == "IF":
            branches = []
            condition, last = self.condition_line(), token
            while True:
                body = self.block(("ELSEIF", "ELSE", "ENDIF"), token)
                branches.append((last, condition, body))
                last = self.take()
                if last.word == "ELSEIF":
                    condition = self.condition_line()
                    continue
                self.end_line()
                if last.word == "ELSE":
                    rest = self.block(("ENDIF",), token)
                    self.close()
                    return ("if", token, branches, rest)
                return ("if", token, branches, [])
        if word in ("WHILE", "WHILE_EXEC"):
            condition = self.condition_line()
            body = self.block(("ENDWHILE",), token)
            self.close()
            return ("while", token, condition, body)
        if word == "EXEC":
            self.end_line()
            body = self.block(("ENDEXEC",), token)
            self.close()
            return ("exec", token, body)
        if word == "RETURN":
            self.end_line()
            return ("return", token)
        if word in ("GOSUB", "GOTO"):
            opened = self.sign("(")
            name = self.need_name("nazwa funkcji" if word == "GOSUB" else "nazwa miejsca")
            if opened:
                self.need(")")
            self.end_line()
            return (word.lower(), token, name)
        if self.here.kind == "sign" and self.here.text == ":":
            self.take()
            self.end_line()
            return ("place", token)
        if self.here.kind == "sign" and self.here.text in ("++", "--"):
            step = self.take()
            self.end_line()
            return ("step", token, step.text)
        if self.here.kind == "sign" and self.here.text == "=" and word not in KEYWORDS and word not in cmds.BY_NAME:
            self.take()
            if self.here.kind == "name" and self.here.word in cmds.BY_NAME:  # car = CREATE_CAR ((x, y) ...)
                made = self.take()
                values = self.arguments()
                self.end_line()
                return ("command", made, [("name", token, token.text), *values])
            left = self.value()
            sign = self.take() if self.here.kind == "sign" and self.here.text in "+-*/%" else None
            right = self.value() if sign else None
            self.end_line()
            return ("set", token, left, sign, right)
        if word in KEYWORDS:
            raise _Fail(token, "%s nie ma tu swojego początku" % word)
        if word not in cmds.BY_NAME:
            raise _Fail(token, "nieznane polecenie: %s%s" % (token.text, self.guess(word)))
        kind = cmds.BY_NAME[word][0].kind
        if kind == "?":
            raise _Fail(token, "%s to pytanie: użyj go w IF albo WHILE" % word)
        if kind != "!":
            raise _Fail(token, "%s to deklaracja: przenieś ją poza LEVELSTART i funkcje" % word)
        values = self.arguments()
        self.end_line()
        return ("command", token, values)

    @staticmethod
    def guess(word):
        import difflib
        near = difflib.get_close_matches(word, cmds.BY_NAME, 1, 0.75)
        return ", może %s?" % near[0] if near else ""

    # conditions: ("or"|"and", token, a, b), ("not", token, a), ("compare", token, left, sign, right), ("ask", token, values),
    # ("const", token, bool)

    def condition_line(self):
        token = self.here
        try:
            out = self.any_of()
            self.end_line()
            return out
        except _Fail as fail:  # its block is read all the same
            self.fault(fail.token, fail.text)
            self.skip_line()
            return ("const", token, True)

    def joined(self, word):
        """AND or OR, also at the start of the next line."""
        ahead = self.at
        while self.words[ahead].kind == "end":
            ahead += 1
        if self.words[ahead].word == word and self.words[ahead].kind == "name":
            self.at = ahead
            return self.take()
        return None

    def any_of(self):
        left = self.all_of()
        while (token := self.joined("OR")):
            left = ("or", token, left, self.all_of())
        return left

    def all_of(self):
        left = self.one()
        while (token := self.joined("AND")):
            left = ("and", token, left, self.one())
        return left

    def one(self):
        token = self.here
        if token.word == "NOT" and token.kind == "name":
            self.take()
            return ("not", token, self.one())
        if token.word in ("TRUE", "FALSE") and token.kind == "name":
            self.take()
            return ("const", token, token.word == "TRUE")
        if token.kind == "sign" and token.text == "(":
            self.take()
            inner = self.any_of()
            self.need(")")
            return inner
        if token.kind == "name" and token.word in cmds.BY_NAME:
            self.take()
            if cmds.BY_NAME[token.word][0].kind != "?" and token.word not in cmds.ALSO_ASK:
                raise _Fail(token, "%s nie jest pytaniem, nie może stać w warunku" % token.word)
            return ("ask", token, self.arguments())
        if token.kind not in ("name", "number") and token.text != "-":
            raise _Fail(token, "tu powinien być warunek")
        left = self.value()
        sign = self.here
        if left[0] == "number" and sign.text not in ("==", "=", "!=", "<", ">", "<=", ">="):
            raise _Fail(sign, "tu powinno być porównanie: ==, !=, <, >, <= albo >=")
        if left[0] == "name" and not (sign.kind == "sign" and sign.text in ("==", "=", "!=", "<", ">", "<=", ">=")):
            if sign.kind == "sign" and sign.text == "(":
                raise _Fail(token, "nieznane pytanie: %s%s" % (token.text, self.guess(token.word)))
            raise _Fail(sign, "po nazwie licznika powinno być porównanie: ==, !=, <, >, <= albo >=")
        self.take()
        return ("compare", sign, left, "==" if sign.text == "=" else sign.text, self.value())

    # -- making -------------------------------------------------------------------------------------------------------

    def make(self):
        """The commands of everything that was read, in the order of the file."""
        for scope in (self.script, *self.missions):
            self.scope = scope
            for symbol, body in scope.functions:  # what is declared first: orders look at the kinds only
                if body is None:
                    self.make_declaration(scope, symbol)
            for symbol, body in scope.functions:
                if body is not None and symbol is None:
                    self.make_body(body)
            for symbol, body in scope.functions:
                if body is not None and symbol is not None:
                    start = self.emit("FUNCTION", symbol.token, same_frame=True)
                    symbol.made = start
                    self.make_body(body, places=True)
                    self.emit("RETURN", symbol.token, same_frame=True, next=-1)
            if scope.start:
                main = scope is self.script
                scope.start = self.emit("LEVELSTART" if main else "MISSIONSTART", scope.start)
                self.make_body([s for part in scope.level for s in part], places=True)
                self.emit("LEVELEND" if main else "MISSIONEND", scope.start.token, next=-1)
        if not self.script.start:
            self.problems.append(Problem(1, 1, "skrypt nie ma części LEVELSTART ... LEVELEND"))
        elif not any(symbol and body is None and symbol.value[0].word == "PLAYER_PED" for symbol, body in self.script.functions):
            self.problems.append(Problem(1, 1, "skrypt nie ma gracza (PLAYER_PED)"))

    def make_declaration(self, scope, symbol):
        token, values = symbol.value
        try:
            forms = cmds.BY_NAME[token.word]
            command, body = self.fit(forms, values, token, declaration=True)
            if scope is not self.script and command.fields and command.args and symbol.kind not in ("counter", "thread"):
                raise _Fail(token, "w misji nic nie powstaje przy wczytaniu: zadeklaruj samo „%s %s”, a utwórz to w MISSIONSTART"
                            % (token.word, symbol.name))
            made = Made(command, self.form_id(command, body), body, token,
                        same_frame=command.name == "PLAYER_PED")
            symbol.made = made
            if symbol.kind == "zone":
                self.names[("zone", symbol.name)] = Name(symbol.name, 10)
            self.add(made)
        except _Fail as fail:
            self.fault(fail.token, fail.text)

    def make_body(self, body, places=False):
        if places:
            self.places, self.people = {}, set()
            for statement in self.every(body):
                if statement[0] == "place":
                    if statement[1].text in self.places:
                        self.fault(statement[1], "miejsce %s jest tu dwa razy" % statement[1].text)
                    self.places[statement[1].text] = Label()
        for statement in body:
            try:
                getattr(self, "make_" + statement[0])(*statement[1:])
            except _Fail as fail:
                self.fault(fail.token, fail.text)

    @classmethod
    def every(cls, body):
        for statement in body:
            yield statement
            if statement[0] == "if":
                for _token, _condition, inner in statement[2]:
                    yield from cls.every(inner)
                yield from cls.every(statement[3])
            elif statement[0] in ("while", "exec"):
                yield from cls.every(statement[-1])

    def add(self, made):
        for label in self.scope.labels:
            label.target = made
        self.scope.labels = []
        self.scope.made.append(made)
        return made

    def emit(self, name, token, same_frame=None, next=None, **values):
        command = cmds.CORE.get(name) or cmds.BY_NAME[name][0]
        for f in command.fields:
            if f.name:
                values.setdefault(f.name, 0)
        return self.add(Made(command, command.id, values, token, self.same_frame if same_frame is None else same_frame, next))

    def place(self, label):
        self.scope.labels.append(label)

    def make_command(self, token, values):
        command, body = self.fit(cmds.BY_NAME[token.word], values, token)
        if self.scope is not self.script and command.name in cmds.AT_LOAD and command.name not in cmds.ALSO_RUN:
            raise _Fail(token, "%s nie działa w misji: przenieś je przed LEVELSTART" % token.word)
        if command.name in FRAMES and (self.exec_depth or self.same_frame):
            self.warn(token, "%s wewnątrz EXEC lub WHILE_EXEC nie czeka: cały blok to jedna klatka" % command.name)
        if command.name == "CREATE_CHAR":
            if body["pos"] in self.people:
                self.warn(token, "w tym miejscu powstała już inna postać: jedna na drugiej giną obie, odsuń ją o pół kratki")
            self.people.add(body["pos"])
        self.add(Made(command, self.form_id(command, body), body, token, self.same_frame))

    @staticmethod
    def form_id(command, body):
        """The form without a z where the source gave none."""
        point = next((body[f.name] for f in command.fields if f.type == "p" and f.name), None)
        if not command.ground_id or not point:
            return command.id
        at_ground = point[2] == cmds.fix16(cmds.GROUND) and command.kind != "generator"  # as port/net/scripts/mis2scr.py has it
        return command.ground_id if at_ground or getattr(point, "no_z", False) else command.id

    def make_gosub(self, token, name):
        self.emit("GOSUB", token, function=self.refer(name, {"function"}))

    def make_goto(self, token, name):
        if name.text not in self.places:
            raise _Fail(name, "nie ma tu miejsca „%s:”" % name.text)
        self.emit("GOTO", token, same_frame=False, next=self.places[name.text])

    def make_place(self, token):
        self.place(self.places[token.text])

    def make_return(self, token):
        self.emit("RETURN", token, same_frame=True, next=-1)

    def make_step(self, name, sign):
        self.emit("INCREMENT" if sign == "++" else "DECREMENT", name, counter=self.refer(name, {"counter"}))

    def make_set(self, name, left, sign, right):
        to = self.refer(name, {"counter"})
        if not sign:
            if left[0] == "name" and not self.constant(left):
                self.emit("PLUS_I", name, to=to, a=self.refer(left[1], {"counter"}), b=0)
            else:
                self.emit("SET", name, counter=to, value=self.small(left))
            return
        operation = {"+": "PLUS", "-": "MINUS", "*": "MULT", "/": "DIV", "%": "MOD"}[sign.text]
        if self.constant(left):
            if self.constant(right):
                a, b = self.small(left), self.small(right)
                if operation in ("DIV", "MOD") and not b:
                    raise _Fail(sign, "dzielenie przez zero")
                result = {"PLUS": a + b, "MINUS": a - b, "MULT": a * b, "DIV": int(a / b) if b else 0,
                          "MOD": a - b * int(a / b) if b else 0}[operation]
                self.emit("SET", name, counter=to, value=self.small(("number", sign, result)))
                return
            if operation not in ("PLUS", "MULT"):
                raise _Fail(left[1], "po lewej stronie „%s” musi być licznik" % sign.text)
            left, right = right, left
        a = self.refer(left[1], {"counter"}) if left[0] == "name" else self.small(left)
        if self.constant(right):
            b = self.small(right)
            if operation in ("DIV", "MOD") and not b:
                raise _Fail(sign, "dzielenie przez zero")
            self.emit(operation + "_I", name, to=to, a=a, b=b)
        else:
            self.emit(operation + "_S", name, to=to, a=a, b=self.refer(right[1], {"counter"}))

    def resolve(self, value):
        """What a CONST stands for, at the place of its name; any other value as it is."""
        token, seen = value[1], set()
        if value[0] == "offset":
            name, sign, by = value[2]
            place = self.resolve(("name", token, name))
            if place[0] != "point":
                raise _Fail(token, "%s nie jest miejscem (CONST %s = (x, y, z))" % (name, name))
            if not 2 <= len(by[2]) <= len(place[2]) <= 3:
                raise _Fail(by[1], "przesunięcie ma mieć (x, y) albo (x, y, z)")
            by = [self.number(v) for v in by[2]] + [0]
            return ("point", token, [("number", token, self.number(v) + (d if sign == "+" else -d)) for v, d in zip(place[2], by)])
        while value[0] == "name":
            symbol = self.scope.find(value[1].text)
            if not symbol or symbol.kind != "const":
                break
            if value[1].text in seen:
                raise _Fail(token, "stała %s wskazuje na samą siebie" % token.text)
            seen.add(value[1].text)
            value = symbol.value
        return (value[0], token, value[1].text if value[0] == "name" else value[2])

    def constant(self, value):
        return self.resolve(value)[0] == "number"

    def small(self, value):
        """A whole number a command can hold."""
        number = self.number(value)
        if number != int(number) or not -32768 <= number <= 32767:
            raise _Fail(value[1], "tu mieści się liczba całkowita od -32768 do 32767")
        return int(number)

    def number(self, value):
        value = self.resolve(value)
        if value[0] == "name":
            raise _Fail(value[1], "tu powinna być liczba, a nie %s" % value[1].text)
        if value[0] != "number":
            raise _Fail(value[1], "tu powinna być liczba")
        return value[2]

    def make_exec(self, token, body):
        self.emit("EXEC", token)
        self.exec_depth += 1
        self.make_body(body)
        self.exec_depth -= 1
        self.emit("ENDEXEC", token)

    def skip_to(self, label, token):
        """The end of a branch: on to `label`."""
        last = self.scope.made[-1]
        if self.scope.labels or last.command.name == "IF_JUMP":  # other ways lead here too
            self.emit("GOTO", token, same_frame=True, next=label)
        elif last.next is None:
            last.next = label

    def make_if(self, token, branches, rest):
        end = Label()
        for n, (at, condition, body) in enumerate(branches):
            then, other = Label(), Label()
            self.branch(condition, then, other, then)
            self.place(then)
            self.make_body(body)
            if rest or n + 1 < len(branches):
                self.skip_to(end, at)
            self.place(other)
        self.make_body(rest)
        self.place(end)

    def make_while(self, token, condition, body):
        """The way back is a command of its own that ends the frame: no loop can hold the game up."""
        if self.exec_depth:
            self.warn(token, "pętla w EXEC kręci się w jednej klatce: jeśli czeka na grę, gra stanie")
        top, inside, end = Label(), Label(), Label()
        same = self.same_frame
        self.same_frame = same or token.word == "WHILE_EXEC"
        self.place(top)
        self.branch(condition, inside, end, inside)
        self.place(inside)
        self.make_body(body)
        self.emit("GOTO", token, same_frame=False, next=top)
        self.place(end)
        self.same_frame = same

    def branch(self, node, yes, no, follows, last=True):
        """A condition that goes on at `yes` or `no`, of which `follows` comes right after it."""
        kind, token = node[0], node[1]
        if kind == "not":
            self.branch(node[2], no, yes, follows, last)
        elif kind in ("and", "or"):
            middle = Label()
            if kind == "and":
                self.branch(node[2], middle, no, middle, False)
            else:
                self.branch(node[2], yes, middle, middle, False)
            self.place(middle)
            self.branch(node[3], yes, no, follows, last)
        elif kind == "const":
            target = yes if node[2] else no
            if target is not follows:
                self.emit("GOTO", token, same_frame=False, next=target)
        else:
            if kind == "ask":
                command, body = self.fit(cmds.BY_NAME[token.word], node[2], token)
                self.add(Made(command, command.id, body, token, True))
            else:
                yes, no = self.compare(token, node[2], node[3], node[4], yes, no)
            jump = self.emit("IF_JUMP", token, same_frame=self.same_frame or not last)
            jump.values = {"on_true": follows is no, "else": yes if follows is no else no}

    def compare(self, token, left, sign, right, yes, no):
        if self.constant(left):
            if self.constant(right):
                raise _Fail(token, "porównanie dwóch liczb: po jednej stronie musi być licznik")
            left, right = right, left
            sign = {"<": ">", ">": "<", "<=": ">=", ">=": "<="}.get(sign, sign)
        if left[0] != "name":
            raise _Fail(left[1], "porównuje się liczniki")
        if sign == "!=":
            yes, no, sign = no, yes, "=="
        name = {"==": "EQUAL", "<": "LESS", ">": "GREATER", "<=": "LEQUAL", ">=": "GEQUAL"}[sign]
        a = self.refer(left[1], {"counter"})
        if self.constant(right):
            self.emit(name + "_I", token, same_frame=True, a=a, b=self.small(right))
        elif right[0] == "name":
            self.emit(name + "_S", token, same_frame=True, a=a, b=self.refer(right[1], {"counter"}))
        else:
            raise _Fail(right[1], "porównuje się liczniki i liczby")
        return yes, no

    # -- the values of a command ----------------------------------------------------------------------------------------

    def refer(self, token, kinds):
        symbol = self.scope.find(token.text)
        if not symbol:
            import difflib
            known = [*self.scope.symbols, *(self.scope.parent.symbols if self.scope.parent else ())]
            near = difflib.get_close_matches(token.text, known, 1, 0.7)
            raise _Fail(token, "nie ma nazwy %s%s" % (token.text, ", może %s?" % near[0] if near else ""))
        if self.strict and kinds and symbol.kind not in kinds and not any(symbol.kind in s and kinds & s for s in SAME):
            raise _Fail(token, "%s to %s, a tu powinno być: %s" % (token.text, KINDS.get(symbol.kind, symbol.kind),
                                                                  " albo ".join(KINDS.get(k, k) for k in sorted(kinds))))
        return symbol

    def fit(self, forms, values, token, declaration=False):
        """The form of a command the values fit, and its body: field -> number, Symbol, Name or tuple."""
        fails = []
        for command in forms:
            try:
                return command, self.body(command, values, token)
            except _Fail as fail:
                fails.append((self.depth(command, values, fail), fail))
        if len(fails) > 1 and len({f.text for _, f in fails}) > 1:
            best = max(d for d, _ in fails)
            found = [f for d, f in fails if d == best]
            if len(found) > 1:
                usage = " albo ".join(c.usage() for c in forms)
                raise _Fail(token, "te wartości nie pasują: %s" % usage)
            raise found[0]
        raise fails[0][1]

    @staticmethod
    def depth(_command, values, fail):
        """How far a form got: the place of the value that did not fit."""
        for n, value in enumerate(values):
            if value[1] is fail.token:
                return n
        return -1

    def body(self, command, values, token):
        out, at = {}, 0
        for f, default in command.args:
            if at >= len(values):
                if default is None:
                    raise _Fail(token, "brakuje wartości „%s”: %s" % (f.name, command.usage()))
                out[f.name] = self.default(f, default)
                continue
            value = values[at]
            if f.type in "pq" and value[0] != "point":  # x, y, z written without parentheses of their own
                count = 3 if f.type == "p" else 2
                plain = values[at:at + count]
                if len(plain) == count and all(self.constant(v) for v in plain):
                    value, at = ("point", value[1], plain), at + count - 1
            at += 1
            out[f.name] = self.convert(command, f, value)
        if at < len(values):
            raise _Fail(values[at][1], "za dużo wartości: %s" % command.usage())
        for f in command.fields:
            if f.name:
                out.setdefault(f.name, 0)
        return out

    @staticmethod
    def default(f, text):
        if f.type == "p":
            return (0, 0, 0)
        if f.type == "q":
            return (0, 0)
        return cmds.names(f.names)[text] if f.names and not re.match(r"-?\d", text) else int(text)

    def convert(self, command, f, value):
        found = value if f.type in "rRl" else self.resolve(value)
        if found[0] == "name" and found[2] != value[2]:  # a constant that is another name, of a model perhaps
            found = ("name", replace(value[1], text=found[2]), found[2])
        value = found
        kind, token = value[0], value[1]
        if f.type in "pq":
            return self.point(command, f, value)
        if f.type in "cd":
            size = 3 if f.type == "c" else 2
            numbers = [self.number(v) for v in value[2]] if kind == "point" else []
            if len(numbers) != size or any(n != int(n) or not 0 <= n < 256 for n in numbers):
                raise _Fail(token, "%s to kratka mapy: (x, y%s) w liczbach całkowitych" % (f.name, ", z" if size == 3 else ""))
            return tuple(int(n) for n in numbers)
        if f.type in "rR":
            if kind == "number" and value[2] == 0 and (f.type == "R" or not self.strict):
                return 0
            if kind != "name":
                raise _Fail(token, "%s: tu powinna być nazwa (%s)" % (f.name, KINDS.get(f.names, "postać, auto lub obiekt")))
            return self.refer(token, {f.names} if f.names else {"char", "car", "obj", "sound"})
        if f.type == "l":
            if kind != "name":
                raise _Fail(token, "%s: tu powinna być nazwa funkcji" % f.name)
            return self.refer(token, {"function"})
        if f.type == "t":
            return self.text_value(value)
        if f.type in "sSz" or f.type == "o" and kind == "text":
            return self.name_value(f, value)
        if kind == "name" and f.names in cmds.LISTS and token.word in cmds.names(f.names):
            number = cmds.names(f.names)[token.word]
            return 0xFFFF if f.names == "switch" and token.word == "ON" and f.type == "H" and f.name == "count" else number
        if f.type == "o" and kind == "name":
            return self.refer(token, None)
        if kind == "name":
            if f.names in cmds.LISTS:
                import difflib
                near = difflib.get_close_matches(token.word, cmds.names(f.names), 1, 0.6)
                raise _Fail(token, "%s: nieznana nazwa %s%s" % (f.name, token.text, ", może %s?" % near[0] if near else ""))
            raise _Fail(token, "%s: tu powinna być liczba, a nie %s" % (f.name, token.text))
        if kind != "number":
            raise _Fail(token, "%s: tu powinna być liczba" % f.name)
        number = value[2]
        if f.type == "f":
            return cmds.fix16(number)
        if f.type == "a" and number < 0:
            number %= 360
        if number != int(number):
            raise _Fail(token, "%s: tu powinna być liczba całkowita" % f.name)
        return int(number)

    def point(self, command, f, value):
        token = value[1]
        if value[0] != "point":
            raise _Fail(token, "%s: tu powinno być (x, y%s)" % (f.name, ", z" if f.type == "p" else ""))
        numbers = [float(self.number(v)) for v in value[2]]
        if len(numbers) not in ((2, 3) if f.type == "p" else (2,)):
            raise _Fail(token, "%s: tu powinno być (x, y%s)" % (f.name, "[, z]" if f.type == "p" else ""))
        if any(not -1000 < n < 1000 for n in numbers) or f.name in ("pos", "phone") and not all(0 <= n <= 256 for n in numbers[:2]):
            raise _Fail(token, "%s: poza mapą (0-255)" % f.name)
        if f.type == "p" and len(numbers) == 2:
            if command.ground_id or command.name in cmds.FINDS_GROUND:
                found = Ground((*map(cmds.fix16, numbers), cmds.fix16(cmds.GROUND)))
                return found
            height = self.ground(*numbers) if self.ground else None
            if height is None:
                raise _Fail(token, "%s: to polecenie potrzebuje wysokości, (x, y, z)" % f.name)
            numbers.append(height)
        return tuple(map(cmds.fix16, numbers))

    def text_value(self, value):
        kind, token = value[0], value[1]
        if kind == "text":
            return self.text_number(value[2])
        if kind == "number":
            if value[2] != int(value[2]) or not 0 <= value[2] < 65536:
                raise _Fail(token, "numer tekstu: od 0 do 65535")
            return int(value[2])
        symbol = self.scope.find(token.text) if kind == "name" else None
        if not symbol or symbol.kind != "text":
            raise _Fail(token, "tu powinien być tekst: „treść” w cudzysłowie, nazwa z TEXT albo numer tekstu gry")
        return symbol.value

    def name_value(self, f, value):
        kind, token = value[0], value[1]
        if f.names == "mission":
            symbol = self.scope.find(token.text) if kind == "name" else None
            if not symbol or symbol.kind != "mission":
                raise _Fail(token, "%s: tu powinna być nazwa misji (MISSION nazwa ... ENDMISSION)" % f.name)
            return self.names.setdefault(("mission", token.text), Name(token.text + ".mis", 21))
        if kind == "number" and value[2] == -1 and f.type in "So":
            return 0xFFFF
        symbol = self.scope.find(token.text) if kind == "name" else None
        if symbol and symbol.kind == "zone":
            return symbol
        if kind != "text":
            raise _Fail(token, "%s: tu powinna być nazwa w cudzysłowie" % f.name)
        if not 0 < len(value[2]) <= 60 or not value[2].isascii():
            raise _Fail(token, "%s: nazwa ma mieć od 1 do 60 zwykłych liter" % f.name)
        return self.names.setdefault(("name", value[2].lower()), Name(value[2], 10))

    # -- the files ----------------------------------------------------------------------------------------------------

    def write(self):
        for n, made in enumerate(self.script.made, 1):
            made.index = n
        base = len(self.script.made) + 1
        for mission in self.missions:
            for n, made in enumerate(mission.made):
                made.index = base + n
        for n, name in enumerate(v for k, v in self.names.items() if k[0] != "zone"):
            name.index = FIRST_STRING + n
        for (kind, text), name in self.names.items():
            if kind == "zone":
                name.index = self.script.symbols[text].made.index
        pointers, data = self.data(self.script.made, FIRST_OFFSET)
        room = POINTERS - (MISSION_POINTERS if self.missions else 0)
        end = FIRST_OFFSET + len(data)
        sizes = []
        if base > room:
            sizes.append("skrypt ma %d poleceń, mieści się %d" % (base - 1, room - 1))
        if end > DATA - (MISSION_DATA if self.missions else 0):
            sizes.append("skrypt zajmuje %d bajtów, mieści się %d" % (end, DATA - (MISSION_DATA if self.missions else 0)))
        if len(self.missions) > MISSIONS:
            sizes.append("misji jest %d, mieści się %d" % (len(self.missions), MISSIONS))
        table = b"".join(self.string(name) for name in self.names.values())
        if len(table) > STRINGS or len(self.names) > 998:
            sizes.append("za dużo nazw okolic, gangów i misji")
        files = {}
        for mission in self.missions:
            places, body = self.data(mission.made, end)
            if len(mission.made) > MISSION_POINTERS or len(body) > MISSION_DATA:
                sizes.append("misja %s jest za długa (%d poleceń, %d bajtów; mieści się %d i %d)" % (
                    mission.name, len(mission.made), len(body), MISSION_POINTERS, MISSION_DATA))
                continue
            if end + len(body) > DATA:
                continue  # said above
            places += [0] * (MISSION_POINTERS - len(places))
            files[mission.name] = struct.pack("<HHI%dH" % MISSION_POINTERS, base, mission.start.index, len(body), *places) + body
        if sizes:
            raise ScriptError([Problem(1, 1, text) for text in sizes])
        pointers = [0] + pointers + [0] * (POINTERS - 1 - len(pointers))
        main = struct.pack("<%dH" % POINTERS, *pointers) + bytes(FIRST_OFFSET) + data
        main += bytes(12000 + DATA - len(main)) + struct.pack("<H", len(table)) + table + bytes(STRINGS - len(table))
        return main, files

    def data(self, made, at):
        pointers, out = [], bytearray()
        for m in made:
            follow = m.index + 1 if m.next is None else -1 if m.next == -1 else m.next.target.index
            if m.command.name == "IF_JUMP":
                body = struct.pack("<BBH", 1 if m.values["on_true"] else 0, 0, m.values["else"].target.index)
            else:
                values = {k: v.index if isinstance(v, Name) else v.made.index if isinstance(v, Symbol) else v
                          for k, v in m.values.items()}
                try:
                    body = cmds.pack(m.command, values)
                except ValueError as error:
                    self.fault(m.token, str(error))
                    body = bytes(m.command.size)
            pointers.append((at + len(out)) & 0xFFFF)
            out += struct.pack("<hHhh", m.index, m.id, follow, 1 if m.same_frame else 0) + body
        return pointers, bytes(out)

    @staticmethod
    def string(name):
        text = name.text.encode("ascii") + b"\0"
        if len(text) % 2 == 0:  # 9 bytes before it: every entry starts at an even place
            text += b"\0"
        return struct.pack("<hhhhB", name.index, 0, name.type, 0, len(text)) + text


class Ground(tuple):
    """A point given without a z."""
    no_z = True


KINDS = {"char": "postać", "car": "auto", "obj": "obiekt", "counter": "licznik", "arrow": "strzałka", "timer": "zegar",
         "screen": "licznik na ekranie", "bonus": "zadanie na czas", "light": "światło", "sound": "dźwięk",
         "generator": "znajdźka (GENERATOR)", "destructor": "niszczarka", "conveyor": "taśmociąg", "crane": "dźwig",
         "crusher": "zgniatarka", "door": "brama", "thread": "wyzwalacz (TRIGGER_...)", "zone": "okolica", "function": "funkcja",
         "mission": "misja", "const": "stała", "text": "tekst"}


def compile_script(*sources, ground=None, strict=True):
    """Compiles sources, each a text or a (file name, text), as one script: their LEVELSTART parts run one after another.

    `ground(x, y)` gives the height of the ground for points without a z, where the game does not find it itself. -> Program;
    ScriptError when anything is wrong.
    """
    compiler = Compiler(ground, strict)
    for source in sources:
        file, text = source if isinstance(source, tuple) else ("", source)
        compiler.read(text, file)
    if compiler.script.start or not compiler.problems:
        compiler.make()
    main, files = (b"", {}) if compiler.problems else compiler.write()
    if compiler.problems:
        raise ScriptError(sorted(compiler.problems, key=lambda p: (p.file, p.line, p.column)))
    symbols = [(s.kind, s.name, s.token.line, s.token.file, scope.name)
               for scope in (compiler.script, *compiler.missions) for s in scope.symbols.values()]
    made = [m for s in (compiler.script, *compiler.missions) for m in s.made]
    return Program(main, files, dict(compiler.texts), compiler.warnings, symbols, len(made), made)
