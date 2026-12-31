"""Shows the last thread samples before a crash: samples.py samples.bin symbols.txt [ticks] [slot]
symbols.txt is `nm -n grr.elf`, from the same build (build/symbols.txt)."""
import bisect, struct, sys
data = open(sys.argv[1], 'rb').read()
ticks = int(sys.argv[3]) if len(sys.argv) > 3 else 5
only = int(sys.argv[4]) if len(sys.argv) > 4 else None
syms = sorted((int(p[0], 16), p[2]) for p in (l.split() for l in open(sys.argv[2])) if len(p) == 3 and p[1] in 'tTwW')
keys = [a for a, _ in syms]
def name(off):
    i = bisect.bisect_right(keys, off) - 1
    return f'{syms[i][1]}+{off - keys[i]:#x}' if i >= 0 else hex(off)
recs = [r for r in struct.iter_unpack('<II5Q29Q27Q2Q', data) if r[0] and r[1] <= 64 and r[62 + 1] == 0x8000000]  # the rest is old SD card data
last = max(r[0] for r in recs)
for r in sorted(recs):
    if r[0] <= last - ticks or (only and r[1] != only): continue
    tick, sp, pc, lr, fp = r[2:7]; x = r[7:36]; hits = r[36:63]; base, guest = r[63:]
    print(f'#{r[0]} slot={r[1]} t={tick / 31250:.2f}ms pc={name(pc - base)} lr={name(lr - base)} sp={sp:#x} guest={guest:#x}')
    print('   x:', ' '.join(f'{v:x}' for v in x))
    print('   stack:', ' < '.join(name(h) for h in hits if h))
