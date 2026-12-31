#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Builds GRRport for the Switch 2 on this computer from the player's own copy of the game.

  start --game CUSA01113_FOLDER_OR_PKG --out OUT_FOLDER [--work WORK_FOLDER] [--jobs N] [--no-game-files]

Nothing of the game comes with the builder. It translates the program of the player's copy into C,
compiles it with its clang (Zig's) and links it with engine/, GRRport's own part. OUT/switch then
goes to the root of the SD card. All tools are in the package (tools/, bin/): nothing is installed or
downloaded. They run in the work folder and get names inside it alone, so that no folder name of the
player's, however it is written, reaches a tool that cannot read it."""
import argparse, concurrent.futures, errno, hashlib, io, os, pathlib, platform, re, shutil
import json, struct, subprocess, sys, threading, time, zlib

import unpack

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent
RUNTIME = ROOT / 'third_party/cpu-runtime/src'
RECOMP = ROOT / 'third_party/recompiler/tools/recomp'
TOOLS = HERE / 'tools'
BIN = HERE / 'bin'
ENGINE = HERE / 'engine'

EXE = '.exe' if os.name == 'nt' else ''
JUNK = {'.ds_store', 'thumbs.db', 'desktop.ini'}
# The programs of the one version of the game that GRRport's addresses are for: CUSA01113, 01.00.
PROGRAMS = {
    'eboot.bin': '20cfb947721457c4ca94a649b2d23aa906204cf8d630851fed518964e7f863f3',
    'sce_module/libc.prx': 'fb70b9f1bb40f7b846bd02242e74a6249f3b28df930e82abec1a5b557beb3841',
    'sce_module/libSceFios2.prx': '5854a6f7692279f45ad46bfa33b9e1c05efae36f8e27b083c12aff7ed9e5a56a',
}
MODULES = [('eboot', ''), ('libc', 'modules/libc'), ('libSceFios2', 'modules/libSceFios2')]


class Problem(Exception):
    """What the player can do something about, in words for them."""


class Stopped(Exception):
    pass


def machine():
    m = platform.machine().lower()
    return {'amd64': 'x86_64', 'arm64': 'aarch64'}.get(m, m)


def sha256(path, tick=lambda n: None):
    digest = hashlib.sha256()
    with open(path, 'rb') as f:
        while piece := f.read(1 << 20):
            digest.update(piece)
            tick(len(piece))
    return digest.hexdigest()


def program_digest(path):
    """The SHA-256 of what a program loads: the tools that make copies pack the same one differently."""
    sys.dont_write_bytecode = True
    if str(RECOMP) not in sys.path:
        sys.path.insert(0, str(RECOMP))
    import ps4elf
    program = ps4elf.module(path)
    digest = hashlib.sha256()
    for part in program['ph']:
        if part['type'] in (1, 0x61000010):
            digest.update(struct.pack('<QQ', part['vaddr'], part['memsz']) + bytes(ps4elf.span(program['elf'], part['offset'], part['filesz'])))
    return digest.hexdigest()


def open_package(path):
    """The package of the game that the player made, or a Problem that says why it is not one."""
    try:
        package = unpack.Package(path)
        if 'CUSA01113' not in package.title:
            raise Problem(f'This package is another title ({package.title}). The port needs CUSA01113.')
        files = package.open()
    except unpack.Closed:
        raise Problem('This package is locked with a passcode of its own, as packages from the store are. The builder opens only '
                      'homebrew packages with the usual passcode, 32 zeros. Unpack it with the tool that you made your copy '
                      'with, then choose the CUSA01113 folder.')
    except (unpack.Damaged, zlib.error, struct.error, UnicodeDecodeError) as error:
        raise Problem(f'This package is damaged or not complete: {error}.')
    missing = [n for n in PROGRAMS if n not in files]
    if missing:
        raise Problem('This package does not hold the game. Missing: ' + ', '.join(missing))
    return package


def find_game(path):
    """The folder with eboot.bin in what the player chose, or the package; or a Problem that says what is wrong."""
    path = pathlib.Path(path).expanduser()
    if path.is_file():
        if path.suffix.lower() == '.pkg':
            open_package(path)
            return path
        path = path.parent
    if not path.is_dir():
        raise Problem('This folder does not exist.')
    for folder in [path, *(p for p in sorted(path.glob('*')) if p.is_dir()), *(p for p in sorted(path.glob('*/*')) if p.is_dir())]:
        if (folder / 'eboot.bin').is_file():
            break
    else:
        raise Problem('There is no eboot.bin in this folder. Choose the folder of your copy, usually named CUSA01113.')
    missing = [n for n in PROGRAMS if not (folder / n).is_file()]
    if not list((folder / 'arc').glob('*.psarc')):
        missing.append('arc/*.psarc')
    if missing:
        raise Problem('Your copy is not complete. Missing: ' + ', '.join(missing))
    for name, digest in PROGRAMS.items():
        try:
            found = program_digest(folder / name)
        except Exception as error:  # whatever a damaged or encrypted file does to its reader
            raise Problem(f'{name} cannot be read ({error or type(error).__name__}). It has to be decrypted.')
        if found != digest:
            raise Problem(f'{name} is not the one of CUSA01113 version 01.00 without an update. The port only works '
                          'with that version.')
    return folder


class Build:
    """One run. report(step, share, text) hears of the progress: the step's place in STEPS, how much
    of it is done (0 to 1), and a line for the log or None."""
    STEPS = ('Check your copy', 'Prepare the tools', 'Translate the game', 'Compile the game', 'Link the port', 'Copy and check the result')

    def __init__(self, game, out, work, jobs=0, game_files=True, report=None):
        self.source, self.out, self.work = game, pathlib.Path(out).expanduser().resolve(), pathlib.Path(work).expanduser().resolve()
        self.jobs = jobs or default_jobs()
        self.game_files = game_files
        self.report = report or (lambda step, share, text: text and print(text, flush=True))
        self.step = 0
        self.stop = threading.Event()
        self.running = set()

    def say(self, text=None, share=0.0):
        if self.stop.is_set():
            raise Stopped()
        self.report(self.step, share, text)

    def cancel(self):
        self.stop.set()
        for p in list(self.running):
            p.kill()

    def call(self, command, what):
        """Runs a tool in the work folder."""
        if self.stop.is_set():
            raise Stopped()
        quiet = {'creationflags': 0x08004000} if os.name == 'nt' else {}  # no window, below normal priority
        try:
            p = subprocess.Popen([str(c) for c in command], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                 env=self.env, cwd=self.work, **quiet)
        except OSError as error:
            raise Problem(f'{what} could not start: {error}. A virus scanner may have blocked or removed {command[0]}. '
                          'Unpack the download again, or allow the builder there.')
        self.running.add(p)
        output = p.communicate()[0].decode('utf-8', 'replace')
        self.running.discard(p)
        if self.stop.is_set():
            raise Stopped()
        with self.log_lock:
            self.log.write(f'$ {what}: {p.returncode}\n{output}\n')
        if p.returncode:
            raise Problem(f'{what} failed. The last lines:\n' + '\n'.join(output.strip().splitlines()[-6:] or [f'code {p.returncode}']) +
                          f'\nThe whole log is in {self.work / "build.log"}')
        return output

    def python(self, script, *args):
        return [sys.executable, '-s', '-B', script, *args]

    def run(self):
        try:
            return self.steps()
        except OSError as error:
            if error.errno == errno.ENOSPC:
                raise Problem('The disk is full. Make room and start again: the build goes on where it was.')
            raise Problem(f'A file could not be read or written: {error}')

    def steps(self):
        if os.name != 'nt' and os.nice(0) < 10:
            os.nice(10)  # and with it all that this starts: the computer stays usable
        self.work.mkdir(parents=True, exist_ok=True)
        self.log_lock = threading.Lock()
        with open(self.work / 'build.log', 'w', encoding='utf-8') as self.log:
            self.log.write(f'{platform.platform()} {machine()} Python {platform.python_version()} jobs {self.jobs}\n')
            for self.step, part in enumerate((self.check, self.prepare, self.translate, self.compile, self.link, self.copy)):
                began = time.time()
                self.say(self.STEPS[self.step])
                part()
                self.say(share=1.0)
                self.log.write(f'{self.STEPS[self.step]}: {time.time() - began:.0f} s\n')
        return self.out

    def check(self):
        missing = [p for p in (ENGINE / 'engine.o', TOOLS / f'zig/zig{EXE}', BIN / f'scan{EXE}', BIN / f'recompile{EXE}', BIN / unpack.LIBRARY) if not p.is_file()]
        if missing:
            raise Problem(f'A part of the builder is missing: {missing[0]}. Unpack the whole download for your system. The source code '
                          'from the repository alone does not have these parts.')
        self.game = find_game(self.source)
        self.say(f'Your copy: {self.game}', 0.05)
        card = self.out / 'switch/grrport/app0'
        if self.game.is_file():
            self.unpack(card)
            return
        if self.game_files and card.resolve() != self.game.resolve() and card.resolve().is_relative_to(self.game.resolve()):
            raise Problem('The output folder is inside your copy of the game. Choose another one.')
        need = 2 << 30
        used = sum(p.stat().st_size for p in self.work.rglob('*') if p.is_file())
        if shutil.disk_usage(self.work).free + used < need:
            raise Problem(f'There is too little space at {self.work}. The build needs 2 GB there.')
        if self.game_files:
            size = sum(p.stat().st_size for p in files_of(self.game))
            at = self.out
            while not at.exists():
                at = at.parent
            have = sum(p.stat().st_size for p in files_of(card)) if card.is_dir() else 0
            if shutil.disk_usage(at).free + have < size + (1 << 28):
                raise Problem(f'There is too little space at {self.out}. The game needs {size / 1e9:.1f} GB there.')

    def unpack(self, card):
        """The package's files: all of them to where the copy would go, or the few that the build reads to the work folder."""
        package, to, wanted = open_package(self.game), card, lambda name: True
        if not self.game_files:
            changed = json.loads((ROOT / 'src/resources/prompt_mods/GRR/switch/pack.json').read_text())['members']
            few = {*PROGRAMS, 'sce_sys/icon0.png', *(f'arc/{m["archive"]}' for m in changed)}
            to, wanted = self.work / 'game', few.__contains__
        to.mkdir(parents=True, exist_ok=True)
        size = sum(size for name, (size, _) in package.open().items() if wanted(name))
        have = sum(p.stat().st_size for p in files_of(to))
        extra = 2 << 30 if os.stat(to).st_dev == os.stat(self.work).st_dev else 1 << 28
        if shutil.disk_usage(to).free + have < size + extra:
            raise Problem(f'There is too little space at {to}. The game needs {(size + extra) / 1e9:.1f} GB there.')
        try:
            unpack.unpack(package, to, wanted, lambda share, text=None: self.say(text, 0.05 + 0.9 * share))
        except (unpack.Damaged, zlib.error) as error:
            raise Problem(f'This package is damaged: {error}.')
        self.game = find_game(to)

    def prepare(self):
        self.zig = TOOLS / f'zig/zig{EXE}'
        self.env = {k: v for k, v in os.environ.items() if not k.upper().startswith(('PYTHON', 'ZIG_', 'GUEST_', 'CPATH', 'C_INCLUDE', 'LD_', 'DYLD_'))}
        self.env.update(ZIG_GLOBAL_CACHE_DIR=str(self.work / 'cache'), ZIG_LOCAL_CACHE_DIR=str(self.work / 'cache'), GUEST_JIT='0',
                        GUEST_RECOMP_ANNOTATIONS='', PYTHONUTF8='1', PYTHONDONTWRITEBYTECODE='1')
        # Beside the work, by names that every tool can read.
        for folder in ('include', 'bin', 'link'):
            clear(self.work / folder)
        for source in (HERE / 'sdk', RUNTIME, HERE / 'zydis/include', HERE / 'zydis/dependencies/zycore/include'):
            shutil.copytree(source, self.work / 'include', dirs_exist_ok=True)
        for name in ('assert.h', 'stdlib.h', 'string.h'):
            shutil.copyfile(RECOMP / 'sdkless' / name, self.work / 'include' / name)
        for source in (BIN / f'scan{EXE}', BIN / f'recompile{EXE}'):
            shutil.copy(source, self.work / 'bin')
        for source in (ENGINE / 'engine.o', ENGINE / 'switch.ld', ROOT / 'src/core/recompiled/inputs/hooks.txt'):
            shutil.copyfile(source, self.work / 'link' / source.name)
        self.scan, self.recompile = (self.work / 'bin' / f'{n}{EXE}' for n in ('scan', 'recompile'))
        self.version = self.call([self.zig, 'version'], 'Starting the compiler').strip()
        self.say(f'Python {platform.python_version()}, Zig {self.version}: both from this package', 0.9)

    def translate(self):
        self.gen = self.work / 'gen'
        scan = self.work / 'scan'
        stamp = digest_of([self.scan, self.recompile, self.work / 'link/hooks.txt', *sorted(RECOMP.glob('*.py'))], ''.join(PROGRAMS.values()))
        if same(self.gen / 'stamp', stamp):
            return
        for folder in (self.gen, scan):
            clear(folder)
        self.env['GUEST_SCAN'] = str(self.scan)
        self.call(self.python(RECOMP / 'ps4elf.py', self.game / 'eboot.bin', scan / 'eboot.elf'), 'Reading the game\'s program')
        self.call(self.python(RECOMP / 'pointers.py', self.game / 'eboot.bin', scan / 'pointers.txt'), 'Finding code pointers')
        self.say(share=0.2)
        self.call([self.scan, 'scan/eboot.elf', 'scan', 'scan/pointers.txt'], 'Finding functions')
        self.call(self.python(RECOMP / 'imports.py', self.game / 'eboot.bin', scan), 'Naming imports')
        self.say(share=0.4)
        lines = (scan / 'functions.tsv').read_text().splitlines()
        kept = [l for l in lines[1:] if l.strip() and (len(c := l.split('\t')) < 2 or int(c[1]) > 0)]
        with open(scan / 'functions.tsv', 'w', newline='\n') as f:
            f.write('\n'.join([lines[0], *kept]) + '\n')
        with open(scan / 'all.txt', 'w', newline='\n') as f:
            f.write('\n'.join(l.split('\t')[0] for l in kept) + '\n')
        self.say(f'{len(kept)} functions found', 0.45)
        self.call([self.recompile, '--abi', '--hooks', 'link/hooks.txt', 'scan/eboot.elf', 'scan/functions.tsv', 'gen/recomp.c', '@scan/all.txt'], 'Translating the game')
        self.say(share=0.8)
        for name, abi in (('libc', True), ('libSceFios2', False)):
            self.call(self.python(RECOMP / 'module.py', self.game / f'sce_module/{name}.prx', f'scan/{name}'), f'Reading {name}')
            (self.gen / 'modules' / name).mkdir(parents=True)
            self.call([self.recompile, *(['--abi'] if abi else []), f'scan/{name}/module.elf', f'scan/{name}/functions.tsv',
                       f'gen/modules/{name}/recomp.c', f'@scan/{name}/offsets.txt'], f'Translating {name}')
        # The interpreter runs what is left in libc: three instructions that the game does not reach.
        if (self.gen / 'recomp.not-compiled.tsv').stat().st_size:
            raise Problem('Some instructions of the game were not translated.')
        # The modules' functions are named by their place in each: apart from the executable's.
        for name in ('libc', 'libSceFios2'):
            for source in (self.gen / 'modules' / name).glob('recomp*.c'):
                text = source.read_text(encoding='utf-8')
                with open(source, 'w', encoding='utf-8', newline='\n') as f:
                    f.write(re.sub(r'\b([fda])_([0-9a-f]+)\b', rf'{name}_\1_\2', text))
        (self.gen / 'stamp').write_text(stamp)

    def compile(self):
        # -fhosted: without it memcpy is no built-in, and each 16-byte copy of a register becomes a call.
        flags = ['-target', 'aarch64-freestanding-none', '-fhosted', '-mcpu=cortex_a78c', '-fPIC', '-O2', '-fno-math-errno', '-std=gnu11', '-ffp-contract=off',
                 '-fno-strict-aliasing', '-fvisibility=hidden', '-w', '-g0', '-fno-stack-protector', '-fno-sanitize=undefined',
                 '-fno-unwind-tables', '-fno-asynchronous-unwind-tables', '-D__SWITCH__', '-D__SWITCH2__', '-DHAVE_GUEST_CPU=1',
                 '-D_setjmp=setjmp', '-D_longjmp=longjmp', '-DZYDIS_STATIC_BUILD', '-DZYCORE_STATIC_BUILD', '-Iinclude']
        headers = digest_of(sorted((self.work / 'include').rglob('*.h')), self.version + ' '.join(flags))
        folder = self.work / 'objects'
        todo, self.objects = [], []
        for module, sub in MODULES:
            own = [f'-D{s}={module}_{s}' for s in ('rc', 'rc_find', 'rc_none')]
            own += [f'-Dguest_recomp_{s}=gr2_{module}_{s}' for s in ('init', 'find')]
            for source in sorted((self.gen / sub).glob('recomp*.c')):
                o = folder / module / (source.stem + '.o')
                o.parent.mkdir(parents=True, exist_ok=True)
                self.objects.append(o)
                stamp = digest_of([source], headers)
                if not (o.is_file() and same(o.with_suffix('.stamp'), stamp)):
                    todo.append((source, o, own, stamp))
        todo.sort(key=lambda t: -t[0].stat().st_size)
        everything, done = sum(t[0].stat().st_size for t in todo) or 1, 0
        self.say(f'{len(todo)} of {len(self.objects)} files to compile, {self.jobs} at a time')

        def one(item):
            source, o, own, stamp = item
            part = o.with_suffix('.part.o')
            self.call([self.zig, 'cc', *flags, *own, '-c', source.relative_to(self.work).as_posix(), '-o', part.relative_to(self.work).as_posix()], f'Compiling {source.name}')
            patient(part.replace, o)
            o.with_suffix('.stamp').write_text(stamp)
            return source

        with concurrent.futures.ThreadPoolExecutor(self.jobs) as pool:
            waiting = [pool.submit(one, t) for t in todo]
            try:
                for n, ready in enumerate(concurrent.futures.as_completed(waiting), 1):
                    source = ready.result()
                    done += source.stat().st_size
                    self.say(f'{n} of {len(todo)} compiled', done / everything)
            except BaseException:
                for w in waiting:
                    w.cancel()
                for p in list(self.running):
                    p.kill()
                raise

    def link(self):
        (self.work / 'link/name.c').write_text('__attribute__((section(".nx-module-name"), used, aligned(16))) const struct { unsigned zero, size; char name[8]; } nx_name = {0, 3, "grr"};\n')
        self.call([self.zig, 'cc', '-target', 'aarch64-freestanding-none', '-g0', '-c', 'link/name.c', '-o', 'link/name.o'], 'Naming the program')
        with open(self.work / 'link/objects.txt', 'w', encoding='ascii', newline='\n') as f:
            f.write('\n'.join(['link/engine.o', 'link/name.o', *(o.relative_to(self.work).as_posix() for o in self.objects)]) + '\n')
        self.call([self.zig, 'ld.lld', '-m', 'aarch64elf', '-T', 'link/switch.ld', '-pie', '--no-dynamic-linker', '--gc-sections', '-z', 'text', '-z', 'now',
                   '--pack-dyn-relocs=relr', '--hash-style=sysv', '--build-id=sha1', '-u', 'main', '-o', 'link/grr.elf', '@link/objects.txt'], 'Linking')
        self.say(share=0.6)
        self.nro, self.boot = self.work / 'link/grr.nro', self.work / 'link/grr-boot.bin'
        make_nro(self.work / 'link/grr.elf', self.nro, (ENGINE / 'grr.nacp').read_bytes(), jpeg_icon(self.game / 'sce_sys/icon0.png'))
        self.say(f'grr.nro: {self.nro.stat().st_size / 1e6:.0f} MB', 0.8)
        self.call(self.python(ROOT / 'switch2/cpu/prepare-image.py', '--game', self.game, '--out', self.boot), 'Preparing the game\'s data')

    def copy(self):
        card = self.out / 'switch/grrport'
        app0 = card / 'app0'
        (card / 'prompts').mkdir(parents=True, exist_ok=True)
        app0.mkdir(exist_ok=True)
        self.say('Making the button symbols')
        self.call(self.python(ROOT / 'switch2/tools/make-prompts.py', self.game, card / 'prompts'), 'Making the button symbols')
        own = [(self.nro, card / 'grr.nro'), (self.boot, app0 / 'grr-boot.bin')]
        # shortcut: a file of the same size and not older counts as copied; a damaged one needs deleting first.
        files = [(p, app0 / p.relative_to(self.game)) for p in files_of(self.game)]
        in_place = app0.resolve() == self.game.resolve()
        if self.game_files and not in_place:
            own += files
        total, done = sum(a.stat().st_size for a, _ in own), 0
        for a, b in own:
            size = a.stat().st_size
            if a in (self.nro, self.boot) or not (b.is_file() and b.stat().st_size == size and b.stat().st_mtime >= a.stat().st_mtime - 2):
                self.say(f'Copying {b.relative_to(self.out).as_posix()}', 0.05 + 0.9 * done / total)
                self.copy_file(a, b, lambda n: self.say(share=0.05 + 0.9 * (done + n) / total))
            done += size
        self.say('Checking the result', 0.96)
        wrong = [b for a, b in own if not b.is_file() or b.stat().st_size != a.stat().st_size]
        wrong += [b for a, b in own[:2] if sha256(a) != sha256(b)]
        needed = [card / 'prompts' / n for n in ('arc_0_ep_0_0.psarc.overlay', 'swapped/arc_0_ep_0_0.psarc.overlay')]
        wrong += [p for p in needed if not p.is_file()]
        if wrong:
            raise Problem(f'{wrong[0]} is missing or damaged after the copy. Check the disk or the SD card and build again.')
        absent = [b for _, b in files if not b.is_file()]
        self.complete = not absent and (self.game_files or in_place or not self.game.is_relative_to(self.work))
        self.say(f'{len(own)} files copied and checked. ' + ('The folder is complete.' if self.complete else
                 'The files of the game are not in this folder: they have to be in /switch/grrport/app0 on the SD card already.'))

    def copy_file(self, a, b, tick):
        b.parent.mkdir(parents=True, exist_ok=True)
        part = b.with_name(b.name + '.part')
        copied = 0
        with open(a, 'rb') as f, open(part, 'wb') as g:
            while piece := f.read(8 << 20):
                g.write(piece)
                copied += len(piece)
                tick(copied)
        patient(part.replace, b)


def patient(do, *args):
    """Windows refuses to replace a file while a virus scanner reads it."""
    for left in range(20, -1, -1):
        try:
            return do(*args)
        except PermissionError:
            if not left:
                raise
            time.sleep(0.25)


def clear(folder):
    if folder.exists():
        patient(shutil.rmtree, folder)
    patient(lambda: folder.mkdir(parents=True))


def files_of(folder):
    return [p for p in sorted(folder.rglob('*')) if p.is_file() and p.name.lower() not in JUNK and not p.name.startswith('._')
            and p.name != 'grr-boot.bin' and not p.name.endswith('.part')]


def default_jobs():
    """As many compiles at once as the cores and the memory take: each needs up to 600 MB."""
    memory = 8 << 30
    try:
        if os.name == 'nt':
            import ctypes
            class Status(ctypes.Structure):
                _fields_ = [('size', ctypes.c_ulong), ('load', ctypes.c_ulong)] + [(n, ctypes.c_ulonglong) for n in 'abcdefg']
            s = Status(size=ctypes.sizeof(Status))
            ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(s))
            memory = s.a
        else:
            memory = os.sysconf('SC_PAGE_SIZE') * os.sysconf('SC_PHYS_PAGES')
    except (OSError, ValueError, AttributeError):
        pass
    return max(1, min((os.cpu_count() or 2), int(memory * 0.6 / 600e6)))


def digest_of(paths, salt):
    digest = hashlib.sha256(salt.encode())
    for p in paths:
        digest.update(p.name.encode() + p.read_bytes())
    return digest.hexdigest()


def same(path, text):
    return path.is_file() and path.read_text() == text


def jpeg_icon(png):
    """The menu's picture, 256 x 256: the copy's own, or none, for which the menu shows its default one."""
    try:
        from PIL import Image
        made = io.BytesIO()
        Image.open(png).convert('RGB').resize((256, 256)).save(made, 'JPEG', quality=92)
        return made.getvalue()
    except (ImportError, OSError):
        return b''


def make_nro(elf_path, nro_path, nacp, icon):
    """The homebrew file of a linked program: its three segments, a header in the first, the assets."""
    with open(elf_path, 'rb') as f:
        head = f.read(64)
        table, = struct.unpack_from('<Q', head, 32)
        size, count = struct.unpack_from('<HH', head, 54)
        f.seek(table)
        rows = [struct.unpack('<IIQQQQQQ', f.read(size)) for _ in range(count)]
        load = [r for r in rows if r[0] == 1]
        if len(load) != 3 or load[0][3] != 0:
            raise Problem('The linked program has an unexpected form.')
        page = lambda n: (n + 0xfff) & ~0xfff
        image, places = bytearray(), []
        for _, _, offset, at, _, filled, memory, _ in load:
            if at != page(at) or at < len(image):
                raise Problem('The linked program has an unexpected form.')
            image.extend(bytes(at - len(image)))
            f.seek(offset)
            image += f.read(filled)
            image.extend(bytes(page(len(image)) - len(image)))
            places.append((at, len(image) - at, memory))
    build = image.find(b'\x04\0\0\0\x14\0\0\0\x03\0\0\0GNU\0', places[1][0], places[2][0])
    struct.pack_into('<4sIII6III32s32x', image, 0x10, b'NRO0', 0, len(image), 0, *(v for at, n, _ in places for v in (at, n)),
                     page(places[2][2]) - places[2][1], 0, bytes(image[build + 16:build + 36]) if build > 0 else b'')
    if image[8:16] != b'HOMEBREW':
        raise Problem('The linked program does not begin with its start code.')
    assets = struct.pack('<4sI6Q', b'ASET', 0, 56, len(icon), 56 + len(icon), len(nacp), 0, 0)
    with open(nro_path, 'wb') as f:
        for piece in (image, assets, icon, nacp):
            f.write(piece)


def default_work():
    if os.name == 'nt':
        return pathlib.Path(os.environ.get('LOCALAPPDATA', pathlib.Path.home())) / 'GRRport-builder'
    if platform.system() == 'Darwin':
        return pathlib.Path.home() / 'Library/Caches/GRRport-builder'
    return pathlib.Path(os.environ.get('XDG_CACHE_HOME', pathlib.Path.home() / '.cache')) / 'grrport-builder'


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--game', required=True)
    parser.add_argument('--out', required=True)
    parser.add_argument('--work', default=default_work())
    parser.add_argument('--jobs', type=int, default=0)
    parser.add_argument('--no-game-files', action='store_true')
    args = parser.parse_args()
    began = time.time()
    try:
        out = Build(args.game, args.out, args.work, args.jobs, not args.no_game_files).run()
    except Problem as problem:
        sys.exit(f'\n{problem}')
    print(f'\nDone in {(time.time() - began) / 60:.0f} minutes. Copy the folder {out / "switch"} to the root of the SD card.')


if __name__ == '__main__':
    main()
