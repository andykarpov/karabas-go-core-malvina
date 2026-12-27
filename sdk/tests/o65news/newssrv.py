#!/usr/bin/env python3
"""О65 o65news: an imitation of the FujiNews server with news made up here, over HTTP and over TLS (tests/n1tlsc/certs), and a control
port (../o46plasma/platosrv.py's: wait, count, keep). Never the live server.

  newssrv.py [LOG]              prints "ports HTTP TLS CONTROL"

/news.php: the lists, the articles; "keep mode X" changes the answers from then on: ok, drop (the connection closed without an
answer), hang (no answer), 500, error (the server's own "ERROR:"). The other paths: tests of the layer (fujihost.c).
Kept: "get PATH", "tls new" / "tls resumed" (a handshake)."""
import os
import socket
import ssl
import sys
import threading
import time
from urllib.parse import parse_qs, urlsplit

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '../o46plasma'))
import platosrv as P  # noqa: E402

CERTS = os.path.join(HERE, '../n1tlsc/certs')
HEADS = [
    ('2026-12-26 18:40:00', 'Village clock runs backwards for a week, nobody complains'),
    ('2026-12-26 15:12:00', 'Researchers teach an old plotter to draw snowflakes, and it refuses to draw the same one twice even when asked politely'),
    ('2026-12-26 09:05:00', 'Lighthouse museum opens its doors after a long repair'),
    ('2026-12-25 21:30:00', 'A robot librarian returns a book that was borrowed in 1974'),
    ('2026-12-25 14:22:00', 'Why the smallest railway in the valley keeps its paper tickets'),
    ('2026-12-24 19:48:00', 'Amateur astronomers count shooting stars from a rooftop garden and publish the full table for everybody to check'),
    ('2026-12-24 08:10:00', 'Bakery prints its recipes on punched cards'),
    ('2026-12-23 16:55:00', 'Floppy disks found in an attic turn out to hold a complete map of the town as it was forty years ago'),
    ('2026-12-23 11:03:00', 'Tide tables go online, sailors keep the almanac'),
    ('2026-12-22 20:17:00', 'School computer club builds a weather station from spare parts'),
    ('2026-12-22 07:45:00', 'Two trains meet at a station built for one'),
    ('2026-12-21 12:00:00', 'The shortest day of the year lasts exactly as long as planned'),
]
ART = [
    'The clock on the market square has been running backwards since Monday, and the people of the village have decided to leave it alone.',
    '"It is right twice a day, as before," says the keeper, who has looked after the mechanism for thirty years. "Only the order is different."',
    'WHAT HAPPENED',
    'A worn gear was put in the wrong way round during the winter cleaning. The spare one is on its way, but the snow has closed the mountain road.',
    'Until then the bakery opens by the church bell, the bus leaves when it is full, and visitors come to take pictures.',
    'So far:\t* the repair is planned for January;\t* the bell is not affected;\t* a second clock, at the station, shows the usual time.',
    'The council will vote next week on whether the clock should stay as it is. Early talks at the inn suggest a close result.',
]
LONG = [' '.join('Row %d of a long text about the smallest railway and its paper tickets.' % (i * 5 + k) for k in range(5)) for i in range(12)]


def mode():
    with P.lock:
        m = [x[5:] for x in P.kept if x.startswith('mode ')]
    return m[-1] if m else 'ok'


def feed(q):
    if 'a' in q:
        k = int(q['a'][0]) % 100
        if not 0 <= k < len(HEADS):
            return 'ERROR: no such article'
        body = ART if k == 0 else [] if k == 2 else LONG
        rows = int(q['ps'][0].split('x')[1])
        out = [HEADS[k][1], HEADS[k][0], 'example.org', '1/1'] + body
        return '\n'.join(out + [''] * (rows - len(out))) + '\n'
    names = 'top world business science technology health entertainment politics sports'.split()
    if q.get('c', [''])[0] not in names:
        return 'ERROR: invalid category: ' + q.get('c', [''])[0]
    t = names.index(q['c'][0])
    rows = ['%d|%s|%s' % (1000 + t * 100 + k, d, h) for k, (d, h) in enumerate(HEADS)][t:]
    rows[1], rows[2] = rows[2], rows[1]                          # not quite by the date
    rows.append('%d|2026-12-20 10:00:00|%s' % (1000 + t * 100 + 77, HEADS[t][1]))        # twice
    return '1/3\n' + '\n'.join(rows[:int(q['l'][0])]) + '\n'


def layer(path, host):
    """the answers for fujihost.c: bytes, or None"""
    text = b'first\r\nsecond\r\n'
    ok, big = b'HTTP/1.0 200 OK\r\n', b''.join(b'%06d\n' % i for i in range(3000))
    ch = b'HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n'
    return {
        '/len': ok + b'Content-Length: %d\r\n\r\n' % len(text) + text + b'more',
        '/end': ok + b'\r\n' + text,
        '/zero': ok + b'content-length: 0\r\n\r\n',
        '/chunk': ch + b'5;x=y\r\nfirst\r\n1\r\n\r\r\n7\r\n\nsecond\r\n2\r\n\r\n\r\n0\r\n\r\n',
        '/cutchunk': ch + b'5\r\nfirst\r\n9\r\nseco',
        '/short': ok + b'Content-Length: 40\r\n\r\n' + text,
        '/cr': ok + b'\r\n' + b'a\rb\r\nc\r',
        '/big': ok + b'Content-Length: %d\r\n\r\n' % len(big) + big,
        '/404': b'HTTP/1.0 404 Not Found\r\nContent-Length: 3\r\n\r\nno\n',
        '/500': b'HTTP/1.0 500 Oh\r\n\r\n',
        '/403': b'HTTP/1.0 403 No\r\n\r\n',
        '/move': b'HTTP/1.0 301 Moved\r\nLocation: /len\r\n\r\n',
        '/move2': b'HTTP/1.0 302 Found\r\nLocation: http://%s/move\r\n\r\n' % host,
        '/loop': b'HTTP/1.0 302 Found\r\nLocation: /loop\r\n\r\n',
        '/noise': b'SSH-2.0-nothing\r\n\r\n',
        '/empty': b'',
    }.get(path)


def serve(c, tls):
    try:
        if tls:
            c = ctx.wrap_socket(c, server_side=True)
            P.keep('tls resumed' if c.session_reused else 'tls new')
        f = c.makefile('rb')
        path = f.readline().split()[1].decode()
        host = b''
        for ln in f:
            if ln.lower().startswith(b'host:'):
                host = ln[5:].strip()
            if ln in (b'\r\n', b'\n'):
                break
        P.keep('get ' + path)
        u, m = urlsplit(path), mode()
        if u.path == '/news.php':
            while mode() == 'hang':
                time.sleep(0.1)
            if m == '500':
                c.sendall(b'HTTP/1.1 500 Internal Server Error\r\n\r\n')
            elif m not in ('drop', 'hang'):
                t = 'ERROR: made up' if m == 'error' else feed(parse_qs(u.query))
                c.sendall(b'HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nConnection: close\r\n\r\n' + t.encode())
        elif u.path in ('/slow', '/stuck'):
            c.sendall(b'HTTP/1.0 200 OK\r\nContent-Length: 6\r\n\r\nabc')
            time.sleep(0.5 if u.path == '/slow' else 4)
            c.sendall(b'def')
        else:
            c.sendall(layer(u.path, host))
        if tls:
            c = c.unwrap()
    except (OSError, ssl.SSLError, IndexError, TypeError):
        pass
    finally:
        try:
            c.shutdown(socket.SHUT_RDWR)                        # the file made of it holds it open
        except OSError:
            pass
        c.close()


def main():
    global ctx
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.maximum_version = ssl.TLSVersion.TLSv1_2
    ctx.options |= ssl.OP_NO_TICKET                             # as the live one: a session by its id
    ctx.load_cert_chain(os.path.join(CERTS, 'srv-rsa.pem'), os.path.join(CERTS, 'srv-rsa.key'))
    s = []
    for fn in (lambda c: serve(c, False), lambda c: serve(c, True), P.control):
        k = socket.socket()
        k.bind(('127.0.0.1', 0))
        k.listen(8)
        s.append(k)
        threading.Thread(target=P.accept, args=(k, fn), daemon=True).start()
    print('ports %d %d %d' % tuple(k.getsockname()[1] for k in s), flush=True)
    while True:
        time.sleep(60)


if __name__ == '__main__':
    main()
