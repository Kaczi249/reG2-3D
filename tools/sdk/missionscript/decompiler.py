"""The decompiler: a script of the game -> source that compiles to the same program.

The compiled file has no blocks, only commands that say which comes next and jumps on the last question's answer. The way
through them is made into a graph (a node = an order, or a question with a way for yes and one for no), and IF and WHILE are
found in it again; what does not fit them becomes a GOTO.
"""
import os
import re
import struct
from dataclasses import dataclass

from . import commands as cmds
from .compiler import DATA, MISSION_POINTERS, POINTERS

ENDS = {"RETURN", "LEVELEND", "MISSIONEND"}
FLOW = {"GOTO", "IF_JUMP", "NOT", "FUNCTION", "LEVELSTART", "MISSIONSTART"}
STEPS = {"INCREMENT": "++", "DECREMENT": "--"}
SIGNS = {"PLUS": "+", "MINUS": "-", "MULT": "*", "DIV": "/", "MOD": "%"}
COMPARES = {"EQUAL": "==", "LESS": "<", "GREATER": ">", "LEQUAL": "<=", "GEQUAL": ">="}
AGAINST = {"==": "!=", "<": ">=", ">": "<=", "<=": ">", ">=": "<"}


@dataclass
class Line:
    index: int
    command: object
    id: int
    next: int
    same_frame: bool
    values: dict


class Script:
    """The commands of a compiled script, or of one of its missions on top of it."""

    def __init__(self, lines, strings, base=0, parent=None):
        self.own, self.strings, self.base, self.parent = lines, strings, base, parent
        self.lines = {**(parent.lines if parent else {}), **lines}

    @classmethod
    def main(cls, data):
        pointers = struct.unpack_from("<%dH" % POINTERS, data)
        body = data[12000:12000 + DATA]
        strings, at = {}, 12000 + DATA + 2
        end = at + struct.unpack_from("<H", data, at - 2)[0]
        while at < end:
            index, _, kind, _, length = struct.unpack_from("<hhhhB", data, at)
            strings[index] = (kind, data[at + 9:at + 9 + length].split(b"\0")[0].decode("latin1"))
            at += 9 + length
        return cls(cls.read(pointers, body, 0, 0), strings)

    def mission(self, data):
        base, _start, _length, *pointers = struct.unpack_from("<HHI%dH" % MISSION_POINTERS, data)
        return Script(self.read(pointers, data[8 + 2 * MISSION_POINTERS:], pointers[0], base), self.strings, base, self)

    @staticmethod
    def read(pointers, body, start, base):
        lines = {}
        for n, at in enumerate(pointers):
            if not at:
                continue
            _, number, follow, flag = struct.unpack_from("<hHhh", body, at - start)
            command = cmds.BY_ID.get(number)
            if not command:
                raise ValueError("nieznane polecenie nr %d" % number)
            at += 8 - start
            values = cmds.unpack(command, body[at:at + command.size].ljust(command.size, b"\0"))
            lines[base + n] = Line(base + n, command, number, follow, flag == 1, values)
        return lines

    def starts(self):
        """The commands where a part begins: every function, then the start itself."""
        found = [i for i, line in self.own.items() if line.command.name == "FUNCTION"]
        return found + [i for i, line in self.own.items() if line.command.name in ("LEVELSTART", "MISSIONSTART")]


@dataclass
class Node:
    line: Line
    ways: list  # the next node; two for a question: yes, no


def at_load(command):
    return command.declares or command.name in cmds.AT_LOAD and command.name not in cmds.ALSO_RUN


class Graph:
    """The way through one function."""

    def __init__(self, script, start):
        self.script, self.nodes = script, {}
        self.first = self.follow(script.lines[start].next)
        waiting = [self.first]
        while waiting:
            index = waiting.pop()
            if index is None or index in self.nodes:
                continue
            line = script.lines[index]
            if line.command.name in ENDS:
                ways = []
            elif self.asked(line):
                ways = [self.follow(line.next, True), self.follow(line.next, False)]
            else:
                ways = [self.follow(line.next)]
            self.nodes[index] = Node(line, ways)
            waiting += ways

    def asked(self, line):
        command = line.command
        if command.name not in cmds.ALSO_ASK:
            return command.kind == "?" or command.name[:-2] in COMPARES
        index = line.next
        while index != -1 and self.script.lines[index].command.name in ("NOT", "GOTO"):
            index = self.script.lines[index].next
        return index != -1 and self.script.lines[index].command.name == "IF_JUMP"

    def follow(self, index, answer=None):
        """The next thing that is done from `index` on, the last question having had this answer."""
        seen = set()
        while index != -1:
            if (index, answer) in seen:
                raise ValueError("pusta pętla w poleceniu %d" % index)
            seen.add((index, answer))
            line = self.script.lines[index]
            name = line.command.name
            if name == "NOT":
                answer = None if answer is None else not answer
            elif name == "IF_JUMP":
                if answer is None:
                    raise ValueError("skok bez pytania w poleceniu %d" % index)
                if bool(line.values["on_true"]) == answer:
                    index = line.values["else"]
                    continue
            elif name not in FLOW and not at_load(line.command):  # those stand among the orders too, where they do nothing
                return index
            index = line.next
        return None


class Writer:
    """The source of one script with its missions."""

    def __init__(self, script, texts=None):
        self.script = script
        self.out = []
        self.texts = texts or {}
        self.names = {}
        self.name_all(script)

    def name_all(self, script):
        words = {"char": "ped", "function": "part", "thread": "trigger", "screen": "shown"}
        for index, line in script.own.items():
            command = line.command
            if command.name == "PLAYER_PED":
                first = not any(n == "player" for n in self.names.values())
                self.names[index] = "player" if first else "player_%d" % index
            elif command.kind == "zone":
                self.names[index] = self.plain(script.strings[index][1], "zone_%d" % index)
            elif command.declares or command.name == "FUNCTION":
                kind = command.kind if command.declares else "function"
                self.names[index] = "%s_%d" % (words.get(kind, kind), index)

    @staticmethod
    def plain(text, otherwise):
        return text if re.fullmatch(r"[A-Za-z_]\w*", text) and text.upper() not in cmds.BY_NAME else otherwise

    # -- values ---------------------------------------------------------------------------------------------------------

    @staticmethod
    def fix(value):
        for digits in range(1, 7):
            text = "%.*f" % (digits, value / cmds.FIX)
            if cmds.fix16(text) == value:
                return text
        return repr(value / cmds.FIX)

    def value(self, line, f):
        value = line.values[f.name]
        if f.type in "pq":
            if f.type == "p" and value[2] == cmds.fix16(cmds.GROUND) and line.command.ground_id:
                value = value[:2]
            return "(%s)" % ", ".join(map(self.fix, value))
        if f.type in "cd":
            return "(%s)" % ", ".join(map(str, value))
        if f.type == "f":
            return self.fix(value)
        if f.type in "rRl":  # a few of the game's jobs name a command that makes nothing
            return self.names.get(value, "0")
        if f.type in "sSz":
            return self.string(value)
        if f.type == "o":
            return self.either(line, value)
        if f.names == "switch" and f.name == "count":
            return "ON" if value == 0xFFFF else str(value)
        if value == 0xFFFF and f.type == "H":
            return "-1"
        if f.names in cmds.LISTS:
            return cmds.name_of(f.names, value) or str(value)
        return "0x%06X" % value if f.name == "colour" else str(value)

    def string(self, index):
        if index == 0xFFFF:
            return "-1"
        if index in self.names:
            return self.names[index]
        kind, text = self.script.strings[index]
        if kind == 21:
            return self.mission_name(text)
        return '"%s"' % text

    @staticmethod
    def mission_name(text):
        return os.path.splitext(text)[0]

    def either(self, line, value):
        """A thing, a model, an occupation or a gang: what the other values say it is."""
        name = line.command.name
        if name == "START_BONUS":
            kind = line.values["kind"]
            if kind in (2, 3):
                return self.string(value)
            word = cmds.name_of("car" if kind == 0 else "occupation", value)
            return word if word and cmds.names("any").get(word) == value else "-1" if value == 0xFFFF else str(value)
        if name.startswith("DOOR_") and line.values["open"] not in (2, 4, 6):
            return cmds.name_of("car", value) if line.values["open"] == 3 else str(value)
        return self.names.get(value, str(value))

    def values(self, line):
        """The values as the source has them, the last ones left out where they are what is taken without them."""
        args = list(line.command.args)
        words = [self.value(line, f) for f, _ in args]
        while args and args[-1][1] is not None:
            f, default = args[-1]
            taken = (0,) * (cmds.SIZES[f.type] // 4) if f.type in "pq" else cmds.names(f.names)[default] \
                if f.names in cmds.LISTS and not re.match(r"-?\d", default) else int(default)
            have = line.values[f.name]
            if have != taken and not (taken == -1 and have == 0xFFFF):
                break
            args.pop()
            words.pop()
        return words

    # -- lines ------------------------------------------------------------------------------------------------------------

    def statement(self, line):
        name, v = line.command.name, line.values
        if name in STEPS:
            return STEPS[name] + self.names[v["counter"]]
        if name == "SET":
            return "%s = %d" % (self.names[v["counter"]], v["value"])
        if name == "GOSUB":
            return "GOSUB %s" % self.names[v["function"]]
        if name[:-2] in SIGNS:
            other = str(v["b"]) if name.endswith("_I") else self.names[v["b"]]
            return "%s = %s %s %s" % (self.names[v["to"]], self.names[v["a"]], SIGNS[name[:-2]], other)
        words = self.values(line)
        says = [self.texts[v[f.name]] for f in line.command.fields if f.type == "t" and v[f.name] in self.texts]
        said = "  // " + " ".join(says[0].split()) if says else ""
        return ("%s (%s)" % (name, ", ".join(words)) if words else name) + said

    def question(self, line, no=False):
        name, v = line.command.name, line.values
        if name[:-2] in COMPARES:
            sign = COMPARES[name[:-2]]
            other = str(v["b"]) if name.endswith("_I") else self.names[v["b"]]
            return "%s %s %s" % (self.names[v["a"]], AGAINST[sign] if no else sign, other)
        words = self.values(line)
        return "%s%s%s" % ("NOT " if no else "", name, " (%s)" % ", ".join(words) if words else "")

    def text(self):
        out = self.out
        out.append("// Decompiled by the reG2-3D SDK")
        self.scope(self.script, 0)
        return "\n".join(out) + "\n"

    def scope(self, script, indent):
        out, pad = self.out, "    " * indent
        last = None
        for line in script.own.values():
            command = line.command
            if not (command.declares or command.name in cmds.AT_LOAD):
                continue
            if script.parent and not command.declares:
                continue  # one job has such an order, where the game never comes to it
            if command.kind != last:
                out.append("")
                last = command.kind
            words = self.values(line)
            if command.declares:
                out.append(pad + "%s %s%s" % (command.name, self.names[line.index], " = " + " ".join(words) if words else ""))
            else:
                out.append(pad + "%s (%s)" % (command.name, ", ".join(words)))
        for start in script.starts():
            name = script.lines[start].command.name
            end = {"FUNCTION": "ENDFUNCTION", "LEVELSTART": "LEVELEND", "MISSIONSTART": "MISSIONEND"}[name]
            out.append("")
            out.append(pad + (name + " " + self.names[start] if name == "FUNCTION" else name))
            out += Shape(self, Graph(script, start)).lines(indent + 1)
            out.append(pad + end)


class Shape:
    """IF, WHILE and GOTO from a graph."""

    def __init__(self, writer, graph):
        self.writer, self.nodes, self.first = writer, graph.nodes, graph.first
        self.before = {i: 0 for i in self.nodes}
        for node in self.nodes.values():
            for way in node.ways:
                if way is not None:
                    self.before[way] += 1
        self.order, self.heads, self.back = self.walk()
        self.place = {index: n for n, index in enumerate(self.order)}
        self.reach = {}
        self.done, self.labels, self.text = {}, set(), []

    def walk(self):
        """The nodes from first to last, and where a way leads back: {head of a loop: nodes of the loop}."""
        order, state, back = [], {}, set()
        stack = [(self.first, iter(self.ways(self.first)))]
        state[self.first] = 1
        while stack:
            index, ways = stack[-1]
            for way in ways:
                if way not in state:
                    state[way] = 1
                    stack.append((way, iter(self.ways(way))))
                    break
                if state[way] == 1:
                    back.add((index, way))
            else:
                state[index] = 2
                order.append(index)
                stack.pop()
        order.reverse()
        sources = {i: [] for i in self.nodes}
        for i in self.nodes:
            for way in self.ways(i):
                sources[way].append(i)
        heads = {}
        for tail, head in back:
            inside, waiting = heads.setdefault(head, {head}), [tail]
            while waiting:
                index = waiting.pop()
                if index not in inside:
                    inside.add(index)
                    waiting += sources[index]
        return order, heads, back

    def ways(self, index):
        return [w for w in self.nodes[index].ways if w is not None]

    def reached(self, index):
        """Everything that can come after a node, itself included, without going back."""
        if index is None:
            return frozenset()
        for i in reversed(self.order[self.place[index]:]):
            if i not in self.reach:
                self.reach[i] = frozenset([i]).union(*(self.reach[w] for w in self.ways(i) if (i, w) not in self.back))
        return self.reach[index]

    def lines(self, indent):
        self.write(self.first, (), indent)
        while self.text and self.text[-1][2] == "RETURN" and self.text[-1][1] == indent:
            index = self.text.pop()[0]
            if index in self.labels:
                self.text.append((index, indent, "RETURN"))
                break
        end = next((i for i, n in self.nodes.items() if n.line.command.name == "LEVELEND"), None)
        way = "GOTO place_%s" % end
        if end is not None and self.text and self.text[-1][1:] == (indent, way):
            self.text.pop()
        self.join_else()
        out, opened = [], 0
        for index, depth, line in self.text:
            if index in self.labels:
                self.labels.discard(index)
                out.append("    " * (depth - 1) + "place_%d:" % index)
            if line == "ENDEXEC":
                if not opened:
                    continue  # the game's scripts have some with nothing to end; they do nothing
                opened -= 1
            opened += line == "EXEC"
            out.append("    " * depth + line)
        out += ["    " * indent + "ENDEXEC"] * opened
        if any(line == way for _, _, line in self.text):
            out.append("    " * (indent - 1) + "place_%d:" % end)
        return out

    def join_else(self):
        """ELSE with nothing but an IF in it -> ELSEIF."""
        text = self.text
        for at in reversed(range(len(text) - 1)):
            _, depth, line = text[at]
            index, inner, first = text[at + 1]
            if line != "ELSE" or inner != depth + 1 or not first.startswith("IF ") or index in self.labels:
                continue
            end = next(n for n in range(at + 1, len(text)) if text[n][1] == depth and text[n][2] == "ENDIF")
            if text[end - 1][1:] != (inner, "ENDIF") or any(d == inner and not t.startswith("ELSE")
                                                             for _, d, t in text[at + 2:end - 1]):
                continue
            text[at:end] = [(None, depth, "ELSE" + first), *((i, d - 1, t) for i, d, t in text[at + 2:end - 1])]

    def say(self, index, indent, line):
        self.text.append((index, indent, line))

    def write(self, index, stops, indent):
        """From a node on, up to one of `stops` (the innermost last)."""
        while index is not None and not (stops and index == stops[-1]):
            if index in self.done or index in stops:
                self.labels.add(index)
                self.say(None, indent, "GOTO place_%d" % index)
                return
            if index in self.heads and index not in self.open_heads(stops):
                index = self.loop(index, stops, indent)
                continue
            node = self.nodes[index]
            self.done[index] = True
            if node.line.command.name == "LEVELEND":  # not a RETURN: from inside a block it is a way to the end
                del self.done[index]
                self.say(None, indent, "GOTO place_%d" % index)
                return
            if not node.ways:
                self.say(index, indent, "RETURN")
                return
            if len(node.ways) == 1:
                self.say(index, indent, self.writer.statement(node.line))
                index = node.ways[0]
                continue
            index = self.fork(index, stops, indent)

    def open_heads(self, stops):
        return [s for s in stops if s in self.heads]

    # a condition: a question ("ask", line, no), or ("AND"|"OR", a, b)

    def condition(self, index):
        """The question at a node with those that belong to it; -> condition, the ways for yes and no."""
        node = self.nodes[index]
        out, (yes, no) = ("ask", node.line, False), node.ways
        while True:
            for way, other, word in ((yes, no, "AND"), (no, yes, "OR")):
                if way is None or way == index or way in self.heads or self.before[way] != 1 or way in self.done:
                    continue
                more = self.nodes[way]
                if len(more.ways) != 2 or other not in more.ways:
                    continue
                self.done[way] = True
                turned = more.ways[1 if word == "AND" else 0] != other  # which of its answers leads where `other` does
                out = (word, out, ("ask", more.line, turned))
                on = more.ways[0 if word == "AND" else 1] if not turned else more.ways[1 if word == "AND" else 0]
                yes, no = (on, other) if word == "AND" else (other, on)
                break
            else:
                return out, yes, no

    def spell(self, condition, no=False, inside=""):
        if condition[0] == "ask":
            return self.writer.question(condition[1], condition[2] != no)
        word = {"AND": "OR", "OR": "AND"}[condition[0]] if no else condition[0]
        text = "%s %s %s" % (self.spell(condition[1], no, word), word, self.spell(condition[2], no, word))
        return "(%s)" % text if inside and inside != word else text

    def loop(self, head, stops, indent):
        """WHILE ... ENDWHILE; -> the node after it."""
        inside = self.heads[head]
        node = self.nodes[head]
        word = "WHILE_EXEC" if node.line.same_frame and all(self.nodes[w].line.same_frame for w in self.ways(head)
                                                            if w in inside) else "WHILE"
        if len(node.ways) == 2:
            before = dict(self.done)
            self.done[head] = True
            condition, yes, no = self.condition(head)
            if (yes in inside) != (no in inside):
                turned = yes not in inside
                after = yes if turned else no
                self.say(head, indent, "%s %s" % (word, self.spell(condition, turned)))
                self.write(no if turned else yes, (*stops, after, head), indent + 1)
                self.say(None, indent, "ENDWHILE")
                return after
            self.done = before
        after = [w for i in inside for w in self.ways(i) if w not in inside]
        after = min(after, key=self.place.get) if after else None
        self.say(head, indent, word + " TRUE")
        # the head is written as any other node: inside, the way back to it is the end of the loop
        if len(node.ways) == 2:
            follow = self.fork(head, (*stops, after, head), indent + 1)
        else:
            self.done[head] = True
            if node.ways:
                self.say(None, indent + 1, self.writer.statement(node.line))
            follow = node.ways[0] if node.ways else None
        self.write(follow, (*stops, after, head), indent + 1)
        self.say(None, indent, "ENDWHILE")
        return after

    def fork(self, index, stops, indent):
        """IF ... ENDIF; -> the node after it."""
        self.done[index] = True
        condition, yes, no = self.condition(index)
        if yes == no:
            self.say(index, indent, "IF %s" % self.spell(condition))
            self.say(None, indent, "ENDIF")
            return yes
        both = self.reached(yes) & self.reached(no)
        # ways that lead back to the head of the loop we are in meet there
        head = self.open_heads(stops)[-1:] or [None]
        meet = min(both, key=self.place.get) if both else None
        if yes == head[0] or no == head[0]:
            meet = head[0]
        elif meet is None and head[0] is not None and stops and stops[-1] == head[0]:
            meet = head[0]
        elif meet is None and stops and stops[-1] in (yes, no):
            meet = stops[-1]
        if meet is not None and meet == head[0]:  # one that never gets back there ends: no ELSE after it
            stays = self.heads[meet]
            if yes not in stays or no not in stays:
                meet = None
        if meet is None:  # one of them ends: it goes inside, the other follows
            inner, outer, turned = yes, no, False
            stays = self.heads.get(head[0])
            if stays and (yes in stays) != (no in stays):
                turned = yes in stays
            else:
                turned = len(self.reached(yes)) > len(self.reached(no))
            if turned:
                inner, outer = no, yes
            self.say(index, indent, "IF %s" % self.spell(condition, turned))
            self.write(inner, (*stops, outer), indent + 1)
            self.say(None, indent, "ENDIF")
            return outer
        if yes == meet:
            self.say(index, indent, "IF %s" % self.spell(condition, True))
            self.write(no, (*stops, meet), indent + 1)
        else:
            self.say(index, indent, "IF %s" % self.spell(condition))
            self.write(yes, (*stops, meet), indent + 1)
            if no != meet:
                mark = len(self.text)
                self.say(None, indent, "ELSE")
                self.write(no, (*stops, meet), indent + 1)
                if len(self.text) == mark + 1:
                    self.text.pop()
        self.say(None, indent, "ENDIF")
        return meet


def decompile(main, missions=(), texts=None):
    """Source of a compiled script; `missions`: the bytes of its jobs by name; `texts`: {number: text}, said in comments."""
    script = Script.main(main)
    writer = Writer(script, texts)
    text = [writer.text()]
    for name, data in dict(missions).items():
        part = script.mission(data)
        inner = Writer(part, texts)
        inner.names = {**writer.names, **inner.names}
        inner.scope(part, 1)
        text.append("\n".join(["", "MISSION " + name, *inner.out, "ENDMISSION", ""]))
    return "".join(text)


def read_files(path):
    """The files of a script of the game: its .scr and those of its jobs, in the folder of the same name; -> decompile's."""
    folder, stem = os.path.dirname(path), os.path.splitext(os.path.basename(path))[0]
    main = open(path, "rb").read()
    wanted = [os.path.splitext(t)[0] for k, t in Script.main(main).strings.values() if k == 21]
    jobs, found = {}, {}
    for name in os.listdir(folder):
        if name.lower() == stem.lower() and os.path.isdir(os.path.join(folder, name)):
            found = {os.path.splitext(n)[0].lower(): os.path.join(folder, name, n) for n in os.listdir(os.path.join(folder, name))}
    for name in wanted:
        if name.lower() in found:
            jobs[name] = open(found[name.lower()], "rb").read()
    return main, jobs
