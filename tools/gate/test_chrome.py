#!/usr/bin/env python3
"""О60: the gateway with a living browser, no Internet: test_chrome.py [the gateway's program] (exit 1: wrong). ~10 s
On each system: by gate.py, and by the ready program PyInstaller makes of it."""
import http.server
import os
import struct
import subprocess
import sys
import threading
import time
import urllib.parse
import urllib.request
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
bad = n = 0
PAGE = '''<!DOCTYPE html><meta charset=utf-8><title>Страница</title><body style="margin:0;height:3000px;background:#246">
<a href="/two" style="position:absolute;left:20px;top:20px;width:200px;height:60px;background:#fc8">Дальше</a><div id=d style="padding-top:120px"></div>
<script>document.getElementById('d').innerHTML='<p>'+'Этот текст написал скрипт. '.repeat(40)</script>'''


def check(what, got, want):
    global bad, n
    n += 1
    if got != want:
        bad += 1
        print('test_chrome: %s: %r, not %r  WRONG' % (what, got, want), flush=True)


class Site(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        b = (PAGE if self.path == '/' else '<title>Вторая</title><p>Вторая страница').encode()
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
run = [os.path.abspath(sys.argv[1])] if len(sys.argv) > 1 else [sys.executable, '-u', os.path.join(HERE, 'gate.py')]
g = subprocess.Popen(run + ['--port', '0', '--bind', '127.0.0.1', '--allow-private'], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env={**os.environ, 'PYTHONUNBUFFERED': '1'})
said = []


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


try:
    first = g.stdout.readline().decode(errors='replace').strip()
    print(first, flush=True)
    port = int(first.split('port ')[1].split(',')[0])
    threading.Thread(target=lambda: [said.append(x) for x in g.stdout], daemon=True).start()
    check('it is there', ask('/v'), b'GATE 2 pictures')
    t = ask('/t', u=at, l='ru').decode()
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
except Exception as e:
    check('all went', repr(e), 'ok')
finally:
    g.terminate()
    try:
        g.wait(15)
    except subprocess.TimeoutExpired:
        g.kill()
if bad:
    time.sleep(0.3)
    print(b''.join(said).decode(errors='replace'))
print('test_chrome: %d checks, %d WRONG' % (n, bad))
sys.exit(bad != 0)
