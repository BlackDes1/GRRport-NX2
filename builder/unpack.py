# SPDX-License-Identifier: GPL-2.0-or-later
"""Reads a homebrew package (.pkg) that the player made from their own copy of the game.

Whoever makes such a package sets its passcode, and the usual tools set 32 zeros. All its keys follow
from the passcode and the package's own content id. No key comes with this file: a package with
another passcode, as every one from the store, stays closed.

A package holds a file system (PFS) encrypted with AES-XTS, in it one file with a compressed image
(PFSC), and in that a second file system with the game."""
import concurrent.futures, ctypes, hashlib, hmac, os, pathlib, struct, sys, threading, zlib

PASSCODE = b'0' * 32
SECTOR = 4096
PIECE = 128  # blocks of the image at a time: 8 MB
LIBRARY = {'win32': 'xts.dll', 'darwin': 'xts.dylib'}.get(sys.platform, 'xts.so')


class Closed(Exception):
    """The package has another passcode."""


class Damaged(Exception):
    pass


def need(true, what):
    if not true:
        raise Damaged(what)


def library():
    xts = ctypes.CDLL(str(pathlib.Path(__file__).resolve().parent / 'bin' / LIBRARY))
    xts.xts_decrypt.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.c_uint64, ctypes.c_char_p, ctypes.c_char_p]
    xts.xts_decrypt.restype = xts.xts_start.restype = None
    xts.xts_start()
    return xts


class File:
    """Reads at a place, from many threads."""
    def __init__(self, path):
        self.file, self.lock, self.size = open(path, 'rb'), threading.Lock(), os.path.getsize(path)

    def read(self, at, size):
        with self.lock:
            self.file.seek(at)
            data = self.file.read(size)
        need(len(data) == size, 'it ends too early')
        return data


class Encrypted:
    """The outer file system's bytes, decrypted."""
    def __init__(self, file, at, size, key):
        self.file, self.at, self.size, self.xts = file, at, size, library()
        head = file.read(at, 0x400)
        self.clear = struct.unpack_from('<I', head, 0x20)[0]  # its first block is not encrypted
        need(SECTOR <= self.clear <= 1 << 25 and self.clear % SECTOR == 0, 'its file system has an unknown form')
        both = hmac.new(key, b'\1\0\0\0' + head[0x370:0x380], hashlib.sha256).digest()
        self.tweak, self.key = both[:16], both[16:]

    def read(self, at, size):
        first, end = at // SECTOR, (at + size + SECTOR - 1) // SECTOR
        need(end * SECTOR <= self.size, 'it ends too early')
        data = ctypes.create_string_buffer(self.file.read(self.at + first * SECTOR, (end - first) * SECTOR), (end - first) * SECTOR)
        skip = min(max(self.clear // SECTOR - first, 0), end - first)
        self.xts.xts_decrypt(ctypes.addressof(data) + skip * SECTOR, first + skip, end - first - skip, self.key, self.tweak)
        return memoryview(data)[at - first * SECTOR:at - first * SECTOR + size]


class Folder(dict):
    pass


class Pfs:
    """A file system: root is a Folder of Folders and of files, each (size, blocks), blocks the runs (first, count)."""
    def __init__(self, image):
        self.image = image
        head = image.read(0, 0x400)
        version, form, _, _, mode, _, self.block, _, _, inodes, _, tables, top = struct.unpack_from('<QQQIHHIIQQQQQ', head)
        need(version == 1 and form == 20130315 and not mode & 2 and 4096 <= self.block <= 1 << 25, 'its file system has an unknown form')
        self.signed = mode & 1
        entry = 712 if self.signed else 168
        a_block = self.block // entry
        need(0 < inodes <= tables * a_block and tables * self.block < image.size, 'its file table is not whole')
        self.inodes = []
        for n in range(tables):
            table = image.read((1 + n) * self.block, self.block)
            for i in range(min(a_block, inodes - len(self.inodes))):
                self.inodes.append(bytes(table[i * entry:(i + 1) * entry]))
        root = self.folder(top, set())
        self.root = root.get('uroot', root)

    def numbers(self, data):
        return [n for n, in struct.iter_unpack('<32xI' if self.signed else '<I', data[:len(data) // (36 if self.signed else 4) * (36 if self.signed else 4)])]

    def file(self, index):
        need(index < len(self.inodes), 'its file table is not whole')
        raw = self.inodes[index]
        size, count = struct.unpack_from('<Q', raw, 8)[0], struct.unpack_from('<I', raw, 96)[0]
        need(size <= count * self.block and count * self.block <= self.image.size, 'its file table is not whole')
        places = self.numbers(raw[100:])
        if not count:
            return size, []
        if places[1] == 0xffffffff:
            return size, [(places[0], count)]
        found = places[:12]
        for depth, place in enumerate(places[12:], 1):  # blocks of block numbers, one deeper each
            if len(found) >= count:
                break
            need(depth < 4, 'its file table is not whole')
            level = [place]
            for _ in range(depth):
                level = [n for p in level for n in self.numbers(self.image.read(p * self.block, self.block))][:count]
            found += level
        need(len(found) >= count, 'its file table is not whole')
        runs = []
        for n in found[:count]:
            if runs and sum(runs[-1]) == n:
                runs[-1] = (runs[-1][0], runs[-1][1] + 1)
            else:
                runs.append((n, 1))
        return size, runs

    def read(self, file, at, size):
        need(at + size <= file[0], 'it ends too early')
        parts = []
        for first, count in file[1]:
            length = count * self.block
            if at < length and size:
                n = min(size, length - at)
                parts.append(self.image.read(first * self.block + at, n))
                at, size = 0, size - n
            else:
                at -= length if size else 0
        return parts[0] if len(parts) == 1 else b''.join(parts)

    def folder(self, index, above):
        need(index not in above and len(above) < 32, 'its folders are not whole')
        found, file = Folder(), self.file(index)
        for at in range(0, file[0], self.block):
            data = bytes(self.read(file, at, min(self.block, file[0] - at)))
            p = 0
            while p + 16 <= len(data):
                inode, kind, length, size = struct.unpack_from('<4I', data, p)
                if size < 16:
                    break
                need(length <= size - 16 and p + size <= len(data), 'its folders are not whole')
                if kind in (2, 3):
                    name = data[p + 16:p + 16 + length].decode('utf-8')
                    # A name is a name, not a way out of the folder.
                    need(name and name not in ('.', '..') and not set(name) & set('/\\:*?"<>|\0') and name == name.rstrip('. '), 'a file in it has a forbidden name')
                    found[name] = self.folder(inode, above | {index}) if kind == 3 else self.file(inode)
                p += size
        return found


class Compressed:
    """The image in the outer file system's file, uncompressed as it is read."""
    def __init__(self, pfs, file):
        self.pfs, self.file = pfs, file
        magic, _, _, self.block, _, table, _, self.size = struct.unpack('<4sIIIQQQQ', pfs.read(file, 0, 48))
        need(magic == b'PFSC' and 4096 <= self.block <= 1 << 25, 'its image has an unknown form')
        blocks = -(-self.size // self.block)
        need(table + 8 * (blocks + 1) <= file[0], 'its image is not whole')
        self.places = struct.unpack(f'<{blocks + 1}Q', pfs.read(file, table, 8 * (blocks + 1)))

    def read(self, at, size):
        need(at + size <= self.size, 'it ends too early')
        first, end = at // self.block, -(-(at + size) // self.block)
        begin = self.places[first]
        need(begin <= self.places[end] <= self.file[0], 'its image is not whole')
        packed, out = self.pfs.read(self.file, begin, self.places[end] - begin), []
        for a, b in zip(self.places[first:end], self.places[first + 1:end + 1]):
            need(a <= b, 'its image is not whole')
            piece = packed[a - begin:b - begin]
            if len(piece) < self.block:
                unpacker = zlib.decompressobj()
                piece = unpacker.decompress(piece, self.block + 1)
                need(unpacker.eof and (len(piece) == self.block or b == self.places[-1]), 'its image is not whole')
            elif len(piece) > self.block:
                piece = bytes(self.block)
            out.append(piece)
        return memoryview(b''.join(out))[at - first * self.block:at - first * self.block + size]


class Package:
    def __init__(self, path):
        self.file = File(path)
        head = self.file.read(0, 0x1000)
        need(head[:4] == b'\x7fCNT', 'it is no package')
        self.title = head[0x40:0x64].rstrip(b'\0').decode('ascii', 'replace')
        count, = struct.unpack_from('>I', head, 0x10)
        table, = struct.unpack_from('>I', head, 0x18)
        need(count < 4096, 'its table is not whole')
        self.entries = [struct.unpack('>8I', self.file.read(table + 32 * i, 32)) for i in range(count)]
        self.place = struct.unpack_from('>QQ', head, 0x410)
        need(sum(self.place) <= self.file.size, 'it ends too early')
        digests = next((self.file.read(e[4], e[5]) for e in self.entries if e[0] == 0x10 and e[5] == 2048), None)
        need(digests, 'its keys\' digests are missing')
        sha = lambda data: hashlib.sha256(data).digest()
        self.keys = [sha(sha(struct.pack('>I', i)) + sha(head[0x40:0x64].ljust(48, b'\0')) + PASSCODE) for i in range(7)]
        if any(bytes(a ^ b for a, b in zip(sha(k), k)) != digests[32 + 32 * i:64 + 32 * i] for i, k in enumerate(self.keys)):
            raise Closed()

    def open(self):
        """The game's files by their path, each (size, how to read it at a place)."""
        outer = Pfs(Encrypted(self.file, *self.place, self.keys[1]))
        need(isinstance(outer.root.get('pfs_image.dat'), tuple), 'its image is missing')
        inner = Pfs(Compressed(outer, outer.root['pfs_image.dat']))
        found = {}

        def walk(folder, path):
            for name, item in folder.items():
                if isinstance(item, Folder):
                    walk(item, path + name + '/')
                else:
                    found[path + name] = (item[0], lambda at, size, item=item: inner.read(item, at, size))
        walk(inner.root, '')
        # What the package shows before it is opened: the picture and the title's data.
        for number, name in ((0x1000, 'sce_sys/param.sfo'), (0x1200, 'sce_sys/icon0.png')):
            for e in self.entries:
                if e[0] == number and not e[2] >> 31 and name not in found:
                    found[name] = (e[5], lambda at, size, e=e: self.file.read(e[4] + at, size))
        return found


def unpack(package, to, wanted=lambda name: True, tick=lambda share, text=None: None):
    """Writes the wanted files into the folder to. Those that are there with their size stay."""
    files = {n: f for n, f in package.open().items() if wanted(n)}
    total, done = sum(size for size, _ in files.values()) or 1, 0
    step = PIECE * 65536
    with concurrent.futures.ThreadPoolExecutor(min(8, os.cpu_count() or 2)) as pool:
        for name, (size, read) in sorted(files.items()):
            path = to / name
            if not (path.is_file() and path.stat().st_size == size):
                tick(done / total, f'Unpacking {name}')
                path.parent.mkdir(parents=True, exist_ok=True)
                part = path.with_name(path.name + '.part')
                with open(part, 'wb') as f:
                    waiting = []
                    try:
                        for at in [*range(0, size, step), None]:
                            if at is not None:
                                waiting.append(pool.submit(read, at, min(step, size - at)))
                            while waiting and (at is None or len(waiting) > 12):
                                f.write(waiting.pop(0).result())
                                tick((done + f.tell()) / total)
                    finally:
                        for w in waiting:
                            w.cancel()
                os.replace(part, path)
            done += size
    return list(files)
