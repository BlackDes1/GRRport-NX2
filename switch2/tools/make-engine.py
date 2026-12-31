#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Makes the builder's engine from a release build: everything of grr.nro but the recompiled game,
linked into one object, so that a player's PC needs no console SDK.
  make-engine.py WORK/nro-release WORK/target OUT_FOLDER"""
import pathlib, re, shlex, shutil, subprocess, sys

release, target, out = map(pathlib.Path, sys.argv[1:4])
lines = (release / 'link.txt').read_text().splitlines()
link = shlex.split(next(l for l in reversed(lines) if 'collect2' in l or '/ld ' in l))
game = {str(target / f'{m}.o') for m in ('eboot', 'libc', 'libSceFios2')}
assert game <= set(link), 'the link has no game objects'
tools = next(pathlib.Path(a) for a in link if a.endswith('collect2'))
prefix = shutil.which('aarch64-none-elf-ld', path=str(pathlib.Path(sys.argv[4]) / 'bin'))

partial, final, script, skip = [prefix, '-r'], [], None, False
args = iter(link[1:])
for a in args:
    if a in ('-plugin', '-o', '-Map', '-dynamic-linker'):
        next(args)
    elif a == '-T':
        script = next(args)
    elif a.startswith(('-plugin-opt', '-Map=', '--stub-group-size', '--sysroot')) or a in game:
        continue
    elif a.startswith(('-L', '-l', '--wrap', '--start-group', '--end-group', '--as-needed', '--no-as-needed',
                       '-EL', '-maarch64', '-m')) or not a.startswith('-'):
        partial.append(a)
        if a == '-m' or a == '-z':
            partial.append(next(args))
    elif a == '-z':
        final += [a, next(args)]
    else:
        final.append(a)
out.mkdir(parents=True, exist_ok=True)
# What the compiled game may call that the engine itself does not.
calls = 'memcpy memmove memset setjmp longjmp __divti3 __udivti3 __modti3 __umodti3 sin cos tan atan2 log2 log10 exp2 ' \
        'ldexp frexp fmod remainder sqrt fabs trunc floor ceil nearbyint truncf floorf ceilf nearbyintf'.split()
partial += [x for c in calls for x in ('-u', c)]
subprocess.run(partial + ['-o', str(out / 'engine.o')], check=True)
strip = prefix.replace('-ld', '-strip')
subprocess.run([strip, '--strip-debug', str(out / 'engine.o')], check=True)
# lld counts a thread's variables from a TLS segment, which GNU ld does without.
layout = pathlib.Path(script).read_text()
for a, b in ((r'(\n\tdyn +PT_DYNAMIC;)', r'\1\n\ttls    PT_TLS;'), (r'(\*\(\.tdata \.tdata\.\*.*?\} :data)', r'\1 :tls'),
             (r'(\*\(\.tcommon\).*?\} :data)', r'\1 :tls'),
             (r'(\.main\.tls ALIGN\([^\n]*\)) :', r'\1 (NOLOAD) :')):  # else it writes the zeros before it out
    layout, found = re.subn(a, b, layout, count=1, flags=re.S)
    assert found == 1, a
(out / 'switch.ld').write_text(layout)
(out / 'link.args').write_text('\n'.join(final) + '\n')
shutil.copyfile(release / 'grr.nacp', out / 'grr.nacp')
data = (out / 'engine.o').read_bytes()
print(f'engine.o: {len(data):,} bytes; final link: {final}; script {script}')
undefined = subprocess.run([prefix.replace('-ld', '-nm'), '-u', str(out / 'engine.o')], capture_output=True, text=True).stdout.split()
print('left for the game and the script:', [u for u in undefined if u != 'U'])
