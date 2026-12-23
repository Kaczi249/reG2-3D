"""GTA2 .gmp level files: chunks, the DMAP column/block table and the ZONE list.

File layout (Source/map_0x370.cpp, `Map_0x370::LoadMap`): the 6-byte header `GBMP` + s16 version, then chunks of
`4-byte tag` + `u32 size` + data. The chunks the game reads are `DMAP` (the map), `ZONE`, `MOBJ`, `ANIM`, `LGHT`
and `RGEN`; anything else is skipped.

DMAP (`load_dmap`): `base[256][256]` u32 (word index of the cell's column in the column word array), a s32
column-word count, that many u32 words, a s32 block count, then 12-byte blocks. A column starts with one header
word `u8 height | u8 offset << 8` and continues with one u32 block index per level from `offset` to `height - 1`.
Blocks: five u16 face words (left, right, top, bottom, lid; `block_face` in Source/block_face.hpp: tile 0-9,
0x400 wall, 0x800 bullet wall, 0x1000 flat, 0xE000 flip/rotation), u8 arrows, u8 slope (bits 0-1 ground type, bits
2-7 slope code).

ZONE (`gmp_map_zone`): per zone `u8 type, x, y, w, h, name length` + name bytes.
"""
import struct

SIZE = 256
LEVELS = 8

TILE_MASK = 0x3FF
WALL = 0x400
BULLET_WALL = 0x800
FLAT = 0x1000
FLIP_ROT_MASK = 0xE000

# gmp_slope_type (Source/map_0x370.hpp): the low two bits of the slope byte.
AIR, ROAD, PAVEMENT, FIELD = 0, 1, 2, 3

GROUND_TYPES = {"air": AIR, "road": ROAD, "pavement": PAVEMENT, "field": FIELD}

HEADER = b"GBMP"
VERSION = 500

AIR_BLOCK = (0, 0, 0, 0, 0, 0, 0)


def pack_block(left=0, right=0, top=0, bottom=0, lid=0, arrows=0, slope=0):
    """One 12-byte gmp_block_info."""
    return struct.pack("<5HBB", left, right, top, bottom, lid, arrows, slope)


def unpack_block(data, at=0):
    """-> (left, right, top, bottom, lid, arrows, slope)"""
    return struct.unpack_from("<5HBB", data, at)


def tile_of(word):
    return word & TILE_MASK


def slope_code(block):
    return block[6] >> 2


def ground_type(block):
    return block[6] & 3


class MapFile:
    """A level as cells of columns plus the list of zones; unknown chunks are kept as raw `extra`."""

    def __init__(self):
        self.columns = {}  # (x, y) -> (offset, [block tuple, ...]); absent = no blocks
        self.zones = []  # (type, x, y, w, h, name)
        self.extra = []  # [(tag bytes, data bytes)] written after DMAP/ZONE

    # -- reading -------------------------------------------------------------------------------------------

    @classmethod
    def read(cls, path):
        data = open(path, "rb").read()
        if data[:4] != HEADER:
            raise ValueError("%s: not a GMP file (%r)" % (path, data[:4]))
        mapfile = cls()
        pos = 6
        while pos + 8 <= len(data):
            tag = data[pos:pos + 4]
            size = struct.unpack_from("<I", data, pos + 4)[0]
            body = data[pos + 8:pos + 8 + size]
            pos += 8 + size
            if tag == b"DMAP":
                mapfile._read_dmap(body)
            elif tag == b"ZONE":
                mapfile._read_zones(body)
            else:
                mapfile.extra.append((tag, body))
        return mapfile

    def _read_dmap(self, body):
        base = struct.unpack_from("<%dI" % (SIZE * SIZE), body, 0)
        words_at = SIZE * SIZE * 4
        column_words = struct.unpack_from("<i", body, words_at)[0]
        words = struct.unpack_from("<%dI" % column_words, body, words_at + 4)
        at = words_at + 4 + column_words * 4
        num_blocks = struct.unpack_from("<i", body, at)[0]
        blocks = body[at + 4:at + 4 + num_blocks * 12]
        for y in range(SIZE):
            for x in range(SIZE):
                idx = base[y * SIZE + x]
                header = words[idx]
                height = header & 0xFF
                offset = (header >> 8) & 0xFF
                if height <= offset:
                    continue
                cell = [unpack_block(blocks, words[idx + 1 + k] * 12) for k in range(height - offset)]
                self.columns[(x, y)] = (offset, cell)

    def _read_zones(self, body):
        pos = 0
        while pos + 6 <= len(body):
            typ, x, y, w, h, name_len = struct.unpack_from("<6B", body, pos)
            name = body[pos + 6:pos + 6 + name_len].decode("latin1")
            self.zones.append((typ, x, y, w, h, name))
            pos += 6 + name_len

    # -- editing -------------------------------------------------------------------------------------------

    def set_column(self, x, y, offset, blocks):
        """Replaces the cell's column: `blocks[0]` sits at level `offset`; None removes the cell."""
        if not blocks:
            self.columns.pop((x, y), None)
            return
        self.columns[(x, y)] = (offset, [tuple(b) for b in blocks])

    def get_column(self, x, y):
        return self.columns.get((x, y))

    def set_block(self, x, y, z, block):
        """Sets one level of the cell, extending the column down to it with air blocks if needed."""
        if (x, y) not in self.columns:
            offset, cell = z, []
        else:
            offset, cell = self.columns[(x, y)]
            cell = list(cell)
        if z < offset:
            cell = [AIR_BLOCK] * (offset - z) + cell
            offset = z
        while offset + len(cell) <= z:
            cell.append(AIR_BLOCK)
        cell[z - offset] = tuple(block)
        self.columns[(x, y)] = (offset, cell)

    def add_zone(self, typ, x, y, w, h, name):
        self.zones.append((typ, x, y, w, h, name))

    def add_extra(self, tag, data):
        self.extra.append((tag, data))

    # -- writing -------------------------------------------------------------------------------------------

    def write(self, path):
        blocks = [b"\x00" * 12]  # block 0 unused: a zeroed slot keeps every index inside the table
        block_index = {blocks[0]: 0}

        def block_id(block):
            data = pack_block(*block)
            if data not in block_index:
                block_index[data] = len(blocks)
                blocks.append(data)
            return block_index[data]

        words = []
        column_index = {}

        def column_id(offset, cell):
            key = (offset, tuple(cell))
            if key in column_index:
                return column_index[key]
            idx = len(words)
            column_index[key] = idx
            words.append((len(cell) + offset) | (offset << 8))
            words.extend(block_id(b) for b in cell)
            return idx

        empty_id = column_id(0, ())
        base = [empty_id] * (SIZE * SIZE)
        for (x, y), (offset, cell) in self.columns.items():
            if not 0 <= x < SIZE or not 0 <= y < SIZE:
                raise ValueError("cell outside the map: %r" % ((x, y),))
            if offset < 0 or offset + len(cell) > LEVELS:
                raise ValueError("column %r out of the 8 levels: offset %d, %d blocks" % ((x, y), offset, len(cell)))
            base[y * SIZE + x] = column_id(offset, cell)

        if len(words) + 1024 > 0x20000:
            raise ValueError("map has too many column words: %d (Source/map_0x370.cpp limit)" % len(words))
        if len(blocks) + 200 > 0x20000:
            raise ValueError("map has too many blocks: %d" % (len(blocks) - 1))

        dmap = bytearray()
        dmap += struct.pack("<%dI" % (SIZE * SIZE), *base)
        dmap += struct.pack("<i", len(words))
        dmap += struct.pack("<%dI" % len(words), *words)
        dmap += struct.pack("<i", len(blocks))
        for b in blocks:
            dmap += b

        zone = bytearray()
        for typ, x, y, w, h, name in self.zones:
            raw = name.encode("latin1")
            zone += struct.pack("<6B", typ, x, y, w, h, len(raw)) + raw

        out = bytearray(HEADER + struct.pack("<h", VERSION))
        for tag, data in [(b"DMAP", bytes(dmap)), (b"ZONE", bytes(zone))] + list(self.extra):
            out += tag + struct.pack("<I", len(data)) + data
        open(path, "wb").write(bytes(out))
        print("wrote %s: %d bytes, %d blocks, %d column words, %d zones"
              % (path, len(out), len(blocks) - 1, len(words), len(self.zones)))
