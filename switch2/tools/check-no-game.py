#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Fails if a folder holds a piece of the game: check-no-game.py FOLDER GAME_FOLDER [LIBRARY...]
Looks for 48 bytes of the game's programs and pictures, anywhere in the folder's files (at every
fourth byte of those over 4 MB). LIBRARY: programs made of a C library alone, whose tables a game's
C library has too."""
import pathlib, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'third_party/recompiler/tools/recomp'))
sys.dont_write_bytecode = True
import ps4elf

SIZE = 48


def public():
    """Bytes that many programs share and nobody owns: any piece of 48 of them is no piece of the game."""
    import struct
    from decimal import Decimal, getcontext
    known = []
    # Numbers in a row: scan orders, character sets, quantizers.
    known.append(bytes(range(256)))
    known.append(struct.pack('<1024H', *range(1024)))
    known += [b'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789' + end for end in (b'+/', b'+-', b'-_')]
    # CRC-32's tables, each made of the one before it.
    table = []
    for n in range(256):
        for _ in range(8):
            n = n >> 1 ^ (0xedb88320 if n & 1 else 0)
        table.append(n)
    first = table
    for _ in range(8):
        known.append(struct.pack('<256I', *table))
        table = [first[n & 255] ^ n >> 8 for n in table]
    # SHA-256's constants: the roots of the first primes.
    getcontext().prec = 60
    primes = [n for n in range(2, 312) if all(n % k for k in range(2, n))]
    part = lambda x: int((x - int(x)) * 2 ** 32)
    known.append(struct.pack('<8I', *(part(Decimal(p).sqrt()) for p in primes[:8])) + struct.pack('<64I', *(part(Decimal(p) ** (Decimal(1) / 3)) for p in primes)))
    known.append(struct.pack('<64I', *(part(Decimal(p) ** (Decimal(1) / 3)) for p in primes)))
    # The digits of 2 / pi, 24 bits a number, of each C library's sine.
    getcontext().prec = 700
    arctan = lambda k: sum((Decimal(1 if n % 2 == 0 else -1) / ((2 * n + 1) * Decimal(k) ** (2 * n + 1)) for n in range(1100 // len(str(k)) // 1)), Decimal(0))
    x = 2 / (16 * arctan(5) - 4 * arctan(239))
    digits = []
    for _ in range(66):
        x *= 1 << 24
        digits.append(int(x))
        x -= int(x)
    known.append(struct.pack('<66I', *digits))
    # Deflate's fixed distance codes (RFC 1951) as zlib's inffixed.h has them.
    base = [(16, 5, 1), (23, 5, 257), (19, 5, 17), (27, 5, 4097), (17, 5, 5), (25, 5, 1025), (21, 5, 65), (29, 5, 16385), (16, 5, 3), (24, 5, 513),
            (20, 5, 33), (28, 5, 8193), (18, 5, 9), (26, 5, 2049), (22, 5, 129), (64, 5, 0), (16, 5, 2), (23, 5, 385), (19, 5, 25), (27, 5, 6145),
            (17, 5, 7), (25, 5, 1537), (21, 5, 97), (29, 5, 24577), (16, 5, 4), (24, 5, 769), (20, 5, 49), (28, 5, 12289), (18, 5, 13), (26, 5, 3073),
            (22, 5, 193), (64, 5, 0)]
    known.append(b''.join(struct.pack('<BBH', *b) for b in base))
    return b'\xff\0'.join(known)


# Three short tables of coefficients that C libraries share (Sun's fdlibm: atan's, pi / 2 in parts,
# and tan's), and
# the names that the C++ ABI and standard library prescribe.
FDLIBM = [bytes.fromhex('513dd0a0660db13f6e204cc5cd45b73f'), bytes.fromhex('000000809846f83c0000006051cc783b'),
          bytes.fromhex('280356c9226d6d3f')]
NAMES = (b'N10__cxxabiv1', b'St7num_', b'St8time_', b'St9money_', b'istreambuf_iterator', b'ostreambuf_iterator')
PUBLIC = public()


def is_public(piece):
    zero = piece.strip(b'\0')
    return piece in PUBLIC or (len(zero) < SIZE - 8 and zero in PUBLIC) or any(f in piece for f in FDLIBM) or any(n in piece for n in NAMES)


folder, game = map(pathlib.Path, sys.argv[1:3])
pieces = {}


def add(name, data):
    for at in range(0, len(data) - SIZE, SIZE):
        piece = bytes(data[at:at + SIZE])
        if len(set(piece)) > 20 and not is_public(piece):  # neither padding nor a table of small numbers
            pieces[piece] = f'{name}+{at:#x}'


for name in ('eboot.bin', *(f'sce_module/{p.name}' for p in (game / 'sce_module').glob('*.prx'))):
    program = ps4elf.module(game / name)
    for part in program['ph']:
        if part['type'] in (1, 0x61000010):
            add(name, ps4elf.span(program['elf'], part['offset'], part['filesz']))
for p in (game / 'sce_sys').rglob('*'):
    if p.is_file():
        add(p.name, p.read_bytes())
for library in sys.argv[3:]:
    data = pathlib.Path(library).read_bytes()
    for at in range(len(data) - SIZE):
        pieces.pop(data[at:at + SIZE], None)
bad = compared = 0
for p in sorted(folder.rglob('*')):
    if not p.is_file():
        continue
    if p.suffix in ('.psarc', '.pkg', '.prx', '.nro', '.overlay') or p.name in ('eboot.bin', 'grr-boot.bin') or b'not to be distributed' in p.read_bytes()[:200]:
        print(f'FAIL: {p} may not be here')
        bad += 1
    data = p.read_bytes()
    compared += 1
    hits = [f'{at:#x} = {pieces[data[at:at + SIZE]]}' for at in range(0, len(data) - SIZE, 1 if len(data) < 1 << 22 else 4) if data[at:at + SIZE] in pieces]
    if hits:
        print(f'{p}: {len(hits)} pieces also in the game: {hits[:6]}')
        bad += 1
print(f'{len(pieces)} pieces of the game compared with {compared} files: ' + ('FAIL' if bad else 'none is in the folder'))
sys.exit(bad > 0)
