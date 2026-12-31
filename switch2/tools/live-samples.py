"""Receives the live thread samples: live-samples.py ip seconds out.bin
Keeps the last 150000 packets and exits 3 once a running stream has been silent for 4 seconds."""
import collections, socket, struct, sys, time
ip, seconds, path = sys.argv[1], float(sys.argv[2]), sys.argv[3]
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.settimeout(0.5)
s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4 << 20)
keep, end, last, hello, total = collections.deque(maxlen=150000), time.time() + seconds, None, 0, 0
while time.time() < end:
    now = time.time()
    if now - hello > 1:
        s.sendto(b'hello', (ip, 2830)); hello = now
    try:
        keep.append(s.recv(2048)); last = now; total += 1
    except (socket.timeout, ConnectionError):
        if last and now - last > 4: break
silent = last is not None and time.time() - last > 4
with open(path, 'wb') as f:
    for p in keep: f.write(struct.pack('<I', len(p)) + p)
print('packets', total, 'silent' if silent else 'no stream' if last is None else 'still running')
sys.exit(3 if silent else 0)
