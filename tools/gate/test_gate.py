#!/usr/bin/env python3
"""О59.2: gate.py alone, no Internet: whom it asks, what it leaves of a page. test_gate.py (exit 1: wrong)"""
import http.server
import socket
import sys
import threading

import gate

bad = n = 0


def check(what, got, want):
    global bad, n
    n += 1
    if got != want:
        bad += 1
        print('test_gate: %s: %r, not %r  WRONG' % (what, got, want))


def says(f, *a):
    try:
        f(*a)
        return 'ok'
    except gate.Gone as e:
        return str(e)


for h in ('127.0.0.1', '10.0.0.1', '192.168.1.1', '172.16.5.5', '169.254.169.254', '0.0.0.0', '[::1]', '[fe80::1]', '[fd00::1]', '[::ffff:127.0.0.1]', '100.64.0.1', '224.0.0.1', 'localhost'):
    check('private ' + h, says(gate.public, h, 80), 'private')
for h in ('2130706433', '127.1'):               # 127.0.0.1 in odd clothes; Windows knows no such names
    check('private ' + h, says(gate.public, h, 80) in ('private', 'host'), True)
for h in ('1.1.1.1', '[2606:4700:4700::1111]'):
    check('public ' + h, says(gate.public, h, 80), 'ok')
for u in ('file:///etc/passwd', 'ftp://example.org/', 'http://', 'javascript:1'):
    check(u, says(gate.split, u), 'host')


class Home(http.server.BaseHTTPRequestHandler):
    asked = []

    def do_GET(self):
        Home.asked.append(self.path)
        self.send_response(302 if self.path == '/out' else 200)
        if self.path == '/out':
            self.send_header('Location', 'http://localhost:%d/secret' % home.server_address[1])
        self.end_headers()

    def log_message(self, *a):
        pass


home = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Home)
threading.Thread(target=home.serve_forever, daemon=True).start()
port = home.server_address[1]

real = gate.public                      # a "public" server for one name, that sends on to a private address
gate.public = lambda host, p: (socket.AF_INET, ('127.0.0.1', port)) if host == 'out.example' else real(host, p)
check('a redirect to a private address', says(gate.fetch, 'http://out.example/out', 1000, '*/*'), 'private')
check('the redirect was asked, no more', Home.asked, ['/out'])
gate.public = real

f = gate.Filter()                       # what Chrome asks
f.start()
for ask in ('GET http://127.0.0.1:%d/x HTTP/1.1\r\nHost: a\r\n\r\n' % port, 'CONNECT localhost:%d HTTP/1.1\r\n\r\n' % port):
    s = socket.create_connection(('127.0.0.1', f.port), 5)
    s.sendall(ask.encode())
    check(ask.split(' ')[0] + ' by the filter', s.recv(100).split(b' ')[1], b'403')
    s.close()
check('nothing private asked', Home.asked, ['/out'])

T = 'Здесь довольно длинный абзац о старых машинах, чтобы страница была похожа на статью. ' * 3
out, _ = gate.small('http://a.example/x/', ('<title>Т</title><body><nav><a href="/m">Раздел</a></nav><button>Меню</button>'
    '<form action=in><input name=u><input type=PassWord name=p></form><form action=find><input name=q><button>Найти</button></form>'
    '<div class=cookie-banner>Мы любим cookie</div><script>zzz</script><p onclick=e()>%s<a href="b">один</a><a href="javascript:e()">два</a><a href="/c">три</a><p style="display: none">тайно'
    '<p>ИИ‑сервис <img src=p.png width=1 height=1><img src=q.png width=640 height=480>%s' % (T, ''.join('<p>%d. %s' % (i, T) for i in range(300)))).encode(), 'utf-8', 'ru', 'gate:1', True)
a = out[0]
for what, s, want in (('a password form', 'name="u"', 0), ('a search form', '<form action="http://a.example/x/find">', 1), ('a loose button', 'Меню<', 0), ('cookies', 'cookie', 0), ('a script', 'zzz', 0),
                      ('a handler', 'onclick', 0), ('a script link', 'javascript', 0), ('hidden', 'тайно', 0), ('a link made whole', '<a href="http://a.example/x/b">один</a>два<a href="http://a.example/c">три</a>', 1),
                      ('the site menu', '<h3>Меню сайта</h3><ul><li><a href="http://a.example/m">Раздел</a></ul>', 1), ('a plain hyphen', 'ИИ-сервис', 1), ('a counter', 'p.png', 0),
                      ('a picture', '<img src="http://gate:1/i?u=http%3A%2F%2Fa.example%2Fx%2Fq.png" width=320 height=240', 1)):
    check(what, a.count(s), want)
check('parts', len(out) > 2 and all(len(x.encode()) < gate.PART + 3000 for x in out), True)
check('each paragraph once', sum(x.count('<p>%d. ' % i) for i in range(300) for x in out), 300)
check('the next part', 'Дальше: часть 2 из %d' % len(out) in a and 'p=2">' in a and 'Дальше' not in out[-1], True)
# О59.3: the pictures: what goes out twice, what is taken back
import os
import struct
import time
import zlib

import tiles

space = {}
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'sdk', 'tests', 'o37burrow', 'pages.py'), encoding='utf-8') as src:
    exec(src.read(), space)
space['Page'].say = lambda self, what: None
box = tiles.Tiles(space['Pages'])


def ask(**q):
    """(flags, the rows' slots, the slots sent, the whole head)"""
    b = box.answer({k: str(v) for k, v in {'w': 726, 'h': 454, **q}.items()}, 'ru')
    if b is None:
        return None
    i, r = 4, []
    while struct.unpack('>I', b[i:i + 4])[0]:
        z, raw = struct.unpack('>IH', b[i:i + 6])
        r.append(zlib.decompress(b[i + 6:i + 6 + z]))
        check('the length told', len(r[-1]), raw)
        i += 6 + z
    h = struct.unpack('>IHHIHIHHHH', r[0][:26])
    return h[2], struct.unpack('>%dH' % (h[7] * h[8]), r[0][26:26 + 2 * h[7] * h[8]]), [struct.unpack('>H', x[:2])[0] for x in r[1:]], h


check('no session', ask(k=1, s=5), None)
one = ask(k=1, u='http://a.example/app')
s = one[3][0]
check('a page: forget all, another page', one[0], 3)
check('each tile once', sorted(set(one[1])), sorted(x + 1 for x in one[2]))
check('fewer tiles than places', len(one[2]) < len(one[1]), True)
two = ask(k=2, s=s, a=1)
check('the same screen: nothing sent', (two[0], two[1], two[2]), (0, one[1], []))
low = ask(k=3, s=s, a=2, y=454)
again = ask(k=4, s=s, a=2, y=454)               # the answer 3 did not come
check('an answer lost: its tiles again', (len(again[2]), again[2] != []), (len(low[2]), True))
check('a tile that came is not sent again', set(again[2]) & set(one[2]), set())
check('a question given up comes late', ask(k=3, s=s, a=1), None)
check('and spoils nothing', ask(k=5, s=s, a=4, y=454)[2], [])
let_go = ask(k=6, s=s, a=5, r=1)
check('the machine has let them go', (let_go[0], len(let_go[2])), (1, len(one[2])))
more = ask(k=7, s=s, a=5, y=454)                # "forget" itself was lost: said again
check('"forget all" lost: again', (more[0], len(more[2]) >= len(low[2])), (1, True))
check('confirmed: no more', ask(k=8, s=s, a=7, y=454)[0], 0)
ask(k=9, s=s, a=8)
p = ask(k=10, s=s, a=9, c='300,30')
check('a press: only what changed', (p[0], 0 < len(p[2]) < 6), (0, True))
at = ask(k=11, s=s, a=10, c='150,30')
check('a link to a place on the page', (at[0], at[3][3]), (4, 1000))
go = ask(k=12, s=s, a=11, c='30,30')
check('another page', (go[0], go[3][5]), (2, 600))
held = ask(k=13, s=s, a=12)
held = held[1][0] - 1
x = ask(k=14, s=s, a=13, x='%s%s' % ('0123456789abcdefghijklmnopqrstuvwxyz'[held // 36], '0123456789abcdefghijklmnopqrstuvwxyz'[held % 36]))
check('a tile the machine let go: it alone again', (x[0], len(x[2])), (0, 1))
check('junk for the slots: nothing', ask(k=15, s=s, a=14, x='0-zzz')[:1], (0,))
space['Page'].info = lambda self, old=space['Page'].info: {**old(self), 'nav': 7}
check('the page went on by itself: another page', ask(k=16, s=s, a=15)[0], 2)
check('once', ask(k=17, s=s, a=16)[0], 0)
space['Page'].covered = lambda self, x, y: True
under = ask(k=18, s=s, a=17, y=200, c='30,30')
check('a window over the page, not in the picture: shown, not pressed', (under[0], under[3][3], under[3][5]), (4, 0, go[3][5]))
space['Page'].covered = lambda self, x, y: False
tiles.SLOTS = 26                                # a small store: full, all forgotten
f1 = ask(k=1, u='http://a.example/app')
f2 = ask(k=2, s=f1[3][0], a=1, y=454)
f3 = ask(k=3, s=f1[3][0], a=2, y=1000)
check('no room: forget all', (f1[0], f3[0] & 1 or f2[0] & 1), (3, 1))
check('no slot past the store', max(f1[2] + f2[2] + f3[2]) < 26, True)
for k in range(5):
    ask(k=1, u='http://a.example/two')
check('four sessions at most', (len(box.all), ask(k=99, s=s)), (4, None))
last = max(box.all)
tiles.IDLE = 0
time.sleep(0.01)
check('a session left alone: gone', ask(k=100, s=last), None)
check('the last one: the browser too', (len(box.all), box.browser), (0, None))
from PIL import Image
im = Image.new('RGB', (128, 128))
im.putdata([(x, y, (x * y) % 256) for y in range(128) for x in range(128)])
check('a photograph: 256 colours', struct.unpack('>HHH', tiles.tile(im)[:6]), (128, 128, 256))
check('a drawing: its own colours', struct.unpack('>HHH', tiles.tile(Image.new('RGB', (86, 20), (1, 2, 3)))[:6]), (86, 20, 1))
print('test_gate: %d checks, %d WRONG' % (n, bad))
sys.exit(bad != 0)
