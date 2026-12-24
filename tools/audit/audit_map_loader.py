#!/usr/bin/env python3
"""The base map loader against the original decompiled GTA2 (CriminalRETeam/gta2_re).

The fork's rule (`docs-3d/UPSTREAM-3D.md`) is that `Source/` stays the decompiled game apart from a short list of
marked hooks; the loader — the code that turns a `.gmp` and a `.sty` into memory (`Map_0x370::LoadMap` /
`load_dmap` / `load_chunk`, `File::Global_*`, `gtx_0x106C::LoadSty` / `load_sprite_index` / `load_delx`, the block
lookup `GetBlockOrNull`) — has to be the original's, because every map the game can load (the districts, the
multiplayer maps, a community map) is read by it. The 3D view's own additions are separate: the fill CSV in
`port/3D/world3d_bake.cpp`, the bake, the editor's own reader `tools/editor3d/gmpfile.py`.

This tool compares our tree with the `gta2re` git ref (the original repository, remote `gta2re`):

  * every function with a `MATCH_FUNC(address)` is paired with the original's function of the same address and the
    two bodies are flattened to tokens — identifiers become `X`, numbers `N`, C keywords stay — so renames and
    renamed constants do not count and only the code's shape is compared;
  * `gGmpSlopes` (the slope table the whole game reads heights from) is compared number by number;
  * the data structs of the map format are compared member type by member type.

A function whose shape differs must be one of the known port changes in KNOWN (each with the reason); anything else
fails `--check`, so an edit that alters the loader's behaviour without being noticed is caught.

    python3 tools/audit/audit_map_loader.py              # the table
    python3 tools/audit/audit_map_loader.py --check      # exit 1 on an unexplained difference
    python3 tools/audit/audit_map_loader.py --diff FILE  # the original vs our body of every differing function
"""
import argparse
import csv
import difflib
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
FORK = os.path.dirname(os.path.dirname(HERE))

# The loader chain: the .gmp chunks, the file primitives under them, the .sty chunks and its sprite table, the
# palette/texture upload the style ends with, the level-boot order that calls them, and the tile/block draw that
# reads the loaded blocks (its hooks are listed so a change to what a loaded block draws is seen too).
FILES = ["Source/map_0x370.cpp", "Source/file.cpp", "Source/gtx_0x106C.cpp", "Source/TextureCache.cpp",
         "Source/Game.cpp", "Source/MapRenderer.cpp"]

# Functions whose code shape differs from gta2_re on purpose. `upstream` = the reG2 port's own change (needed to
# compile the decompiled code on a 64-bit host, or for its network game), `fork` = this fork's hook; none of them
# touches the file format: the loader reads the same bytes into the same values.
KNOWN = {
    "Source/map_0x370.cpp": {
        "0x4DF0F0": "port: the zone round-robin counter is a registered global, so the network game rolls it back",
        "0x4E1E00": "port: IsTileBlockedForSprite's block pointers are LOCAL_STATIC (registered globals)",
        "0x4E5E90": "fork (merged upstream): null block check in HasGreenArrowForPathDirection (a train off its rails)",
        "0x4E5FC0": "fork (merged upstream): null block check in GetArrowDirectionFromBlock",
        "0x4E65A0": "fork (merged upstream): null block check in SnapZToRailway",
        "0x4E90E0": "port: build_zone_list sizes the pointer array for the host's pointers (64-bit)",
        "0x4E92B0": "port: load_dmap's column array is typed gmp_column_word (u32 on 64-bit, the file's own 4 bytes)",
    },
    "Source/gtx_0x106C.cpp": {
        "0x5AA760": "fork: GetFontWidth asks the rebuilt .ttf glyph (port/src/glyphs.cpp) before the pixel width",
        "0x5AAB30": "port: load_delx expands the file's 8-byte delta entries into the host's pointer-sized ones",
        "0x5AABF0": "port: SetDeltaDataPtrs widens the stored offsets into pointers for the host",
        "0x5AAC70": "port: the delta container is sized for the host's pointers",
        "0x5AAF80": "port: load_sprite_index reads the file's 4-byte offsets into wider entries, then widens them",
        "0x5AB750": "fork: LoadSty notes the style's file for the rebuilt font faces (PortGlyphs::NoteStyleFile)",
        "0x5AB8A0": "port: the destructor frees the widened sprite/delta tables",
        "0x5ABA00": "port: sprite_delta::Delta decodes the widened entries (pointer size differs from the file's)",
        "0x5ABA40": "port: sprite_delta::Delta (width) decodes the widened entries",
    },
    "Source/TextureCache.cpp": {
        "0x5B8F00": "fork: LoadTextures marks the style font glyphs (PortMarkFontGlyph, high-resolution text)",
        "0x5B8F70": "fork: LoadRemappedTextures marks the font remap set's glyphs, and the counters are port globals",
        "0x5B9220": "fork: RegisterDigits notes the digit strip for the font rasteriser (PortGlyphs::NoteDigitStrip)",
        "0x5B9350": "port+fork: the port's arrow palettes (kPortArrowPalette) are built here with the style's",
        "0x5B94F0": "port: GetSpriteTexture answers the port's arrow palette as well",
        "0x5B95F0": "fork: GetDigitTexture marks the digit cell (PortGlyphs::MarkDigitTexture)",
    },
    "Source/Game.cpp": {
        "0x4B8C40": "fork: LoadGameFiles preloads the effect frames and skips a save that fails PortSaves::IsValid "
                    "(the order of the loads: texts, style, map, objects, textures, script, save is the original's)",
        "0x46DD70": "port: the test-ped spawn group is the port's debug hook",
        "0x4B8EB0": "fork: BootGame's port hooks",
        "0x4B92D0": "fork: Game::Draw draws the 3D frame after the world (PortFrame3D::PresentTpp) and profiles",
        "0x4B9410": "fork: UpdateGame's port hooks",
        "0x4B9790": "port: ShakeCamerasAtPos for the port's camera",
        "0x4B9890": "port: IsSpriteInAnyPlayerView for the port's views",
        "0x4B9DE0": "port: the Game constructor's port hooks",
        "0x4BAE30": "port: the Game destructor's port hooks",
    },
    "Source/MapRenderer.cpp": {
        "0x4EA390": "fork: DrawLeftSide flags a water tile by the tile number (kGbhFlagWater, top-down water) and the "
                    "port copies the corners' world positions (PortCopyCornerWorld) for the bake's capture",
        "0x4EAF40": "port: PortCopyCornerWorld — the world position of each projected corner, for the capture",
        "0x4EBA60": "port: PortCopyCornerWorld",
        "0x4ED290": "port: PortCopyCornerWorld",
        "0x4EE130": "port: draw_lid's kDiagonalLidFlags is a registered static array",
        "0x4F6A20": "fork: Draw skips the 2D tiles while the 3D view draws the frame (SkipsWorld2D, never during the "
                    "bake's capture) and draws the port's effect layers",
    },
    "Source/file.cpp": {},
}

# The data structs of the file format (Source/map_0x370.hpp): the loader's interpretation of a .gmp is these.
STRUCTS = ["gmp_block_info", "gmp_col_info", "gmp_dmap_info", "gmp_compressed_map_32", "gmp_map_object",
           "gmp_map_light", "gmp_map_zone", "gmp_zone_list"]

KEYWORDS = set("""if else for while do return switch case break continue goto const static inline void int bool float
true false u8 u16 u32 s8 s16 s32 size_t NULL sizeof new delete struct class public private default char short long
unsigned signed extern volatile""".split())


def git(*args):
    r = subprocess.run(["git", "-C", FORK] + list(args), capture_output=True)
    if r.returncode != 0:
        raise SystemExit("git %s: %s" % (" ".join(args), r.stderr.decode("utf-8", "replace").strip()))
    return r.stdout.decode("utf-8", "replace")


def blob(ref, path):
    try:
        return git("show", "%s:%s" % (ref, path))
    except SystemExit:
        return None


def strip(src):
    src = re.sub(r"//[^\n]*", "", src)
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    return src


def functions(src):
    """MATCH_FUNC(address) -> the body of the function that follows it (name from the signature)."""
    out = {}
    for m in re.finditer(r"MATCH_FUNC\((0x[0-9A-Fa-f]+)\)", src):
        addr = m.group(1).lower()
        j = src.find("\n{", m.end())
        if j < 0:
            continue
        depth = 0
        k = j + 1
        while k < len(src):
            c = src[k]
            if c == "{":
                depth += 1
            elif c == "}":
                depth -= 1
                if depth == 0:
                    break
            k += 1
        sig = re.sub(r"\s+", " ", src[m.end():j]).strip()
        out[addr] = (sig[:110], src[j:k + 1])
    return out


def shape(body):
    """Tokens with every identifier X and every number N: renames do not count, code shape does."""
    out = []
    for t in re.findall(r"[A-Za-z_]\w*|\d+(?:\.\d+)?f?|[^\s\w]", strip(body)):
        if t[0].isalpha() or t[0] == "_":
            out.append(t if t in KEYWORDS else "X")
        elif t[0].isdigit():
            out.append("N")
        else:
            out.append(t)
    return out


def struct_members(src, name):
    """The data members of a struct as (type, array suffix) in order, function bodies dropped."""
    m = re.search(r"(?:struct|class)\s+%s\b[^{]*\{" % re.escape(name), src)
    if not m:
        return None
    depth = 0
    k = m.end() - 1
    start = k + 1
    while k < len(src):
        if src[k] == "{":
            depth += 1
        elif src[k] == "}":
            depth -= 1
            if depth == 0:
                break
        k += 1
    body = src[start:k]
    # member level only: drop any braced block (a constructor or a method's body)
    flat = []
    depth = 0
    for c in body:
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
        elif depth == 0:
            flat.append(c)
    text = "".join(flat)
    out = []
    for line in re.split(r"[;\n]", text):
        line = re.sub(r"//.*", "", line).strip()
        if not line or "(" in line or line.startswith("#"):
            continue
        mm = re.match(r"([A-Za-z_][\w:<>* ]*?)\s+([A-Za-z_]\w*)\s*((?:\[[^\]]*\])*)$", line)
        if not mm:
            continue
        out.append((re.sub(r"\s+", " ", mm.group(1).strip()), re.sub(r"\s+", "", mm.group(3))))
    return out


def slope_table(src):
    """The numeric initialiser of gGmpSlopes (the game's slope table) as a flat list of values."""
    m = re.search(r"DEFINE_GLOBAL_ARRAY_INIT\(gmp_map_slope,\s*gGmpSlopes\w*,\s*\d+,\s*0x[0-9A-Fa-f]+,(.*?)\);",
                  src,
                  flags=re.S)
    if not m:
        return None
    body = m.group(1)
    values = []
    for entry in re.finditer(r"gmp_map_slope\(([^)]*)\)", body):
        parts = [p.strip() for p in entry.group(1).split(",")]
        values.append(tuple(parts[:3]))  # direction, gradient size, gradient level
    return values


def report(ref, show_diff=None):
    bad = []
    print("base map loader vs %s  (functions paired by MATCH_FUNC address, code shape only)\n" % ref)
    print("%-28s %8s %8s %8s %8s" % ("file", "functions", "identical", "hooked", "UNEXPLAINED"))
    for path in FILES:
        orig = blob(ref, path)
        if orig is None:
            print("%-28s  (not in %s)" % (path, ref))
            continue
        ours = open(os.path.join(FORK, path), encoding="utf-8", errors="replace").read()
        a, b = functions(orig), functions(ours)
        common = sorted(set(a) & set(b))
        changed = [x for x in common if shape(a[x][1]) != shape(b[x][1])]
        known = {k.lower(): v for k, v in KNOWN.get(path, {}).items()}
        unexplained = [x for x in changed if x not in known]
        print("%-28s %8d %8d %8d %8d" % (path, len(common), len(common) - len(changed),
                                         len(changed) - len(unexplained), len(unexplained)))
        if len(a) != len(b):
            lost = sorted(set(a) - set(b))
            new = sorted(set(b) - set(a))
            if lost:
                print("    missing from ours: %s" % ", ".join("%s %s" % (x, a[x][0][:50]) for x in lost))
                bad.append((path, "a function of the original is missing"))
        for x in unexplained:
            bad.append((path, "%s %s" % (x, a[x][0][:70])))
        if show_diff == path:
            for x in changed:
                print("\n==== %s %s  (%s)" % (path, x, known.get(x, "NOT A KNOWN HOOK")))
                for line in difflib.unified_diff(a[x][1].splitlines(), b[x][1].splitlines(), "gta2_re", "ours",
                                                 lineterm="", n=1):
                    print(line)

    # the slope table (map_0x370.cpp) and the file-format structs (map_0x370.hpp)
    orig_c = blob(ref, "Source/map_0x370.cpp")
    ours_c = open(os.path.join(FORK, "Source/map_0x370.cpp"), encoding="utf-8", errors="replace").read()
    orig_h = blob(ref, "Source/map_0x370.hpp")
    ours_h = open(os.path.join(FORK, "Source/map_0x370.hpp"), encoding="utf-8", errors="replace").read()
    ta, tb = slope_table(orig_c), slope_table(ours_c)
    if ta is not None and tb is not None:
        same = ta == tb
        print("\ngGmpSlopes  %d entries, identical: %s" % (len(ta), same))
        if not same:
            bad.append(("Source/map_0x370.cpp", "the gGmpSlopes table differs from the original"))
    else:
        print("\ngGmpSlopes  (table not found)")
        bad.append(("Source/map_0x370.cpp", "the gGmpSlopes table was not found"))
    # The one type the port changed on purpose: the column array's own 4-byte words are a pointer in the original
    # (32-bit host) and a gmp_column_word (u32) on a 64-bit one — the same bytes, the same indexing.
    alias = {"gmp_column_word*": "u16**"}
    print("%-20s %-30s %s" % ("struct", "gta2_re", "ours"))
    for name in STRUCTS:
        ma = struct_members(orig_h, name) if orig_h else None
        mb = struct_members(ours_h, name)
        mb_n = [(alias.get(t, t), a) for t, a in mb] if mb is not None else None
        ok = ma == mb_n
        sa = ", ".join("%s%s" % t for t in ma) if ma else "?"
        sb = ", ".join("%s%s" % t for t in mb) if mb else "?"
        note = "ok" if ok else "DIFFERS"
        if ok and mb != mb_n:
            note = "ok (gmp_column_word* = u16**)"
        print("%-20s %-30s %s  %s" % (name, sa, sb, note))
        if not ok:
            bad.append(("Source/map_0x370.hpp", "struct %s differs from the original" % name))

    print("\n%d unexplained difference(s)" % len(bad))
    for path, what in bad:
        print("  %s: %s" % (path, what))
    return bad


def crosscheck(gmp_path, dump_path):
    """The editor's own reader (tools/editor3d/gmpfile.py, what autofill.py computes fills from) against the state
    the game's loader left in memory (REG2_3D_BLOCKDUMP, written by the bake through Map_0x370::GetBlockOrNull).

    A block the game has and the file does not (or one whose words differ) is one the script changed at run time:
    bil's script closes its gates with CHANGE_BLOCK / ADD_NEW_BLOCK (a word like 0x3FF or 0x1FFF on a face that was
    0), which happens before the bake dumps. A block the reader has and the game has not is a reader bug — the
    game's loader is the truth."""
    sys.path.insert(0, os.path.join(FORK, "tools", "editor3d"))
    from gmpfile import MapFile

    mapfile = MapFile.read(gmp_path)
    mine = {}
    for (x, y), (offset, cell) in mapfile.columns.items():
        for k, (left, right, top, bottom, lid, arrows, slope) in enumerate(cell):
            if lid | left | right | top | bottom | arrows | slope:
                mine[(x, y, offset + k)] = (lid, left, right, top, bottom, arrows, slope)
    game = {}
    with open(dump_path, newline="") as handle:
        for row in csv.DictReader(handle):
            key = (int(row["x"]), int(row["y"]), int(row["level"]))
            game[key] = tuple(int(row[n], 16) for n in ("lid", "left", "right", "top", "bottom", "arrows", "slope"))
    only_mine = sorted(set(mine) - set(game))
    only_game = sorted(set(game) - set(mine))
    mutated = [k for k in set(mine) & set(game) if mine[k] != game[k]]
    print("\nreader vs game's loader (block dump)")
    print("  %-44s %6d blocks" % (os.path.basename(gmp_path), len(mine)))
    print("  %-44s %6d blocks" % (os.path.basename(dump_path) + " (runtime)", len(game)))
    print("  identical:                 %6d" % (len(set(mine) & set(game)) - len(mutated)))
    print("  changed at run time:       %6d  (the script's CHANGE_BLOCK / doors)" % len(mutated))
    print("  added at run time:         %6d  (the script's ADD_NEW_BLOCK)" % len(only_game))
    print("  in the file, not in game:  %6d%s" % (len(only_mine),
                                                   "" if not only_mine else "  <-- A READER BUG: " + str(only_mine[:5])))
    return only_mine


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--ref", default="gta2re/master", help="the original tree's git ref (default gta2re/master)")
    parser.add_argument("--check", action="store_true", help="exit 1 when a difference is not a known port hook")
    parser.add_argument("--diff", default=None, help="print the body diff of the differing functions of this file")
    parser.add_argument("--gmp", default=None, help="map file for the --blockdump cross-check (gmpfile.py vs the game)")
    parser.add_argument("--blockdump", default=None, help="REG2_3D_BLOCKDUMP csv written by a hidden run of the game")
    args = parser.parse_args(argv)
    bad = report(args.ref, args.diff)
    if args.gmp and args.blockdump:
        only_mine = crosscheck(args.gmp, args.blockdump)
        if only_mine:
            bad.append((args.gmp, "%d blocks in the file are unknown to the game's loader" % len(only_mine)))
    if args.check and bad:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
