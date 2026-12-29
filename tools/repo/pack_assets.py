#!/usr/bin/env python3
"""Packs a folder of staged assets into the one file the game reads: assets.pak (port/3D/asset_pack.hpp has the layout).

    python3 tools/repo/pack_assets.py <staged assets folder> <assets.pak>      every build (cmake3d.cmake's reg2_assets)
    python3 tools/repo/pack_assets.py --check <assets.pak>                     what the game checks at start-up
    python3 tools/repo/pack_assets.py --list <assets.pak>
    python3 tools/repo/pack_assets.py --unpack <assets.pak> <folder>

The same files give the same pack, byte for byte, and a pack that would not change is left alone.
"""
import os
import struct
import sys
import zlib

MAGIC = b"RG2PAK1\0"
HEAD = struct.Struct("<8sIIIIQ")
ROW = struct.Struct("<QQIH")
ALIGN = 16


def pack(folder, target):
    names = []
    for base, dirs, files in os.walk(folder):
        dirs.sort()
        for name in files:
            full = os.path.join(base, name)
            names.append((os.path.relpath(full, folder).replace(os.sep, "/"), full))
    names.sort()
    if not names:
        raise SystemExit("pack_assets: no files under %s" % folder)
    blobs = [open(full, "rb").read() for _, full in names]
    table_bytes = sum(ROW.size + len(name.encode()) for name, _ in names)
    at = HEAD.size + table_bytes
    rows, body = [], []
    for (name, _), blob in zip(names, blobs):
        pad = -at % ALIGN
        body.append(b"\0" * pad)
        at += pad
        raw = name.encode()
        rows.append(ROW.pack(at, len(blob), zlib.crc32(blob), len(raw)) + raw)
        body.append(blob)
        at += len(blob)
    table = b"".join(rows)
    data = HEAD.pack(MAGIC, len(names), len(table), zlib.crc32(table), 0, at) + table + b"".join(body)
    if os.path.isfile(target) and os.path.getsize(target) == len(data) and open(target, "rb").read() == data:
        print("pack_assets: %s is up to date (%d files, %.1f MB)" % (target, len(names), len(data) / 1048576))
        return
    os.makedirs(os.path.dirname(os.path.abspath(target)), exist_ok=True)
    with open(target + ".new", "wb") as out:
        out.write(data)
    os.replace(target + ".new", target)
    print("pack_assets: %s written (%d files, %.1f MB)" % (target, len(names), len(data) / 1048576))


def read(path):
    """-> the pack's bytes, [(name, place, size, crc)]; raises ValueError for a pack the game would refuse."""
    data = open(path, "rb").read()
    if len(data) < HEAD.size:
        raise ValueError("too short to be a pack")
    magic, count, table_bytes, table_crc, _, total = HEAD.unpack_from(data)
    if magic != MAGIC:
        raise ValueError("not an asset pack")
    if total != len(data):
        raise ValueError("%d bytes, %d written in it" % (len(data), total))
    table = data[HEAD.size:HEAD.size + table_bytes]
    if len(table) != table_bytes or zlib.crc32(table) != table_crc:
        raise ValueError("the table of files fails its checksum")
    rows, at = [], 0
    for _ in range(count):
        place, size, crc, n = ROW.unpack_from(table, at)
        rows.append((table[at + ROW.size:at + ROW.size + n].decode(), place, size, crc))
        at += ROW.size + n
        if place + size > len(data):
            raise ValueError("the table of files points outside the pack")
    return data, rows


def check(path):
    data, rows = read(path)
    bad = [name for name, place, size, crc in rows if zlib.crc32(data[place:place + size]) != crc]
    for name in bad:
        print("damaged: %s" % name)
    print("%s: %d files, %.1f MB, %d damaged" % (path, len(rows), len(data) / 1048576, len(bad)))
    return not bad


def unpack(path, folder):
    data, rows = read(path)
    for name, place, size, crc in rows:
        target = os.path.join(folder, *name.split("/"))
        if os.path.commonpath([os.path.abspath(folder), os.path.abspath(target)]) != os.path.abspath(folder):
            raise SystemExit("pack_assets: %s leaves the folder" % name)
        os.makedirs(os.path.dirname(target), exist_ok=True)
        with open(target, "wb") as out:
            out.write(data[place:place + size])
    print("%d files written to %s" % (len(rows), folder))


def main(argv):
    try:
        if len(argv) == 3 and argv[1] == "--check":
            return 0 if check(argv[2]) else 1
        if len(argv) == 3 and argv[1] == "--list":
            for name, place, size, crc in read(argv[2])[1]:
                print("%10d  %08x  %s" % (size, crc, name))
            return 0
        if len(argv) == 4 and argv[1] == "--unpack":
            unpack(argv[2], argv[3])
            return 0
    except ValueError as error:
        print("%s: %s" % (argv[2], error))
        return 1
    if len(argv) != 3 or argv[1].startswith("-"):
        print(__doc__)
        return 2
    pack(argv[1], argv[2])
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
