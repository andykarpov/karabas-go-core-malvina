#!/usr/bin/env python3
"""Н1.4 n1zifi: the PC's side. Prints "ports H G" (HTTP, Gopher) and serves until killed (on 127.0.0.1; argv[1] the
address, argv[2] the first port: the board's check). The emulator's ZiFi32 (src/emu/zifi32.c) speaks plain HTTP to
the port of an https:// URL as well (the TLS is the module's own).
HTTP/1.0 GET paths (the bytes: the pattern (i * 7 + (i >> 8)) & 255):
  /len/N    Content-Length N, N bytes;          /nolen/N  no Content-Length, N bytes, then the close;
  /cut/N    Content-Length N, N / 2 bytes, then the close;
  /404      404 Not Found;                      /302      302 to /len/10 (the firmware does not follow);
  /slow/N   Content-Length N, in 4 pieces 0.3 s apart.
Gopher: any selector -> "gopher <selector>\\r\\n.\\r\\n"."""
import socket
import sys
import threading
import time

HOST = sys.argv[1] if len(sys.argv) > 1 else '127.0.0.1'
PORT0 = int(sys.argv[2]) if len(sys.argv) > 2 else 0


def pattern(n):
    return bytes(((i * 7 + (i >> 8)) & 255) for i in range(n))


def http(c):
    with c:
        c.settimeout(20)
        q = b''
        while b'\r\n\r\n' not in q:
            d = c.recv(4096)
            if not d:
                return
            q += d
        path = q.split(b' ')[1].decode()
        part = path.split('/')
        n = int(part[2]) if len(part) > 2 and part[2].isdigit() else 0
        try:
            if path.startswith('/len/'):
                c.sendall(b'HTTP/1.0 200 OK\r\nContent-Length: %d\r\n\r\n' % n + pattern(n))
            elif path.startswith('/nolen/'):
                c.sendall(b'HTTP/1.0 200 OK\r\nContent-Type: application/octet-stream\r\n\r\n' + pattern(n))
            elif path.startswith('/cut/'):
                c.sendall(b'HTTP/1.0 200 OK\r\nContent-Length: %d\r\n\r\n' % n + pattern(n // 2))
            elif path.startswith('/slow/'):
                c.sendall(b'HTTP/1.0 200 OK\r\nContent-Length: %d\r\n\r\n' % n)
                b = pattern(n)
                for i in range(4):
                    time.sleep(0.3)
                    c.sendall(b[i * n // 4:(i + 1) * n // 4])
            elif path == '/302':
                c.sendall(b'HTTP/1.0 302 Found\r\nLocation: /len/10\r\nContent-Length: 0\r\n\r\n')
            else:
                c.sendall(b'HTTP/1.0 404 Not Found\r\nContent-Length: 9\r\n\r\nnot found')
        except OSError:
            pass


def gopher(c):
    with c:
        c.settimeout(20)
        q = b''
        while not q.endswith(b'\r\n'):
            d = c.recv(1024)
            if not d:
                return
            q += d
        c.sendall(b'gopher ' + q[:-2] + b'\r\n.\r\n')


def listener(fn, i):
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind((HOST, PORT0 + i if PORT0 else 0))
    s.listen(16)

    def loop():
        while True:
            c, _ = s.accept()
            threading.Thread(target=fn, args=(c,), daemon=True).start()
    threading.Thread(target=loop, daemon=True).start()
    return s.getsockname()[1]


ports = [listener(http, 0), listener(gopher, 1)]
print('ports', *ports, flush=True)
time.sleep(3600 if PORT0 else 600)
