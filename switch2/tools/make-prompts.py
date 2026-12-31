#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Makes the Switch button symbols for the game from your own copy of it:
    make-prompts.py GAME_FOLDER OUT_FOLDER [layout]
GAME_FOLDER holds arc/*.psarc and stays as it is. Copy the .overlay files and the folder
swapped, for A and B swapped, from OUT_FOLDER to sdmc:/switch/grrport/prompts/. They hold parts of the game: do not share them.

As src/core/prompt_packs/prompt_packs.cpp: an archive's table of contents, changed, and the replaced
files, which gr2_app0.c shows after the archive's end."""
import json, pathlib, re, struct, sys, zlib

HEADER, ENTRY = 32, 30


class Archive:
    def __init__(self, path):
        self.file = open(path, 'rb')
        self.size = path.stat().st_size
        head = self.file.read(HEADER)
        magic, _, packing, length, entry_size, self.count, self.block, flags = struct.unpack('>4sI4s5I', head)
        assert magic == b'PSAR' and packing == b'zlib' and entry_size == ENTRY and not flags & 4, path
        self.file.seek(0)
        self.toc = bytearray(self.file.read(length))
        self.width = next(w for w in range(1, 9) if 1 << 8 * w >= self.block)
        self.table = HEADER + self.count * ENTRY
        self.original = bytes(self.toc)
        names = self.read(0).decode().split('\n')
        self.index = {n.strip('\r').lstrip('/').lower(): i + 1 for i, n in enumerate(names[:self.count - 1])}
        self.packed = any(slot not in (0, size) for i in range(self.count) for slot, size in self.slots(i))
        self.data = bytearray()

    def entry(self, i):
        e = self.original[HEADER + i * ENTRY:][:ENTRY]
        return tuple(int.from_bytes(e[a:b], 'big') for a, b in ((16, 20), (20, 25), (25, 30)))

    def blocks(self, length):
        return (length + self.block - 1) // self.block

    def slots(self, i):
        first, length, _ = self.entry(i)
        for b in range(self.blocks(length)):
            at = self.table + (first + b) * self.width
            yield int.from_bytes(self.original[at:at + self.width], 'big'), min(self.block, length - b * self.block)

    def read(self, i):
        self.file.seek(self.entry(i)[2])
        out = b''
        for slot, size in self.slots(i):
            piece = self.file.read(slot or self.block)
            out += piece if len(piece) == size else zlib.decompress(piece)
        assert len(out) == self.entry(i)[1]
        return out

    def replace(self, i, new):
        first, length, _ = self.entry(i)
        assert self.blocks(length) == self.blocks(len(new))
        at = HEADER + i * ENTRY
        self.toc[at + 20:at + 25] = len(new).to_bytes(5, 'big')
        self.toc[at + 25:at + 30] = (self.size + len(self.data)).to_bytes(5, 'big')
        for b in range(self.blocks(len(new))):
            piece = new[b * self.block:][:self.block]
            small = zlib.compress(piece) if self.packed else piece
            slot = len(small) if len(small) < len(piece) else 0 if len(piece) == self.block else len(piece)
            self.data += small if len(small) < len(piece) else piece
            at = self.table + (first + b) * self.width
            self.toc[at:at + self.width] = slot.to_bytes(self.width, 'big')


def apply(old, delta):
    magic, old_size, new_size, count = struct.unpack_from('<4s3I', delta)
    assert magic == b'GPD1' and old_size == len(old)
    at, new = 16, bytearray()
    for _ in range(count):
        kind = delta[at]
        if kind == 0:
            offset, length = struct.unpack_from('<2I', delta, at + 1)
            assert offset + length <= len(old)
            new += old[offset:offset + length]
            at += 9
        else:
            assert kind == 1
            length, = struct.unpack_from('<I', delta, at + 1)
            new += delta[at + 5:at + 5 + length]
            at += 5 + length
    assert at == len(delta) and len(new) == new_size
    return bytes(new)


def swap_glyphs(font, one, other):
    """The font with the glyphs of two characters exchanged."""
    font = bytearray(font)
    tables = {}
    for i in range(struct.unpack_from('>H', font, 4)[0]):
        tag, _, at, length = struct.unpack_from('>4s3I', font, 12 + 16 * i)
        tables[tag] = (12 + 16 * i, at, length)
    cmap = tables[b'cmap'][1]
    glyphs = None
    for i in range(struct.unpack_from('>H', font, cmap + 2)[0]):
        sub = cmap + struct.unpack_from('>2HI', font, cmap + 4 + 8 * i)[2]
        if struct.unpack_from('>H', font, sub)[0] != 4:
            continue
        half = struct.unpack_from('>H', font, sub + 6)[0] // 2
        def glyph(c):
            for k in range(half):
                end, = struct.unpack_from('>H', font, sub + 14 + 2 * k)
                start, = struct.unpack_from('>H', font, sub + 16 + 2 * (half + k))
                if start <= c <= end:
                    delta, = struct.unpack_from('>H', font, sub + 16 + 2 * (2 * half + k))
                    slot = sub + 16 + 2 * (3 * half + k)
                    offset, = struct.unpack_from('>H', font, slot)
                    if not offset:
                        return (c + delta) & 0xffff
                    return (struct.unpack_from('>H', font, slot + offset + 2 * (c - start))[0] + delta) & 0xffff
        glyphs = sorted((glyph(ord(one)), glyph(ord(other))))
        break
    assert glyphs, 'the font has no table of characters that this reads'
    a, b = glyphs
    long, = struct.unpack_from('>h', font, tables[b'head'][1] + 50)
    count, = struct.unpack_from('>H', font, tables[b'maxp'][1] + 4)
    loca, glyf = tables[b'loca'][1], tables[b'glyf'][1]
    form = f'>{count + 1}{"I" if long else "H"}'
    unit = 1 if long else 2
    offsets = [x * unit for x in struct.unpack_from(form, font, loca)]
    piece = lambda i: bytes(font[glyf + offsets[i]:glyf + offsets[i + 1]])
    first, last = offsets[a], offsets[b + 1]
    between = bytes(font[glyf + offsets[a + 1]:glyf + offsets[b]])
    grown = len(piece(b)) - len(piece(a))
    font[glyf + first:glyf + last] = piece(b) + between + piece(a)
    for i in range(a + 1, b + 1):
        offsets[i] += grown
    struct.pack_into(form, font, loca, *(x // unit for x in offsets))
    metrics, wide = tables[b'hmtx'][1], struct.unpack_from('>H', font, tables[b'hhea'][1] + 34)[0]
    assert b < wide
    m = [bytes(font[metrics + 4 * i:metrics + 4 * i + 4]) for i in (a, b)]
    font[metrics + 4 * a:metrics + 4 * a + 4], font[metrics + 4 * b:metrics + 4 * b + 4] = m[1], m[0]
    for tag in (b'loca', b'glyf', b'hmtx'):
        record, at, length = tables[tag]
        data = bytes(font[at:at + length]) + bytes(-length % 4)
        struct.pack_into('>I', font, record + 4, sum(struct.unpack(f'>{len(data) // 4}I', data)) & 0xffffffff)
    return bytes(font)


def swap_pictures(file):
    """The file with its two pictures, of the same kind and size, exchanged."""
    a, b = (m.start() for m in re.finditer(b'GNF ', file))
    size = lambda at: 8 + struct.unpack_from('<I', file, at + 4)[0]
    length = struct.unpack_from('<I', file, a + 12)[0]
    assert file[a:a + size(a)] == file[b:b + size(b)] and a + length == b and b + length <= len(file)
    return file[:a] + file[b:b + length] + file[a:b] + file[b + length:]


# Where the switch layout shows A, the character e of its font, and B, h: the font, and the two
# pictures of the prompts to press them quickly.
SWAPPED = {'font/gravity_gaiji.ttf': lambda f: swap_glyphs(f, 'e', 'h'), 'gcd/ctrl/frick.gcd': swap_pictures}


def main():
    game, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    layout = sys.argv[3] if len(sys.argv) > 3 else 'switch'
    make(game, out, layout, {})
    if layout == 'switch':
        make(game, out / 'swapped', layout, SWAPPED)


def make(game, out, layout, changes):
    pack_dir = pathlib.Path(__file__).resolve().parents[2] / 'src/resources/prompt_mods/GRR' / layout
    pack = json.loads((pack_dir / 'pack.json').read_text())
    assert not pack.get('code') and not any(m.get('sources') for m in pack['members']), 'not supported here'
    archives = {}
    for member in pack['members']:
        name = member['archive']
        archive = archives.setdefault(name, None) or Archive(game / 'arc' / name)
        archives[name] = archive
        i = archive.index[member['path'].lstrip('/').lower()]
        old = archive.read(i)
        assert (len(old), zlib.crc32(old)) == (member['orig_size'], int(member['orig_crc32'], 16)), \
            f"{member['path']} is not the version these symbols were made for"
        new = apply(old, (pack_dir / member['delta']).read_bytes())
        assert (len(new), zlib.crc32(new)) == (member['new_size'], int(member['new_crc32'], 16)), member['path']
        archive.replace(i, changes.get(member['path'], bytes)(new))
    out.mkdir(parents=True, exist_ok=True)
    for name, archive in archives.items():
        path = out / (name + '.overlay')
        path.write_bytes(struct.pack('<4sI3Q', b'GRRO', 1, archive.size, len(archive.toc), len(archive.data)) +
                         archive.toc + archive.data)
        print(f'{path}: {path.stat().st_size} bytes')


if __name__ == '__main__':
    main()
