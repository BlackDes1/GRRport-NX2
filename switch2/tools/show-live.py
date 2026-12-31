"""Shows the end of a live-samples.py file: show-live.py out.bin symbols.txt [ms] [thread]"""
import bisect, struct, sys
data = open(sys.argv[1], 'rb').read()
ms = float(sys.argv[3]) if len(sys.argv) > 3 else 5
only = int(sys.argv[4]) if len(sys.argv) > 4 else None
syms = sorted((int(p[0], 16), p[2]) for p in (l.split() for l in open(sys.argv[2])) if len(p) == 3 and p[1] in 'tTwW')
keys = [a for a, _ in syms]
def name(off):
    if off == 0xffffffff: return 'outside'
    i = bisect.bisect_right(keys, off) - 1
    return f'{syms[i][1]}+{off - keys[i]:#x}'
packets, at = [], 0
while at < len(data):
    n, = struct.unpack_from('<I', data, at); packets.append(data[at + 4:at + 4 + n]); at += 4 + n
end = max(struct.unpack_from('<IIQ', p)[2] for p in packets[-50:]) # both kinds of packet have the tick at 8
for p in packets:
    if p[:4] == b'EVNT':
        _, slot, tick, target, back, rdi, rsi, rsp, label = struct.unpack_from('<4sI6Q16s', p)
        words = struct.unpack_from('<60Q', p, 72)
        if (end - tick) / 31250 <= ms and only is None:
            text = lambda ws: ''.join(chr(c) if 32 <= c < 127 else '.' for c in struct.pack(f'<{len(ws)}Q', *ws))
            print(f"{(tick - end) / 31250:8.2f}ms CALL slot={slot} {label.split(bytes(1))[0].decode('latin1')} {name(target)} from={back:#x} rdi={rdi:#x} rsi={rsi:#x} |",
                  ' < '.join(f'{w & 0xffffffff:x}' for w in words[12:] if w >> 63), '| rdi:', text(words[:6]), '| rsi:', text(words[6:12]))
        continue
    seq, count, tick = struct.unpack_from('<IIQ', p)
    if (end - tick) / 31250 > ms: continue
    for i in range(count):
        t = struct.unpack_from('<16I', p, 16 + 64 * i)
        if only is not None and t[0] != only: continue
        print(f'{(tick - end) / 31250:8.2f}ms #{seq} thread={t[0]} {name(t[1])} lr={name(t[2])} | ' + ' < '.join(name(h) for h in t[4:] if h))
