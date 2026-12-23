#!/usr/bin/env python3
"""reG2-3D — the map editor: a standalone 3D view of a GTA2 map with a free camera, tile painting and the edits
kept in a file of their own (never in the `.gmp`).

Run:

    python3 tools/editor3d/mapeditor3d.py --map bil
    python3 tools/editor3d/mapeditor3d.py --map bil --port 8771 --no-open --edits /tmp/bil_edits.csv

The browser gets the map's own blocks (read straight from `<map>.gmp`, no game process needed), the tile art as one
2048x2048 atlas (dumped once by the game with `REG2_3D_TILEATLAS`, cached under the per-user cache folder) and
serves the WebGL editor in `index.html` / `app.js` / `app.css`. Edits are written to a CSV next to the map data
(`<data>/edits3d_<map>.csv` by default) and can be exported as a report.

Edit file: one row per painted face,

    x,y,level,side,tile,word

`side` 0 left (-x), 1 right (+x), 2 top (-y), 3 bottom (+y), 4 lid; `word` the whole 16-bit face word the face takes
(tile + the wall/bullet/flat/mode bits), so the map's collision bits are never touched by accident.
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import _gamedata  # noqa: F401
import _toolpaths  # noqa: F401  (tools/atlas, tools/cars, tools/models, tools/audit, tools/testmap on sys.path)

import argparse
import csv
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "testmap"))
from gmpfile import MapFile  # noqa: E402  (tools/testmap)

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
TILE_MASK = 0x3FF
SIDES = ("left", "right", "top", "bottom", "lid")
BLOCK_FMT = "<3B5H2B"  # x, y, level, lid, left, right, top, bottom, arrows, slope
BLOCK_SIZE = struct.calcsize(BLOCK_FMT)
ATLAS_SIZE = 2048  # 32 x 32 tiles of 64 px
TILE_PX = 64
ATLAS_COLS = 32


def cache_dir():
    if sys.platform == "win32":
        base = os.environ.get("LOCALAPPDATA") or os.path.join(os.path.expanduser("~"), "AppData", "Local")
        return os.path.join(base, "reG2", "editor3d")
    base = os.environ.get("XDG_CACHE_HOME") or os.path.join(os.path.expanduser("~"), ".cache")
    return os.path.join(base, "reg2-editor3d")


def data_dir(override=None):
    return os.path.join(_gamedata.game_dir(override), "data")


def list_maps(folder):
    if not os.path.isdir(folder):
        return []
    return sorted(n[:-4] for n in os.listdir(folder) if n.lower().endswith(".gmp"))


def load_blocks(gmp_path):
    """-> list of (x, y, level, lid, left, right, top, bottom, arrows, slope)."""
    mapfile = MapFile.read(gmp_path)
    rows = []
    for (x, y), (offset, cell) in mapfile.columns.items():
        for k, block in enumerate(cell):
            left, right, top, bottom, lid, arrows, slope = block
            rows.append((x, y, offset + k, lid, left, right, top, bottom, arrows, slope))
    rows.sort(key=lambda r: (r[2], r[1], r[0]))
    return rows


def blocks_packet(rows):
    buf = bytearray(4 + len(rows) * BLOCK_SIZE)
    struct.pack_into("<I", buf, 0, len(rows))
    at = 4
    for x, y, level, lid, left, right, top, bottom, arrows, slope in rows:
        struct.pack_into(BLOCK_FMT, buf, at, x, y, level, lid, left, right, top, bottom, arrows, slope)
        at += BLOCK_SIZE
    return bytes(buf)


# -- the tile atlas ---------------------------------------------------------------------------------------------

def game_binary():
    names = ["release-linux/reG23D", "release-windows/reG23D.exe"]
    for name in names:
        path = os.path.join(ROOT, "release", name)
        if os.path.exists(path):
            return path
    return None


def registry_template(game_root):
    """The registry a throw-away game folder needs for a direct map start: one with a Debug section naming the map."""
    texts = []
    for rel in (os.path.join("test", "gta2_registry.ini"), "gta2_registry.ini"):
        path = os.path.join(game_root, rel)
        if os.path.exists(path):
            texts.append(open(path, "r", encoding="latin1").read())
    for text in texts:
        if "stylename" in text:
            return text
    if not texts:
        return None
    debug = ("[HKLM\\SOFTWARE\\DMA Design Ltd\\GTA2\\Debug]\n"
             "mapname = sz:bil.gmp\n"
             "scriptname = sz:bil.scr\n"
             "skip_frontend = dword:00000001\n"
             "stylename = sz:bil.sty\n")
    return texts[0] + "\n" + debug


def link_dir(src, dst):
    if sys.platform == "win32":
        subprocess.run(["cmd", "/c", "mklink", "/J", dst, src], check=False, capture_output=True)
    else:
        os.symlink(src, dst)


def dump_atlas_with_game(map_name, game_root, out_rgba):
    """Runs the game hidden for one bake with REG2_3D_TILEATLAS, in a throw-away game folder for `map_name`."""
    binary = game_binary()
    template = registry_template(game_root)
    if not binary or not template:
        return "no game build or registry to run the atlas dump (%s)" % (binary or "no registry")
    registry = re.sub(r"(?m)^mapname\s*=.*$", "mapname = sz:%s.gmp" % map_name, template)
    registry = re.sub(r"(?m)^scriptname\s*=.*$", "scriptname = sz:%s.scr" % map_name, registry)
    registry = re.sub(r"(?m)^stylename\s*=.*$", "stylename = sz:%s.sty" % map_name, registry)
    if "skip_frontend" in registry:
        registry = re.sub(r"(?m)^skip_frontend\s*=.*$", "skip_frontend = dword:00000001", registry)
    else:
        registry = registry.replace("[HKLM\\SOFTWARE\\DMA Design Ltd\\GTA2\\Debug]",
                                    "[HKLM\\SOFTWARE\\DMA Design Ltd\\GTA2\\Debug]\n"
                                    "skip_frontend = dword:00000001", 1)
    tmp = tempfile.mkdtemp(prefix="reg2_editor3d_")
    try:
        link_dir(os.path.join(game_root, "data"), os.path.join(tmp, "data"))
        player = os.path.join(tmp, "player")
        if os.path.isdir(os.path.join(game_root, "player")) and sys.platform != "win32":
            os.symlink(os.path.join(game_root, "player"), player)
        else:
            os.makedirs(player, exist_ok=True)
        with open(os.path.join(tmp, "gta2_registry.ini"), "w", encoding="latin1") as handle:
            handle.write(registry)
        env = dict(os.environ)
        env.update({
            "GTA2_NO_MESSAGEBOX": "1",
            "SDL_AUDIODRIVER": "dummy",
            "REG2_3D_HIDDEN": "1",
            "REG2_3D_NOKEY": "1",
            "REG2_3D_MAXFRAMES": "12",
            "REG2_3D_TILEATLAS": out_rgba,
        })
        log_path = os.path.join(tmp, "bake.log")
        with open(log_path, "w") as log:
            subprocess.run([binary], cwd=tmp, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=300,
                           check=False)
        if not os.path.exists(out_rgba):
            tail = ""
            try:
                tail = "".join(open(log_path).readlines()[-6:])
            except OSError:
                pass
            return "the atlas dump produced no file; log:\n" + tail
        return None
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def ensure_atlas(map_name, game_root, rebuild=False):
    """-> path of the cached atlas PNG for the map (built from the game's own tile set on first use)."""
    folder = os.path.join(cache_dir(), map_name)
    png = os.path.join(folder, "atlas.png")
    if os.path.exists(png) and not rebuild:
        return png
    os.makedirs(folder, exist_ok=True)
    import numpy as np
    from PIL import Image

    raw = os.path.join(folder, "atlas.rgba")
    error = dump_atlas_with_game(map_name, game_root, raw)
    if error:
        raise RuntimeError(error)
    data = np.fromfile(raw, dtype=np.uint8)
    if data.size != ATLAS_SIZE * ATLAS_SIZE * 4:
        raise RuntimeError("the atlas dump is %d bytes, expected %d" % (data.size, ATLAS_SIZE * ATLAS_SIZE * 4))
    Image.fromarray(data.reshape(ATLAS_SIZE, ATLAS_SIZE, 4), "RGBA").save(png)
    os.remove(raw)
    return png


# -- the edit file ----------------------------------------------------------------------------------------------

def read_edits(path):
    edits = []
    if not os.path.exists(path):
        return edits
    with open(path, newline="") as handle:
        for row in csv.DictReader(handle):
            try:
                edits.append({
                    "x": int(row["x"]), "y": int(row["y"]), "level": int(row["level"]), "side": int(row["side"]),
                    "tile": int(row["tile"]), "word": int(row["word"], 16),
                })
            except (KeyError, ValueError, TypeError):
                continue
    return edits


def write_edits(path, edits):
    os.makedirs(os.path.dirname(os.path.abspath(path)) or ".", exist_ok=True)
    with open(path, "w", newline="") as handle:
        writer = csv.writer(handle)
        writer.writerow(["x", "y", "level", "side", "tile", "word"])
        for e in sorted(edits, key=lambda e: (e["level"], e["y"], e["x"], e["side"])):
            writer.writerow([e["x"], e["y"], e["level"], e["side"], e["tile"], "%04x" % (e["word"] & 0xFFFF)])


# -- the web app ------------------------------------------------------------------------------------------------

STATE = {"maps": {}}


def prepare(map_name):
    """Loads (once) everything the editor needs for a map and returns its entry."""
    if map_name in STATE["maps"]:
        return STATE["maps"][map_name]
    folder = STATE["data_dir"]
    gmp = os.path.join(folder, map_name + ".gmp")
    if not os.path.exists(gmp):
        raise RuntimeError("no %s" % gmp)
    print("[editor3d] loading %s" % gmp)
    rows = load_blocks(gmp)
    atlas = ensure_atlas(map_name, STATE["game_root"])
    edits_path = STATE["edits_override"] if (STATE["edits_override"] and map_name == STATE["default_map"]) \
        else os.path.join(folder, "edits3d_%s.csv" % map_name)
    entry = {
        "blocks": blocks_packet(rows),
        "atlas": atlas,
        "edits": edits_path,
        "info": {
            "map": map_name,
            "gmp": gmp,
            "edits": edits_path,
            "maps": list_maps(folder),
            "blocks": len(rows),
            "atlas": "/api/atlas.png",
            "atlasSize": ATLAS_SIZE,
            "tilePx": TILE_PX,
            "atlasCols": ATLAS_COLS,
            "sides": list(SIDES),
        },
    }
    STATE["maps"][map_name] = entry
    print("[editor3d] %s: %d blocks, edits %s" % (map_name, len(rows), edits_path))
    return entry


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):  # keep the console clean
        pass

    def _send(self, body, ctype):
        self.send_response(200)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def _file(self, name, ctype):
        path = os.path.join(HERE, name)
        if not os.path.exists(path):
            self.send_error(404)
            return
        with open(path, "rb") as handle:
            self._send(handle.read(), ctype)

    def _map(self, url):
        query = urllib.parse.parse_qs(url.query)
        return (query.get("map") or [STATE["default_map"]])[0] or STATE["default_map"]

    def do_GET(self):
        url = urllib.parse.urlparse(self.path)
        route = url.path
        try:
            if route in ("/", "/index.html"):
                self._file("index.html", "text/html; charset=utf-8")
            elif route == "/app.js":
                self._file("app.js", "text/javascript; charset=utf-8")
            elif route == "/app.css":
                self._file("app.css", "text/css; charset=utf-8")
            elif route == "/api/info":
                self._send(json.dumps(prepare(self._map(url))["info"]).encode(), "application/json")
            elif route == "/api/maps":
                self._send(json.dumps(list_maps(STATE["data_dir"])).encode(), "application/json")
            elif route == "/api/blocks":
                self._send(prepare(self._map(url))["blocks"], "application/octet-stream")
            elif route == "/api/atlas.png":
                with open(prepare(self._map(url))["atlas"], "rb") as handle:
                    self._send(handle.read(), "image/png")
            elif route == "/api/edits":
                self._send(json.dumps(read_edits(prepare(self._map(url))["edits"])).encode(), "application/json")
            else:
                self.send_error(404)
        except BrokenPipeError:
            pass
        except Exception as error:
            self.send_error(500, str(error))

    def do_POST(self):
        url = urllib.parse.urlparse(self.path)
        try:
            if url.path == "/api/edits":
                entry = prepare(self._map(url))
                length = int(self.headers.get("Content-Length") or 0)
                payload = json.loads(self.rfile.read(length) or b"{}")
                edits = payload.get("edits", [])
                write_edits(entry["edits"], edits)
                reply = json.dumps({"ok": True, "count": len(edits), "path": entry["edits"]}).encode()
                self._send(reply, "application/json")
            else:
                self.send_error(404)
        except BrokenPipeError:
            pass
        except Exception as error:
            self.send_error(500, str(error))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--map", default=None,
                        help="map name without extension (bil, ste, wil, ...; default: bil or the first found)")
    parser.add_argument("--data", default=None, help="game folder (or its data folder); default: the per-user reG2 folder")
    parser.add_argument("--edits", default=None, help="edit file (default: <data>/edits3d_<map>.csv)")
    parser.add_argument("--port", type=int, default=8771)
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--no-open", action="store_true")
    parser.add_argument("--rebuild-atlas", action="store_true", help="re-dump the tile atlas from the game")
    args = parser.parse_args(argv)

    game_root = _gamedata.game_dir(args.data)
    folder = os.path.join(game_root, "data")
    maps = list_maps(folder)
    if not maps:
        sys.exit("no .gmp files in %s (use --data)" % folder)
    map_name = args.map or ("bil" if "bil" in maps else maps[0])
    gmp = os.path.join(folder, map_name + ".gmp")
    if not os.path.exists(gmp):
        sys.exit("no %s; maps here: %s" % (gmp, ", ".join(maps)))

    STATE["data_dir"] = folder
    STATE["game_root"] = game_root
    STATE["default_map"] = map_name
    STATE["edits_override"] = args.edits
    if args.rebuild_atlas:
        ensure_atlas(map_name, game_root, rebuild=True)
    try:
        entry = prepare(map_name)
    except Exception as error:
        sys.exit("[editor3d] %s" % error)
    server = ThreadingHTTPServer((args.host, args.port), Handler)
    url = "http://%s:%d/" % (args.host, args.port)
    print("[editor3d] %s  (edits: %s)" % (url, entry["edits"]))
    if not args.no_open:
        threading.Thread(target=lambda: (time.sleep(0.4), webbrowser.open(url)), daemon=True).start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\n[editor3d] bye")


if __name__ == "__main__":
    main()
