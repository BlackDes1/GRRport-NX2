#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The builder's window: a page in the player's browser, served on this computer alone."""
import http.server, json, os, pathlib, platform, secrets, subprocess, sys, threading, time, webbrowser, zipfile

sys.dont_write_bytecode = True
import build

KEY = secrets.token_urlsafe(16)
PAGE = pathlib.Path(__file__).resolve().parent / 'ui/index.html'
LOGS = ('grrport-switch2-runtime.log', 'grrport-switch2-runtime-prev.log', 'switch/grrport/grrport-switch2-guest-stderr.log',
        'switch/grrport/grrport-switch2-guest-stderr-prev.log', 'switch/grrport/grrport-switch2-native-crash.log',
        'switch/grrport/grrport-switch2-native-crash-prev.log', 'switch/grrport/settings.txt')

lock = threading.Lock()
state = {'phase': 'idle', 'step': 0, 'share': 0.0, 'lines': [], 'error': '', 'out': '', 'began': 0.0, 'ended': 0.0, 'complete': True}
current = None
seen = time.time()


def places():
    """Where a player's folders and cards are, by a name for each."""
    home = pathlib.Path.home()
    found = [(n, home / n) for n in ('Downloads', 'Desktop', 'Documents')] + [('Home', home)]
    if os.name == 'nt':
        found += [(f'{c}:', pathlib.Path(f'{c}:\\')) for c in 'CDEFGHIJKLMNOPQRSTUVWXYZ']
    else:
        for base in (pathlib.Path('/Volumes'), pathlib.Path('/media') / home.name, pathlib.Path('/run/media') / home.name, pathlib.Path('/media'), pathlib.Path('/mnt')):
            try:
                found += [(p.name, p) for p in sorted(base.iterdir()) if p.is_dir()]
            except OSError:
                pass
        found.append(('/', pathlib.Path('/')))
    good = []
    for name, p in found:
        try:
            if p.is_dir():
                good.append({'name': name, 'path': str(p)})
        except OSError:  # an empty card reader
            pass
    return good


def look(path):
    """The folders and packages in a folder, for the page's own chooser: no system has the same one."""
    at = pathlib.Path(path).expanduser() if path else pathlib.Path.home()
    while not at.is_dir() and at != at.parent:
        at = at.parent
    folders, files = [], []
    try:
        for entry in os.scandir(at):
            try:
                if entry.name.startswith(('.', '$')):
                    continue
                if entry.is_dir():
                    folders.append(entry.name)
                elif entry.name.lower().endswith('.pkg') or entry.name == 'eboot.bin':
                    files.append(entry.name)
            except OSError:
                pass
    except OSError as error:
        return {'path': str(at), 'up': str(at.parent), 'folders': [], 'files': [], 'places': places(), 'error': f'This folder cannot be read: {error.strerror}'}
    return {'path': str(at), 'up': str(at.parent) if at != at.parent else '', 'places': places(), 'join': os.sep,
            'folders': sorted(folders, key=str.lower)[:2000], 'files': sorted(files, key=str.lower)}


def check(path):
    try:
        return {'path': str(build.find_game(path))}
    except build.Problem as problem:
        return {'error': str(problem)}


def start(game, out, game_files):
    global current
    with lock:
        if state['phase'] == 'running':
            return {}
        if not game or not out:
            return {'error': 'Choose your copy and an output folder first.'}
        state.update(phase='running', step=0, share=0.0, lines=[], error='', out='', began=time.time(), ended=0.0)

    def report(step, share, text):
        with lock:
            state.update(step=step, share=share)
            if text:
                state['lines'] = (state['lines'] + [text])[-200:]

    current = build.Build(game, out, build.default_work(), game_files=game_files, report=report)

    def run():
        try:
            made = current.run()
            end = {'phase': 'done', 'out': str(made), 'complete': current.complete}
        except build.Stopped:
            end = {'phase': 'idle'}
        except build.Problem as problem:
            end = {'phase': 'idle' if current.stop.is_set() else 'failed', 'error': str(problem)}
        except Exception as error:
            end = {'phase': 'failed', 'error': f'{type(error).__name__}: {error}'}
        with lock:
            state.update(end, ended=time.time())

    threading.Thread(target=run, daemon=True).start()
    return {}


def show(path):
    system = platform.system()
    if system == 'Windows':
        os.startfile(path)
    else:
        subprocess.Popen(['open' if system == 'Darwin' else 'xdg-open', path], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return {}


def report_file(card):
    """The port's logs from the SD card in one file for a bug report."""
    card = pathlib.Path(card).expanduser()
    found = [n for n in LOGS if (card / n).is_file()]
    if not found:
        return {'error': 'There are no logs of the port here. Choose the root of the SD card, after the game ran once.'}
    folder = pathlib.Path.home() / 'Desktop'
    to = (folder if folder.is_dir() else pathlib.Path.home()) / time.strftime('GRRport-report-%Y%m%d-%H%M%S.zip')
    with zipfile.ZipFile(to, 'w', zipfile.ZIP_DEFLATED) as z:
        for n in found:
            z.write(card / n, n.rsplit('/', 1)[-1])
    return {'path': str(to)}


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def send(self, code, kind, body):
        self.send_response(code)
        for name, value in (('Content-Type', kind), ('Content-Length', str(len(body))), ('Cache-Control', 'no-store'),
                            ('Content-Security-Policy', "default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; connect-src 'self'; img-src data:"),
                            ('Referrer-Policy', 'no-referrer')):
            self.send_header(name, value)
        self.end_headers()
        self.wfile.write(body)

    def allowed(self):
        """This page alone: not another site that guesses the port or points its name here."""
        global seen
        seen = time.time()
        return self.headers.get('Host') == f'127.0.0.1:{self.server.server_port}'

    def do_GET(self):
        if self.allowed() and self.path == f'/?{KEY}':
            return self.send(200, 'text/html; charset=utf-8', PAGE.read_bytes())
        self.send(404, 'text/plain', b'Start the builder again.')

    def do_POST(self):
        if not self.allowed() or not secrets.compare_digest(self.headers.get('X-Key', ''), KEY):
            return self.send(403, 'text/plain', b'')
        size = min(int(self.headers.get('Content-Length') or 0), 1 << 16)
        try:
            ask = json.loads(self.rfile.read(size) or b'{}')
            if self.path == '/state':
                with lock:
                    answer = {**state, 'now': time.time(), 'steps': build.Build.STEPS}
            elif self.path == '/look':
                answer = look(ask['path'])
            elif self.path == '/check':
                answer = check(ask['path'])
            elif self.path == '/start':
                answer = start(ask['game'], ask['out'], bool(ask['files']))
            elif self.path == '/stop':
                if current:
                    current.cancel()
                answer = {}
            elif self.path == '/show':
                answer = show(state['out']) if state['out'] else {}
            elif self.path == '/report':
                answer = report_file(ask['card'])
            else:
                return self.send(404, 'text/plain', b'')
        except (KeyError, ValueError, OSError) as error:
            answer = {'error': str(error)}
        self.send(200, 'application/json', json.dumps(answer).encode())


def main():
    server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
    server.daemon_threads = True
    threading.Thread(target=server.serve_forever, daemon=True).start()
    url = f'http://127.0.0.1:{server.server_port}/?{KEY}'
    print(f'GRRport builder: {url}\nIf no browser opens, open this address yourself. Close this window to stop the builder.', flush=True)
    if '--no-browser' not in sys.argv:
        webbrowser.open(url)
    try:
        # A page in the background asks once a minute.
        while state['phase'] == 'running' or time.time() - seen < 600:
            time.sleep(2)
    except KeyboardInterrupt:
        pass
    if current:
        current.cancel()


if __name__ == '__main__':
    main()
