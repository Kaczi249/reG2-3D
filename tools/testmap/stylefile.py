"""GTA2 .sty style files: reads their tiles and joins the tiles of several styles into one.

A style holds at most 992 tiles, a block word has ten bits for the number. `Joiner` collects how often every tile of
every source map is used, and when there are more different pictures than numbers, the rarest ones give way to the most
similar picture that stays. Water, animated tiles and their frames never give way.

Chunks (Source/style.cpp): TILE 256 x 256 pages of 4 x 4 tiles of palette indices; PPAL pages of 64 palettes, 256 rows of
64 BGRA words; PALX virtual -> physical palette, the first 992 are the tiles'; SPEC nine zero-terminated lists of tile
numbers (grass, water, metal, ... for steps, wheels and splashes).
"""
import struct

import numpy as np

TILES = 992
SPEC_LISTS = 9


class Style:
    def __init__(self, path):
        data = open(path, "rb").read()
        self.header, self.chunks, pos = data[:6], [], 6
        while pos + 8 <= len(data):
            size = struct.unpack_from("<I", data, pos + 4)[0]
            self.chunks.append((data[pos:pos + 4], data[pos + 8:pos + 8 + size]))
            pos += 8 + size
        chunk = dict(self.chunks)
        pages = np.frombuffer(chunk[b"TILE"], "u1").reshape(-1, 256, 256)
        self.index = pages.reshape(-1, 4, 64, 4, 64).swapaxes(2, 3).reshape(-1, 64, 64)[:TILES]
        self.palx = np.frombuffer(chunk[b"PALX"], "<u2")
        self.palettes = np.frombuffer(chunk[b"PPAL"], "<u4").reshape(-1, 256, 64).swapaxes(1, 2).reshape(-1, 256)
        self.spec = self._spec(chunk[b"SPEC"])

    @staticmethod
    def _spec(data):
        lists, now = [], []
        for n in struct.unpack("<%dH" % (len(data) // 2), data):
            if n:
                now.append(n)
            else:
                lists.append(now)
                now = []
        return (lists + [[]] * SPEC_LISTS)[:SPEC_LISTS]

    def palette(self, tile):
        return self.palettes[self.palx[tile]]

    def picture(self, tile):
        """64 x 64 BGRA; index 0 is transparent."""
        image = self.palette(tile)[self.index[tile]].copy().view("u1").reshape(64, 64, 4)
        image[..., 3] = np.where(self.index[tile] == 0, 0, 255)
        return image

    def classes(self, tile):
        return tuple(tile in numbers for numbers in self.spec)


class Joiner:
    """add_use() for every face, add_anim() for the animations, then join(); `number` maps (style, tile) to the result."""

    def __init__(self, styles, base, water):
        self.styles, self.base, self.water = styles, base, water  # styles: name -> Style; base: the one to extend
        self.uses = {}  # (style, tile) -> count
        self.anims = {}  # (style, base tile) -> (rate, repeat, frames)
        self.number, self.replaced = {}, []

    def add_use(self, style, tile, count=1):
        if 0 < tile < TILES:
            self.uses[style, tile] = self.uses.get((style, tile), 0) + count

    def add_anim(self, style, data):
        """The records of an ANIM chunk whose base tile is in use; call it after the last add_use of the style."""
        pos = 0
        while pos + 6 <= len(data):
            tile, rate, repeat, length, _ = struct.unpack_from("<H4B", data, pos)
            frames = struct.unpack_from("<%dH" % length, data, pos + 6)
            pos += 6 + 2 * length
            if (style, tile) in self.uses:
                self.anims[style, tile] = (rate, repeat, frames)

    def join(self):
        water = (self.base, self.water)
        same_water = {(s, self.water) for s in self.styles}
        for (style, tile), (_, _, frames) in list(self.anims.items()):
            if (style, tile) in same_water and style != self.base:
                del self.anims[style, tile]
                continue
            for f in frames:
                self.add_use(style, f)
        self.uses[water] = self.uses.get(water, 0) + 1

        def picture_key(style, tile):
            s = self.styles[style]
            return s.picture(tile).tobytes(), s.classes(tile)

        groups = {}  # picture -> its (style, tile)s
        for ref in sorted(self.uses, key=lambda r: (r[0] != self.base, r)):
            if ref in same_water:
                key = "water"
            else:
                key = picture_key(*ref)
                if ref in self.anims:
                    key += tuple(picture_key(ref[0], f) for f in self.anims[ref][2])
            groups.setdefault(key, []).append(ref)
        fixed = {water} | set(self.anims) | {(s, f) for (s, _), a in self.anims.items() for f in a[2]}
        refs = list(groups.values())
        self._reduce(refs, [any(r in fixed for r in g) for g in refs])
        return self._number(refs)

    def _reduce(self, groups, fixed):
        over = len(groups) - (TILES - 1)
        if over <= 0:
            return
        small, kinds = [], []
        for group in groups:
            s, t = group[0]
            image = self.styles[s].picture(t).astype("f4")
            image[..., :3] *= image[..., 3:] / 255
            small.append(image.reshape(16, 4, 16, 4, 4).mean((1, 3)).reshape(-1))
            kinds.append((self.styles[s].classes(t), bool((self.styles[s].index[t] == 0).any())))
        small = np.array(small)
        kind_no = {k: i for i, k in enumerate(sorted(set(kinds)))}
        kind = np.array([kind_no[k] for k in kinds])
        square = (small ** 2).sum(1)
        apart = np.sqrt(np.maximum(square[:, None] + square[None] - 2 * small @ small.T, 0) / small.shape[1])
        apart[kind[:, None] != kind[None]] = np.inf
        np.fill_diagonal(apart, np.inf)
        count = np.array([sum(self.uses[r] for r in g) for g in groups], "f8")
        gone = np.zeros(len(groups), bool)
        moved = {}
        for _ in range(over):
            nearest = apart.argmin(1)
            cost = apart[np.arange(len(groups)), nearest] * count
            cost[gone | np.array(fixed)] = np.inf
            out = int(cost.argmin())
            if not np.isfinite(cost[out]):
                raise ValueError("too many tiles: %d over the limit" % over)
            into = int(nearest[out])
            self.replaced.append((groups[out][0], groups[into][0], int(count[out]), float(apart[out, into])))
            count[into] += count[out]
            gone[out] = True
            apart[:, out] = np.inf
            moved[out] = into
        for out in sorted(moved):
            into = out
            while into in moved:
                into = moved[into]
            groups[into].extend(groups[out])
        for out in sorted(moved, reverse=True):
            del groups[out]

    def _number(self, groups):
        """The base style's tiles keep their numbers, the others fill the gaps."""
        taken, rest = {}, []
        for group in groups:
            s, t = group[0]
            if s == self.base:
                taken[t] = group
            else:
                rest.append(group)
        free = [n for n in range(1, TILES) if n not in taken]
        taken.update(zip(free, rest))
        for n, group in taken.items():
            for ref in group:
                self.number[ref] = n
        return self._write(taken)

    def _write(self, taken):
        base = self.styles[self.base]
        index = np.zeros((TILES, 64, 64), "u1")
        palx = base.palx.copy()
        physical, extra = {}, []
        spec = [[] for _ in range(SPEC_LISTS)]
        for n in sorted(taken):
            style = self.styles[taken[n][0][0]]
            tile = taken[n][0][1]
            index[n] = style.index[tile]
            colours = style.palette(tile).tobytes()
            if colours not in physical:
                physical[colours] = len(base.palettes) + len(extra)
                extra.append(style.palette(tile))
            palx[n] = physical[colours]
            for numbers, member in zip(spec, style.classes(tile)):
                if member:
                    numbers.append(n)
        while len(extra) % 64:
            extra.append(np.zeros(256, "<u4"))
        palettes = np.concatenate([base.palettes, np.array(extra, "<u4")])
        new = {
            b"TILE": index.reshape(-1, 4, 4, 64, 64).swapaxes(2, 3).tobytes(),
            b"PPAL": palettes.reshape(-1, 64, 256).swapaxes(1, 2).tobytes(),
            b"PALX": palx.tobytes(),
            b"SPEC": b"".join(struct.pack("<%dH" % (len(s) + 1), *s, 0) for s in spec),
        }
        out = bytearray(base.header)
        for tag, data in base.chunks:
            data = new.get(tag, data)
            out += tag + struct.pack("<I", len(data)) + data
        return bytes(out)

    def anim_chunk(self):
        out, done = bytearray(), set()
        for (style, tile), (rate, repeat, frames) in sorted(self.anims.items()):
            n = self.number[style, tile]
            if n not in done:
                done.add(n)
                out += struct.pack("<H4B", n, rate, repeat, len(frames), 0)
                out += struct.pack("<%dH" % len(frames), *[self.number.get((style, f), 0) for f in frames])
        return bytes(out)
