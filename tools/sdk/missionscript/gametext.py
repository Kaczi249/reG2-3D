"""The game's texts, data/<letter of the language>.gxt (Source/TextTable.cpp): reading them, and adding a script's own.

    "GBL" + the language's letter, u16 100, then parts, each a 4-letter name, u32 size and its bytes:
    TKEY    for each text u32 place in TDAT (bytes) and char[8] key, sorted by key; what a script says has its number as key
    TDAT    the texts, u16 for each character, ended by a 0

A character past 127 is the number of a picture in the font, not Unicode. Letters the fonts lack and the game builds itself
(port/src/glyphs.hpp: Polish, Cyrillic, Turkish) are 0xE000 + their Unicode number. A text that starts with ! and one of the
letters of WHO has both in one character: whose sign the message shows. # turns the other colour on and off.
"""
import os
import re
import struct

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
BUILT = 0xE000


def _numbers(path, start):
    source = open(os.path.join(ROOT, path), encoding="latin1").read()
    body = source[source.index("{", source.index(start)) + 1:]
    body = re.sub(r"//[^\n]*", "", body[:body.index("}")])
    return [int(n, 0) for n in re.findall(r"0x[0-9A-Fa-f]+|\d+", body)]


def _alphabet():
    codes = {chr(c): c for c in range(32, 127)}
    codes["\n"] = 10
    codes.update({chr(128 + n): c for n, c in enumerate(_numbers("Source/TextTable.cpp", "kExtendedWesternCharMap[128]")) if c})
    codes.update({chr(c): BUILT + c for c in _numbers("port/src/glyph_compose.cpp", "kLetters[] =") if chr(c) not in codes})
    return codes


CODES = _alphabet()
LETTERS = {c: ch for ch, c in reversed(list(CODES.items()))}
LOOKALIKES = str.maketrans({"„": '"', "”": '"', "“": '"', "’": "'", "‘": "'", "–": "-", "—": "-", "…": "...", "\u00a0": " "})

WHO = {"z": "Zaibatsu", "l": "Loonies", "y": "Yakuza", "s": "Scientists", "r": "Rednecks", "k": "Krishna", "m": "Russians",
       "n": "nobody's", "p": "police", "S": "taxi"}


def encode(text):
    """-> (the character numbers, the characters no font of the game has)."""
    text, sign = text.translate(LOOKALIKES), []
    if text[:1] == "!" and text[1:2] in WHO and len(text) > 2:
        text, sign = text[2:], [ord("!") << 8 | ord(text[1])]
    return sign + [CODES.get(ch, ord("?")) for ch in text], sorted({ch for ch in text if ch not in CODES})


def decode(codes):
    return "".join("!" + chr(c & 255) if c >> 8 == ord("!") else LETTERS.get(c, "\N{REPLACEMENT CHARACTER}") for c in codes)


def read(path):
    """-> (the six bytes at the start, {key: the character numbers})."""
    data = open(path, "rb").read()
    parts, at = {}, 6
    if data[:3] != b"GBL":
        raise ValueError("%s is not a text file of the game" % path)
    while at + 8 <= len(data):
        size = struct.unpack_from("<I", data, at + 4)[0]
        parts[data[at:at + 4]] = data[at + 8:at + 8 + size]
        at += 8 + size
    keys, body = parts[b"TKEY"], parts[b"TDAT"]
    chars = struct.unpack("<%dH" % (len(body) // 2), body[:len(body) // 2 * 2])
    out = {}
    for place, key in struct.iter_unpack("<I8s", keys):
        end = chars.index(0, place // 2)
        out[key.split(b"\0")[0].decode("latin1")] = list(chars[place // 2:end])
    return data[:6], out


def script_texts(path):
    """The texts a script can show: {number: text}."""
    return {int(key): decode(codes) for key, codes in read(path)[1].items() if key.isdigit()}


def pack(head, texts):
    keys, body = [], []
    for key in sorted(texts, key=lambda k: k.encode("latin1")):
        keys.append(struct.pack("<I8s", 2 * len(body), key.encode("latin1")))
        body += [*texts[key], 0]
    keys, body = b"".join(keys), struct.pack("<%dH" % len(body), *body)
    return head + b"TKEY" + struct.pack("<I", len(keys)) + keys + b"TDAT" + struct.pack("<I", len(body)) + body


def add(source, target, texts):
    """Writes the text file `source` with more texts ({number: text}) as `target`, a file of its own even where a link to the
    game's file stood."""
    head, all_texts = read(source)
    all_texts.update({str(number): encode(text)[0] for number, text in texts.items()})
    data = pack(head, all_texts)
    if os.path.realpath(source) == os.path.realpath(target) and not os.path.islink(target):
        raise ValueError("%s: the game's own file is not written" % target)
    with open(target + ".new", "wb") as out:
        out.write(data)
    os.replace(target + ".new", target)  # takes the place of a link, the file behind it stays


def files(data_dir):
    """The text files of the game folder, by language."""
    return sorted(n for n in os.listdir(data_dir) if re.fullmatch(r"[a-z]\.gxt", n.lower()))
