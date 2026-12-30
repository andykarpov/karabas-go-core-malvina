#!/usr/bin/env python3
"""О60: the gateway with a living browser, no Internet: test_chrome.py [app.py, or the ready program] (exit 1: wrong). ~10 s
Alone: gate.py. With a program: its page too: who may see it, "start with the computer", a second start, "stop"."""
import http.server
import json
import os
import re
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
bad = n = 0
PAGE = '''<!DOCTYPE html><meta charset=utf-8><title>Страница</title><body style="margin:0;height:3000px;background:#246">
<a href="/two" style="position:absolute;left:20px;top:20px;width:200px;height:60px;background:#fc8">Дальше</a><div id=d style="padding-top:120px"></div>
<script>document.getElementById('d').innerHTML='<p>'+'Этот текст написал скрипт. '.repeat(40)</script>'''

COOKIES = '''<title>Окно</title><body style="margin:0;height:3000px"><a href="/two" style="position:absolute;left:20px;top:700px;width:200px;height:60px">Дальше</a>
<input autofocus style="position:absolute;top:900px"><div style="position:fixed;inset:0;background:#0008"><div>Согласны?</div></div>'''


def check(what, got, want):
    global bad, n
    n += 1
    if got != want:
        bad += 1
        print('test_chrome: %s: %r, not %r  WRONG' % (what, got, want), flush=True)


class Site(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        b = (PAGE if self.path == '/' else COOKIES if self.path == '/cookies' else '<title>Вторая</title><p>Вторая страница').encode()
        self.send_response(200)
        self.send_header('Content-Type', 'text/html; charset=utf-8')
        self.send_header('Content-Length', str(len(b)))
        self.end_headers()
        self.wfile.write(b)

    def log_message(self, *a):
        pass


site = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Site)
threading.Thread(target=site.serve_forever, daemon=True).start()
at = 'http://127.0.0.1:%d/' % site.server_address[1]
app = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else None
run = [app or os.path.join(HERE, 'gate.py')]
if run[0].endswith('.py'):
    run = [sys.executable, '-u', '-B'] + run
with socket.socket() as s:
    s.bind(('127.0.0.1', 0))
    port = s.getsockname()[1]
home = tempfile.TemporaryDirectory(ignore_cleanup_errors=True)      # what "start with the computer" writes goes there (Windows: the registry)
env = {**os.environ, 'PYTHONUNBUFFERED': '1', 'HOME': home.name}
env.pop('XDG_CONFIG_HOME', None)
env.update(O72_STATE='key', APPDATA=home.name)
run += ['--port', str(port), '--bind', '127.0.0.1', '--allow-private'] + (['--background', '--telegram', os.path.join(HERE, '..', '..', 'sdk', 'tests', 'o72telega', 'fake.py')] if app else ['--chrome', os.environ['GATE_BROWSER']] if os.environ.get('GATE_BROWSER') else [])
out = open(os.path.join(home.name, 'said.txt'), 'wb')
g = subprocess.Popen(run, stdout=out, stderr=subprocess.STDOUT, env=env)


def ask(path, **q):
    t = time.time()
    b = urllib.request.urlopen('http://127.0.0.1:%d%s?%s' % (port, path, urllib.parse.urlencode(q)), timeout=70).read()
    print('%s %d bytes, %.1f s' % (path, len(b), time.time() - t), flush=True)
    return b


def tiles(b):
    """(session, flags, the page's height, the title, tiles sent, the colours seen in the first one)"""
    if b[:4] != b'MVT1':
        return b[:60]
    i, r = 4, []
    while struct.unpack('>I', b[i:i + 4])[0]:
        z = struct.unpack('>I', b[i:i + 4])[0]
        r.append(zlib.decompress(b[i + 6:i + 6 + z]))
        i += 6 + z
    h = struct.unpack('>IHHIHIHHHH', r[0][:26])
    j = 26 + 2 * h[7] * h[8]
    k = struct.unpack('>H', r[0][j:j + 2])[0]
    c = struct.unpack('>H', r[1][6:8])[0] if len(r) > 1 else 0
    return h[0], h[2], h[5], r[0][j + 2:j + 2 + k].decode(), len(r) - 1, struct.unpack('>%dH' % c, r[1][8:8 + 2 * c]) if c else ()


def own(path, method='GET', body=None, **h):
    """the program's page: (status, the text)"""
    r = urllib.request.Request('http://127.0.0.1:%d%s' % (port, path), body, method=method, headers={k.replace('_', '-'): v for k, v in h.items()})
    try:
        with urllib.request.urlopen(r, timeout=20) as a:
            return a.status, a.read().decode()
    except urllib.error.HTTPError as e:
        return e.code, ''


try:
    for i in range(300):                        # the first start of a ready program unpacks it
        try:
            ask('/v')
            break
        except OSError:
            time.sleep(0.2)
    check('it is there', ask('/v'), b'GATE 2 pictures')
    for _ in range(3):                          # a cold browser on a slow computer may be late with the scripts
        t = ask('/t', u=at, l='ru').decode()
        if 'скрипт' in t:
            break
    check('text the scripts made', 'Этот текст написал скрипт' in t, True)
    p = tiles(ask('/p', u=at, l='ru', k=1, a=0, y=0, w=726, h=454))
    check('a page as a picture', (p[1:4], p[4] > 0) if len(p) == 6 else p, ((3, 3000, 'Страница'), True))
    check('its own colours', {0xFE31 & 0xFFFF, (0x22 >> 3) << 11 | (0x44 >> 2) << 5 | 0x66 >> 3} & set(p[5]) != set(), True)
    q = tiles(ask('/p', s=p[0], k=2, a=1, y=0, w=726, h=454))
    check('the same screen: nothing sent', q[4], 0)
    q = tiles(ask('/p', s=p[0], k=3, a=2, y=0, w=726, h=454, z=90))
    check('a zoom', (q[1], q[4] > 0), (0, True))
    q = tiles(ask('/p', s=p[0], k=4, a=3, y=0, w=726, h=454, c='60,40'))
    check('a press opens the link', (q[1] & 2, q[3]), (2, 'Вторая'))
    q = ask('/p', s=p[0], k=5, a=4, y=0, w=726, h=454, u=at + 'cookies')
    check('a site that goes to its field: its top all the same', struct.unpack('>I', zlib.decompressobj().decompress(q[10:])[8:12])[0], 0)
    q = tiles(ask('/p', s=p[0], k=6, a=5, y=600, w=726, h=454, c='60,720'))
    check('a window over the page: shown, not what is under it', (q[1], q[3]), (4, 'Окно'))
    if app:
        st, b = own('/', Accept_Language='ru-RU,ru;q=0.9')
        word = (re.search("'X-Gate':'([0-9a-f]{32})'", b) or [0, ''])[1]
        check('its page', (st, 'Шлюз Malvina' in b, 'Ещё не обращалась' in b, 'id="auto"' in b), (200, True, True, True))
        check('in English', 'The Malvina gateway' in own('/', Accept_Language='de')[1], True)
        check('by a name of another', own('/', Host='evil.example:%d' % port)[0], 403)
        check('to press without the word', (own('/stop', 'POST')[0], own('/auto?on', 'POST', X_Gate='0' * 32)[0]), (403, 403))
        check('start with the computer', [' checked' in own(p, 'POST', X_Gate=word)[1] for p in ('/auto?on', '/auto?off')], [True, False])
        check('nothing left of it', [f for _, _, fs in os.walk(home.name) for f in fs if 'gate' in f and f.endswith(('.desktop', '.plist'))], [])
        # О72: signing in to Telegram, a step at a time (the made-up one)
        def tel(what, **v):
            return own('/telegram?' + what, 'POST', json.dumps(v).encode(), X_Gate=word)[1]

        def at_step(b):
            return re.findall('<input name="([a-z]+)"', b)

        check('Telegram: without the word', own('/telegram?pair', 'POST', b'{}', X_Gate='0' * 32)[0], 403)
        check('the key first', at_step(own('/page')[1]), ['id', 'hash'])
        b = tel('key', id='12', hash='x')
        check('not a key', ('This key is not right' in b, at_step(b)), (True, ['id', 'hash']))
        check('a key: the number', at_step(tel('key', id=' 1234567 ', hash='0123456789ABCDEF' * 2)), ['phone'])
        check('a wrong number', 'does not know this number' in tel('phone', phone='12'), True)
        check('too many tries', 'asks to wait: 24 h' in tel('phone', phone='+000'), True)
        check('the code', at_step(tel('phone', phone='+48 (600) 700-800')), ['code'])
        check('a step not asked for', at_step(tel('password', password='one two')), ['code'])
        check('a wrong code', 'The code is wrong' in tel('code', code='11111'), True)
        b = tel('code', code='00000')
        check('an old code: the number again', ('The code is over' in b, at_step(b)), (True, ['phone']))
        check('back', at_step(tel('phone', phone='+48600700800') and tel('back')), ['phone'])
        tel('phone', phone='+48600700800')
        check('the password', at_step(tel('code', code='123 45')), ['password'])
        check('a wrong password', 'The password is wrong' in tel('password', password='onetwo'), True)
        b = tel('password', password='one two')
        check('signed in', ('Signed in' in b, at_step(b), 'class="code"' in b), (True, [], False))
        code = (re.search('class="code">([0-9 ]{9})<', tel('pair')) or [0, ''])[1]
        check('the code stays on the page', code in own('/page')[1] and code != '', True)
        key = ask('/g/pair', c=code, w='Malvina').decode().split()[-1]
        check('the machine asks', ask('/g/s', k=key, a=0)[:6], b'TG ok ')
        b = own('/page')[1]
        check('a code used is shown no more', ('Connected machines: 1' in b, code in b), (True, False))
        check('disconnected', ('Connected machines' in tel('forget'), ask('/g/s', k=key, a=0).strip()), (False, b'TG token'))
        check('signed out', at_step(tel('leave')), ['phone'])
        out.flush()
        with open(out.name, encoding='utf-8', errors='replace') as f:
            said = f.read()
        check('nothing of it in what it says', [x for x in ('600700800', '12345', 'one two', key, code, '0123456789') if x in said], [])
        check('a second start goes away', subprocess.run(run, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=env, timeout=60).returncode, 0)
        check('stop', own('/stop', 'POST', X_Gate=word)[0], 200)
        try:
            check('it ended', g.wait(20), 0)
        except subprocess.TimeoutExpired:
            check('it ended', 'no', 0)
        # as people start it, without the made-up Telegram: a ready program must have Telethon inside. Not signed in: it connects to nothing
        try:
            import telethon     # noqa: F401
            has = True
        except ImportError:
            has = not app.endswith('.py')
        i = run.index('--telegram')
        env['HOME'] = env['APPDATA'] = os.path.join(home.name, 'new')
        os.mkdir(env['HOME'])
        g = subprocess.Popen(run[:i] + run[i + 2:], stdout=out, stderr=subprocess.STDOUT, env=env)
        for i in range(300):
            try:
                ask('/v')
                break
            except OSError:
                time.sleep(0.2)
        check('Telegram itself: %s' % ('there' if has else 'no Telethon'), ask('/g/v'), b'TG 1 key\n' if has else b'TG 1 off\n')
        check('the page says so', (at_step(own('/page')[1]), 'Telethon' in own('/page')[1]), (['id', 'hash'], False) if has else ([], True))
except Exception as e:
    check('all went', repr(e), 'ok')
finally:
    if g.poll() is None:
        if os.name == 'nt':
            subprocess.run(['taskkill', '/F', '/T', '/PID', str(g.pid)], stdout=subprocess.DEVNULL)
        g.terminate()
        try:
            g.wait(15)
        except subprocess.TimeoutExpired:
            g.kill()
    out.close()
if bad:
    with open(out.name, encoding='utf-8', errors='replace') as f:
        print(f.read()[-3000:])
print('test_chrome: %d checks, %d WRONG' % (n, bad))
sys.exit(bad != 0)
