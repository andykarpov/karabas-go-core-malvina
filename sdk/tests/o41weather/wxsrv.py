"""О41 o41weather: a karabas.uk of its own for the weather in the emulator (127.0.0.1, until killed); prints its port.
GET /api/malvina/weather?l=..[&lat=..&lon=..]: MW1 (by IP: the place «Лукоморье», made up; a chosen one: no place line),
GET /api/malvina/place?l=..&q=..: MP1 with three made-up places (any q; "none": none). Each request kept as
"> PATH?QUERY" in argv[1]. The data: fixed, 2026-12-22 (the emulator's --rtc)."""
import http.server
import sys
from urllib.parse import urlsplit, parse_qs

LOG = open(sys.argv[1], 'w', buffering=1)
DAYS = [('2026-12-22', 73, -1.2, -6.0, 2.1), ('2026-12-23', 3, 0.3, -4.0, 0.0), ('2026-12-24', 2, 2.4, -3.1, 0.0),
        ('2026-12-25', 61, 4.0, 0.2, 5.0), ('2026-12-26', 0, 1.1, -8.0, 0.0), ('2026-12-27', 95, 6.0, 1.0, 8.0),
        ('2026-12-28', 3, 3.0, -1.0, 0.0)]


class H(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.0'

    def log_message(self, *a):
        pass

    def do_GET(self):
        LOG.write('> %s\n' % self.path)
        u = urlsplit(self.path)
        q = parse_qs(u.query)
        if u.path == '/api/malvina/weather':
            L = ['MW1 ok']
            if 'lat' not in q:
                L += ['place Лукоморье', 'src ip']
            else:
                L += ['src set']
            L += ['tz Etc/GMT-2', 'at 2026-12-22 18:00',
                  'now t=-3.4 feel=-8.1 code=3 day=0 hum=86 wind=4.2 dir=315 hpa=1003']
            for d, c, mx, mn, r in DAYS:
                L.append('day %s code=%d max=%.1f min=%.1f rain=%.1f wind=3.0 rise=07:55 set=15:57' % (d, c, mx, mn, r))
            body = '\n'.join(L) + '\n'
        elif u.path == '/api/malvina/place':
            body = 'MP1 ok\n'
            if q.get('q', [''])[0] != 'none':
                body += ('p\t12.3456\t65.4321\tEtc/GMT-2\tТридевятое царство\tСказочная обл., Страна\n'
                         'p\t13.1000\t66.2000\tEtc/GMT-2\tТридевятка\tЛесной край, Страна\n'
                         'p\t11.5000\t64.0000\tEtc/GMT-2\tТридевятово\tОзёрный р-н, Страна\n')
        else:
            self.send_error(404)
            return
        b = body.encode()
        self.send_response(200)
        self.send_header('Content-Type', 'text/plain; charset=utf-8')
        self.send_header('Content-Length', str(len(b)))
        self.end_headers()
        self.wfile.write(b)


s = http.server.ThreadingHTTPServer(('127.0.0.1', 0), H)
print(s.server_address[1], flush=True)
s.serve_forever()
