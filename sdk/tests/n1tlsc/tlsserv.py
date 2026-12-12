#!/usr/bin/env python3
"""Н1.3 n1tlsc: TLS 1.2 servers on this PC for the emulator's ESP8266 (its links are this PC's sockets).
Prints one line "ports RSA EC EXPIRED UNTRUSTED PEM GARBAGE" when all listen.
  RSA, EC, EXPIRED, UNTRUSTED, PEM: TLS servers with certs/srv-*.pem; after the handshake, lines:
    "ECHO n\\n" + n bytes -> the n bytes back; "BIG n\\n" -> n bytes i*7+(i>>8); "CUT\\n" -> the TCP socket closed
    without close_notify; "BYE\\n" -> close_notify, then closed; "QUIT\\n" -> close_notify and closed at once.
  GARBAGE: not TLS: answers anything with 200 bytes of text and closes.
Each server keeps its session cache (the client resumes by session ID). Ends after 600 s (run.sh kills it).
  tlsserv.py [HOST [PORT0]]: listen on HOST (127.0.0.1), on PORT0, PORT0 + 1 .. (any free one when not given):
  the board (tests/n1board/tlscheck -k) needs "0.0.0.0 47110"."""
import os, socket, ssl, sys, threading, time

D = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'certs')

def pat(i): return (i * 7 + (i >> 8)) & 255

def readline(s):
    b = b''
    while not b.endswith(b'\n'):
        c = s.recv(1)
        if not c: return None
        b += c
    return b.decode().strip()

def readn(s, n):
    b = b''
    while len(b) < n:
        c = s.recv(n - len(b))
        if not c: break
        b += c
    return b

def serve_tls(conn, ctx):
    try:
        s = ctx.wrap_socket(conn, server_side=True)
    except (ssl.SSLError, OSError):
        conn.close(); return
    try:
        while True:
            l = readline(s)
            if l is None: break
            w = l.split()
            if w[0] == 'ECHO':
                s.sendall(readn(s, int(w[1])))
            elif w[0] == 'BIG':
                n = int(w[1])
                s.sendall(bytes(pat(i) for i in range(n)))
            elif w[0] == 'CUT':
                s.sendall(b'cut\n')
                time.sleep(0.2)
                conn.shutdown(socket.SHUT_RDWR)   # the TCP socket under TLS: no close_notify
                break
            elif w[0] == 'QUIT':                  # close_notify, the TCP socket closed at once (no waiting for the client's)
                s.sendall(b'quit\n')
                s.setblocking(False)
                try: s.unwrap()
                except (ssl.SSLWantReadError, ssl.SSLError, OSError): pass
                conn.close()
                break
            elif w[0] == 'BYE':
                s.sendall(b'bye\n')
                s.unwrap()
                break
    except (ssl.SSLError, OSError, ValueError, IndexError):
        pass
    try: conn.close()
    except OSError: pass

def serve_garbage(conn, _):
    try:
        conn.recv(4096)
        conn.sendall(b'HTTP/1.0 400 Bad Request\r\n\r\n' + b'x' * 172)
    except OSError:
        pass
    conn.close()

HOST = sys.argv[1] if len(sys.argv) > 1 else '127.0.0.1'
PORT0 = int(sys.argv[2]) if len(sys.argv) > 2 else 0
nl = 0

def listener(handler, ctx):
    global nl
    ls = socket.socket()
    ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    ls.bind((HOST, PORT0 + nl if PORT0 else 0))
    nl += 1
    ls.listen(16)
    def loop():
        while True:
            c, _ = ls.accept()
            threading.Thread(target=handler, args=(c, ctx), daemon=True).start()
    threading.Thread(target=loop, daemon=True).start()
    return ls.getsockname()[1]

def tls_ctx(name):
    c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    c.minimum_version = c.maximum_version = ssl.TLSVersion.TLSv1_2
    c.load_cert_chain(os.path.join(D, name + '.pem'), os.path.join(D, name + '.key'))
    return c

ports = [listener(serve_tls, tls_ctx(n)) for n in ('srv-rsa', 'srv-ec', 'srv-expired', 'srv-untrusted', 'srv-pem')]
ports.append(listener(serve_garbage, None))
print('ports', *ports, flush=True)
time.sleep(600 if not PORT0 else 3600)
