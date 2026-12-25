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


for h in ('127.0.0.1', '10.0.0.1', '192.168.1.1', '172.16.5.5', '169.254.169.254', '0.0.0.0', '[::1]', '[fe80::1]', '[fd00::1]', '[::ffff:127.0.0.1]', '100.64.0.1', '224.0.0.1', 'localhost', '2130706433', '127.1'):
    check('private ' + h, says(gate.public, h, 80), 'private')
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
print('test_gate: %d checks, %d WRONG' % (n, bad))
sys.exit(bad != 0)
