#!/usr/bin/env python3
"""Н1.6 n16cmd: the PC's side. Prints "ports H S G L U" (HTTP, HTTPS, Gopher, line, UDP echo) and serves until
killed, on 127.0.0.1. HTTPS: tests/n1tlsc/certs/srv-rsa.pem (names test.malvina, localhost; CA ca-rsa).
HTTP(S)/1.0 GET paths (bytes: the pattern (i * 7 + (i >> 8)) & 255):
  /len/N   Content-Length N, N bytes;   /nolen/N  no Content-Length, N bytes, then the close;
  /cut/N   Content-Length N, N / 2 bytes, then the close;   /404  404 Not Found;
  /302     302 to /len/10;   /loop  302 to itself;   /slow/N  Content-Length N, in 20 pieces 0.5 s apart;
  /ua      the request's User-Agent line as the body (text).
Gopher: any selector -> "gopher <selector>\\r\\n.\\r\\n". Line: reads one line, answers "got <line>\\n", closes.
UDP: each datagram back with "u:" before it."""
import os
import socket
import ssl
import sys
import threading
import time

HOST = '127.0.0.1'
CERTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'n1tlsc', 'certs')


def pattern(n):
    return bytes(((i * 7 + (i >> 8)) & 255) for i in range(n))


def http(c):
    with c:
        c.settimeout(60)
        q = b''
        while b'\r\n\r\n' not in q:
            d = c.recv(4096)
            if not d:
                return
            q += d
        lines = q.split(b'\r\n')
        path = lines[0].split(b' ')[1].decode()
        ua = next((l for l in lines if l.lower().startswith(b'user-agent:')), b'')

        def send(code, body, length=True, head=b''):
            h = b'HTTP/1.0 %d X\r\n' % code + head
            if length:
                h += b'Content-Length: %d\r\n' % len(body)
            c.sendall(h + b'\r\n' + body)
        p = path.split('/')
        if path == '/302':
            send(302, b'', head=b'Location: /len/10\r\n')
        elif path == '/loop':
            send(302, b'', head=b'Location: /loop\r\n')
        elif path == '/ua':
            send(200, ua + b'\n')
        elif len(p) == 3 and p[1] in ('len', 'nolen', 'cut', 'slow') and p[2].isdigit():
            n = int(p[2])
            b = pattern(n)
            if p[1] == 'len':
                send(200, b)
            elif p[1] == 'nolen':
                send(200, b, length=False)
            elif p[1] == 'cut':
                c.sendall(b'HTTP/1.0 200 OK\r\nContent-Length: %d\r\n\r\n' % n + b[:n // 2])
            else:
                c.sendall(b'HTTP/1.0 200 OK\r\nContent-Length: %d\r\n\r\n' % n)
                k = (n + 19) // 20
                for i in range(0, n, k):
                    time.sleep(0.5)
                    c.sendall(b[i:i + k])
        else:
            send(404, b'no\n')
        if isinstance(c, ssl.SSLSocket):
            try:
                c.unwrap()
            except (OSError, ssl.SSLError):
                pass


def gopher(c):
    with c:
        c.settimeout(20)
        q = b''
        while not q.endswith(b'\r\n'):
            d = c.recv(256)
            if not d:
                return
            q += d
        c.sendall(b'gopher ' + q + b'.\r\n')


def line(c):
    with c:
        c.settimeout(20)
        q = b''
        while not q.endswith(b'\n'):
            d = c.recv(256)
            if not d:
                return
            q += d
        c.sendall(b'got ' + q)


ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctx.load_cert_chain(os.path.join(CERTS, 'srv-rsa.pem'), os.path.join(CERTS, 'srv-rsa.key'))
ctx.maximum_version = ssl.TLSVersion.TLSv1_2


def tls_http(c):
    try:
        c.settimeout(120)
        s = ctx.wrap_socket(c, server_side=True)
    except (OSError, ssl.SSLError):
        c.close()
        return
    http(s)


def quiet(f, c):
    try:
        f(c)
    except OSError:                     # the client went away (Ctrl+C, the mutants)
        pass


def serve(s, f):
    while True:
        c, _ = s.accept()
        threading.Thread(target=quiet, args=(f, c), daemon=True).start()


def tcp():
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind((HOST, 0))
    s.listen(8)
    return s


servers = [(tcp(), f) for f in (http, tls_http, gopher, line)]
for s, f in servers:
    threading.Thread(target=serve, args=(s, f), daemon=True).start()
u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
u.bind((HOST, 0))


def udp():
    while True:
        d, a = u.recvfrom(2048)
        u.sendto(b'u:' + d, a)


threading.Thread(target=udp, daemon=True).start()
print('ports', *[s.getsockname()[1] for s, _ in servers], u.getsockname()[1], flush=True)
time.sleep(int(sys.argv[1]) if len(sys.argv) > 1 else 900)
