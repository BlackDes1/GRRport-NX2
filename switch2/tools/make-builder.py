#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Packs the builder for players, one self-contained download for each system:
  make-builder.py GAME_FOLDER WORK_FOLDER [SYSTEM...]
Results: build-switch2/builder/GRRport-Switch2-Builder-SYSTEM.zip or .tar.gz. Tools come from their makers' own
downloads by SHA-256. Nothing of the game may be inside: check-no-game.py compares all but those
tools with GAME_FOLDER. Runs on Linux after make-engine.py."""
import hashlib, json, os, pathlib, platform, shutil, subprocess, sys, tarfile, urllib.request, zipfile

REPO = pathlib.Path(__file__).resolve().parents[2]
NAME = 'GRRport-Switch2-Builder'
PYTHON = 'https://github.com/astral-sh/python-build-standalone/releases/download/20241219/cpython-3.12.8+20241219-{}-install_only_stripped.tar.gz'
ZIG = 'https://ziglang.org/download/0.13.0/zig-{}'
# System: Zig's target for the generator; Python's build and SHA-256; Zig's file and SHA-256; Pillow's wheel and SHA-256.
SYSTEMS = {
    'windows-x64': ('x86_64-windows-gnu', 'x86_64-pc-windows-msvc', '1a702b3463cf87ec0d2e33902a47e95456053b0178fe96bd673c1dbb554f5d15',
                    'windows-x86_64-0.13.0.zip', 'd859994725ef9402381e557c60bb57497215682e355204d754ee3df75ee3c158',
                    'win_amd64', '8ec4a89295cd6cd4d1058a5e6aec6bf51e0eaaf9714774e1bfac7cfc9051db47'),
    'macos-arm64': ('aarch64-macos', 'aarch64-apple-darwin', 'abe1de2494bb8b243fd507944f4d50292848fa00685d5288c858a72623a16635',
                    'macos-aarch64-0.13.0.tar.xz', '46fae219656545dfaf4dce12fb4e8685cec5b51d721beee9389ab4194d43394c',
                    'macosx_11_0_arm64', '084a07ef0821cfe4858fe86652fffac8e187b6ae677e9906e192aafcc1b69903'),
    'macos-x64': ('x86_64-macos', 'x86_64-apple-darwin', '867c1af10f204224b571f8f2593fc9eb580fe0c2376224d1096ebe855ad8c722',
                  'macos-x86_64-0.13.0.tar.xz', '8b06ed1091b2269b700b3b07f8e3be3b833000841bae5aa6a09b1a8b4773effd',
                  'macosx_10_13_x86_64', 'd2c0a187a92a1cb5ef2c8ed5412dd8d4334272617f532d4ad4de31e0495bd923'),
    'linux-x64': ('x86_64-linux-musl', 'x86_64-unknown-linux-gnu', '698e53b264a9bcd35cfa15cd680c4d78b0878fa529838844b5ffd0cd661d6bc2',
                  'linux-x86_64-0.13.0.tar.xz', 'd45312e61ebcc48032b77bc4cf7fd6915c11fa16e4aad116b66c9468211230ea',
                  'manylinux2014_x86_64.manylinux_2_17_x86_64', 'f02541ef64077f22bf4924f225c0fd1248c168f86e4b7abdedd87d6ebaceab0f'),
    'linux-arm64': ('aarch64-linux-musl', 'aarch64-unknown-linux-gnu', 'fb983ec85952513f5f013674fcbf4306b1a142c50fcfd914c2c3f00c61a874b0',
                    'linux-aarch64-0.13.0.tar.xz', '041ac42323837eb5624068acd8b00cd5777dac4cf91179e8dad7a7e90dd0c556',
                    'manylinux2014_aarch64.manylinux_2_17_aarch64', '8069c5179902dcdce0be9bfc8235347fdbac249d23bd90514b7a47a72d9fecf4'),
}
CPU = ['cpu', 'decode', 'interp', 'interp_vec', 'interp_x87', 'jit_arm64', 'record', 'native', 'recomp']

game, work = pathlib.Path(sys.argv[1]).resolve(), pathlib.Path(sys.argv[2]).resolve()
wanted = sys.argv[3:] or list(SYSTEMS)
store, stage = work / 'builder-downloads', work / 'builder-stage'
out = REPO / 'build-switch2/builder'
store.mkdir(parents=True, exist_ok=True)
out.mkdir(parents=True, exist_ok=True)
shutil.rmtree(stage, ignore_errors=True)


def fetch(url, digest):
    path = store / url.rsplit('/', 1)[-1]
    if not path.is_file():
        part = path.with_suffix('.part')
        with urllib.request.urlopen(urllib.request.Request(url, headers={'User-Agent': NAME}), timeout=120) as r, open(part, 'wb') as f:
            shutil.copyfileobj(r, f)
        part.rename(path)
    found = hashlib.sha256(path.read_bytes()).hexdigest()
    if found != digest:
        path.unlink()
        sys.exit(f'FAIL: {url} has the SHA-256 {found}')
    return path


def pillow(tag, digest):
    """PyPI's address of the wheel, by its digest."""
    path = store / f'pillow-{digest[:12]}.whl'
    if not path.is_file():
        with urllib.request.urlopen('https://pypi.org/pypi/pillow/11.0.0/json', timeout=60) as r:
            url = next(f['url'] for f in json.load(r)['urls'] if f['digests']['sha256'] == digest)
        fetch(url, digest).rename(path)
    return path


def unpack(path, to):
    if path.suffix in ('.zip', '.whl'):
        with zipfile.ZipFile(path) as z:
            z.extractall(to)
    else:
        with tarfile.open(path) as t:
            t.extractall(to)


def tree(a, b):
    shutil.copytree(a, b, ignore=shutil.ignore_patterns('__pycache__', '*.pyc', '*.orig'), dirs_exist_ok=True)


# This computer's Zig builds the generator for each system.
host = SYSTEMS[{'x86_64': 'linux-x64', 'aarch64': 'linux-arm64'}[platform.machine()]]
zig = store / 'zig-host' / ('zig-' + host[3].removesuffix('.tar.xz')) / 'zig'
if not zig.is_file():
    unpack(fetch(ZIG.format(host[3]), host[4]), store / 'zig-host')

# What is the same for each system.
common = stage / 'common'
builder = common / 'builder'
builder.mkdir(parents=True)
for name in ('app.py', 'build.py', 'start.py', 'unpack.py'):
    shutil.copyfile(REPO / 'builder' / name, builder / name)
for name in ('sdk', 'ui'):
    tree(REPO / 'builder' / name, builder / name)
tree(REPO / 'build-switch2/engine', builder / 'engine')
zydis = work / 'zydis-src'
for part, to in ((zydis, builder / 'zydis'), (zydis / 'dependencies/zycore', builder / 'zydis/dependencies/zycore')):
    tree(part / 'include', to / 'include')
    shutil.copyfile(part / 'LICENSE', to / 'LICENSE')
for path in ('src/core/recompiled/inputs/hooks.txt', 'switch2/cpu/prepare-image.py', 'switch2/tools/make-prompts.py', 'third_party/recompiler/LICENSE'):
    (common / path).parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(REPO / path, common / path)
runtime = 'third_party/cpu-runtime/src'
for header in (REPO / runtime).rglob('*.h'):
    to = common / header.relative_to(REPO)
    to.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(header, to)
for path in ('third_party/recompiler/tools/recomp', 'src/resources/prompt_mods/GRR/switch', 'LICENSES'):
    tree(REPO / path, common / path)
for path in ('builder/README.md', 'THIRD-PARTY.md', 'CREDITS.md', 'LICENSE', 'docs/switch2/PLAYER-GUIDE.md'):
    shutil.copyfile(REPO / path, common / path.rsplit('/', 1)[-1])
licenses = builder / 'engine/licenses'
tree(REPO / 'builder/licenses', licenses)
sdk = pathlib.Path(os.environ.get('DEVKITPRO', '/opt/devkitpro'))
audio = work / 'grr-audio'
for name, path in [('PS4Recomp', audio / 'PS4Recomp/LICENSE'), ('LibAtrac9', audio / 'PS4Recomp/3rdparty/libatrac9/LICENSE'),
                   ('FreeType', audio / 'freetype-2.15.0/docs/FTL.TXT'), ('libounce', sdk / 'libounce/LICENSE.md'), ('libounce', sdk / 'libounce/LICENSE')]:
    if path.is_file():
        licenses.mkdir(exist_ok=True)
        shutil.copyfile(path, licenses / f'{name}.txt')
if (sdk / 'libounce/licenses').is_dir():
    tree(sdk / 'libounce/licenses', licenses / 'libounce')
for folder in sorted([*sdk.glob('portlibs/switch*/licenses/*'), *sdk.glob('portlibs/switch*/share/licenses/*')]):
    if any(k in folder.name for k in ('ffmpeg', 'dav1d', 'bzip2', 'zlib', 'mesa', 'vulkan', 'ounce')):
        tree(folder, licenses / folder.name) if folder.is_dir() else shutil.copyfile(folder, licenses / folder.name)
print('licenses of the engine:', sorted(p.name for p in licenses.iterdir()) if licenses.is_dir() else 'none found')

for system in wanted:
    target, py_build, py_digest, zig_file, zig_digest, wheel, wheel_digest = SYSTEMS[system]
    windows = system.startswith('windows')
    exe = '.exe' if windows else ''
    root = stage / system / NAME
    tree(common, root)
    launcher = {'w': 'Start-Windows.bat', 'm': 'Start-macOS.command', 'l': 'Start-Linux.sh'}[system[0]]
    shutil.copyfile(REPO / 'builder/launchers' / launcher, root / launcher)
    (root / launcher).chmod(0o755)

    flags = [zig, 'cc', '-target', target, '-std=gnu11', '-w', '-g0', '-s', '-fno-sanitize=undefined', '-DHAVE_GUEST_CPU=1', '-D_GNU_SOURCE',
             '-DZYDIS_STATIC_BUILD', '-DZYCORE_STATIC_BUILD', f'-I{zydis}/include', f'-I{zydis}/dependencies/zycore/include', f'-I{zydis}/src', f'-I{REPO / runtime}',
             f'-ffile-prefix-map={REPO}/=', f'-ffile-prefix-map={work}/=']
    flags += ['-mcx16'] if target.startswith('x86_64') else []
    flags += [f'-I{REPO}/builder/windows', '-include', REPO / 'builder/windows/compat.h', '-D__USE_MINGW_ANSI_STDIO=1'] if windows else []
    decoder = [REPO / 'builder/generator-host.c', *sorted((zydis / 'src').glob('*.c')), *sorted((zydis / 'dependencies/zycore/src').rglob('*.c'))]
    cpu = [REPO / runtime / f'cpu/{n}.c' for n in CPU] + ([] if windows else [REPO / runtime / 'cpu/hostcall.S'])
    recomp = REPO / 'third_party/recompiler/tools/recomp'
    (root / 'builder/bin').mkdir()
    for name, sources in (('scan', ['-O2', recomp / 'scan.c', *decoder]), ('recompile', ['-O1', recomp / 'recompile.c', *decoder, *cpu])):
        subprocess.run([str(a) for a in (*flags, *sources, '-o', root / f'builder/bin/{name}{exe}')], check=True)
    # A library for unpack.py. On Linux it needs no other one, as Python's C library may be any.
    shared = {'w': ['-o', 'xts.dll'], 'm': ['-o', 'xts.dylib'], 'l': ['-nostdlib', '-ffreestanding', '-o', 'xts.so']}[system[0]]
    subprocess.run([str(zig), 'cc', '-target', target, '-O3', '-g0', '-s', '-shared', '-fPIC', '-fvisibility=hidden', '-fno-sanitize=undefined',
                    '-fno-stack-protector', str(REPO / 'builder/xts.c'), *shared], check=True, cwd=root / 'builder/bin')
    for extra in [*(root / 'builder/bin').glob('*.lib')]:
        extra.unlink()
    for extra in (root / 'builder/bin').glob('*.pdb'):
        extra.unlink()
    library = stage / f'library-{system}{exe}'
    subprocess.run([str(a) for a in (*flags, '-O2', REPO / 'switch2/tools/c-library.c', '-o', library)], check=True)
    subprocess.run([sys.executable, str(REPO / 'switch2/tools/check-no-game.py'), str(root), str(game), str(library)], check=True)

    tools = root / 'builder/tools'
    tools.mkdir()
    unpack(fetch(PYTHON.format(py_build), py_digest), tools)
    lib = tools / 'python' / ('Lib' if windows else 'lib/python3.12')
    unpack(pillow(wheel, wheel_digest), lib / 'site-packages')
    for name in ('test', 'idlelib', 'tkinter', 'turtledemo', 'ensurepip', 'lib2to3', 'pydoc_data', 'site-packages/pip'):
        shutil.rmtree(lib / name, ignore_errors=True)
    for path in ('tcl', 'include', 'share', 'lib/tcl8.6', 'lib/tk8.6', 'lib/tcl8', 'lib/itcl4.2.4', 'lib/thread2.8.9', 'libs', 'Scripts'):
        shutil.rmtree(tools / 'python' / path, ignore_errors=True)
    unpacked = stage / system / 'zig'
    unpack(fetch(ZIG.format(zig_file), zig_digest), unpacked)
    source = next(unpacked.iterdir())
    (tools / 'zig/lib').mkdir(parents=True)
    for name in (f'zig{exe}', 'LICENSE'):
        shutil.copy2(source / name, tools / 'zig' / name)
    for name in ('include', 'std', 'compiler_rt', 'compiler_rt.zig', 'c.zig', 'zig.h'):  # all that clang and lld for the console need
        a, b = source / 'lib' / name, tools / 'zig/lib' / name
        shutil.copytree(a, b) if a.is_dir() else shutil.copyfile(a, b)
    for name in ('cuda_wrappers', 'openmp_wrappers', 'ppc_wrappers', 'llvm_libc_wrappers'):
        shutil.rmtree(tools / 'zig/lib/include' / name, ignore_errors=True)

    files = [p for p in sorted(root.rglob('*')) if p.is_file() or p.is_symlink()]
    longest = max(len(str(p.relative_to(root.parent))) for p in files)
    ending = '.zip' if windows else '.tar.gz'
    package = out / f'{NAME}-{system}{ending}'
    part = stage / package.name
    if windows:
        with zipfile.ZipFile(part, 'w', zipfile.ZIP_DEFLATED, compresslevel=6) as z:
            for p in files:
                z.write(p, p.relative_to(root.parent))
    else:
        with tarfile.open(part, 'w:gz', compresslevel=6) as t:
            for p in files:
                info = t.gettarinfo(p, str(p.relative_to(root.parent)))
                info.uid = info.gid = 0
                info.uname = info.gname = ''
                if info.isreg():
                    with open(p, 'rb') as f:
                        t.addfile(info, f)
                else:
                    t.addfile(info)
    shutil.copyfile(part, package)
    print(f'{package.name}: {package.stat().st_size / 1e6:.0f} MB, {len(files)} files, longest path {longest}', flush=True)
with open(out / 'SHA256SUMS.txt', 'w', newline='\n') as f:
    for p in sorted(out.glob(f'{NAME}-*')):
        f.write(f'{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}\n')
