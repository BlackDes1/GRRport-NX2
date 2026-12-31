#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The builder's unpacker against IEEE 1619's vector 4: unpack-test.py UNPACKED_BUILDER [PKG]
With a homebrew package also: a changed content id and a cut end have to be refused."""
import ctypes, pathlib, sys, tempfile

sys.path.insert(0, str(pathlib.Path(sys.argv[1]) / 'builder'))
import unpack

keys = [bytes.fromhex(k) for k in ('27182818284590452353602874713526', '31415926535897932384626433832795')]
data = ctypes.create_string_buffer(bytes.fromhex('27a7479befa1d476489f308cd4cfa6e2') + bytes(4080), 4096)
unpack.library().xts_decrypt(data, 0, 1, *keys)
assert data.raw[:16] == bytes(range(16))
if len(sys.argv) > 2:
    assert 'eboot.bin' in unpack.Package(sys.argv[2]).open()
    with tempfile.TemporaryDirectory() as folder:
        changed = pathlib.Path(folder) / 'x.pkg'
        with open(sys.argv[2], 'rb') as a, open(changed, 'wb') as b:
            b.write(a.read(24 << 20))
        try:
            unpack.Package(changed)
            raise SystemExit('a cut package was taken')
        except unpack.Damaged:
            pass
        with open(changed, 'r+b') as f:
            f.truncate(pathlib.Path(sys.argv[2]).stat().st_size)  # sparse
            f.seek(0x50)
            f.write(b'X')
        try:
            unpack.Package(changed)
            raise SystemExit('a package with other keys was taken')
        except unpack.Closed:
            pass
print('ok')
