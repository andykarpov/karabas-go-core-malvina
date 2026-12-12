#!/usr/bin/env python3
"""Н1.2 n1sock: the PC's side of the test. Prints "ports E S K U L" (TCP echo, TCP source, TCP sink, UDP echo,
TCP verdicts) and
serves until killed (on 127.0.0.1; on the address of argv[1] if given):
  echo:   echoes what comes, any number of clients;
  source: a line "<n>\\n" from the client, then n bytes of the pattern (i * 7 + (i >> 8)) & 255, then closes;
  sink:   a line "<n>\\n", n bytes of the pattern, then "ok <n> <sum>\\n" (sum = sum of the bytes mod 2^32), closes;
  udp:    echoes each datagram;
  verdicts: a line "0\\n", then the answer of the sink's latest connection (waits up to 10 s for its end), closes:
          what a client that closed at once (its answer lost) has sent; the runs of run.sh share these servers."""
import socket
import sys
import threading

HOST = sys.argv[1] if len(sys.argv) > 1 else '127.0.0.1'   # the board's check: 0.0.0.0 (tests/n1board)
PORT0 = int(sys.argv[2]) if len(sys.argv) > 2 else 0      # the board's check: fixed ports PORT0.. (a firewall rule)
verdicts = {}                           # the sink's connection number -> its answer
sinks = 0
verdict_cv = threading.Condition()


def pattern(n):
    return bytes(((i * 7 + (i >> 8)) & 255) for i in range(n))


def line(c):
    b = b''
    while not b.endswith(b'\n'):
        d = c.recv(1)
        if not d:
            return None
        b += d
    return int(b)


def echo(c):
    with c:
        while True:
            d = c.recv(4096)
            if not d:
                return
            c.sendall(d)


def source(c):
    with c:
        n = line(c)
        if n is not None:
            c.sendall(pattern(n))


def sink(c):
    global sinks
    with verdict_cv:
        sinks += 1
        me = sinks
    with c:
        n = line(c)
        if n is None:
            return
        got = b''
        while len(got) < n:
            d = c.recv(65536)
            if not d:
                break
            got += d
        ok = got == pattern(n)
        v = b'%s %d %d\n' % (b'ok' if ok else b'bad', len(got), sum(got) & 0xFFFFFFFF)
        with verdict_cv:
            verdicts[me] = v
            verdict_cv.notify_all()
        try:
            c.sendall(v)
        except OSError:
            pass


def verdict(c):
    with c:
        if line(c) is None:
            return
        with verdict_cv:
            k = sinks
            verdict_cv.wait_for(lambda: k in verdicts, 10)
            c.sendall(verdicts.get(k, b'none\n'))


def serve(s, f):
    while True:
        c, _ = s.accept()
        threading.Thread(target=f, args=(c,), daemon=True).start()


ports_used = [0]


def port():
    if not PORT0:
        return 0
    ports_used[0] += 1
    return PORT0 + ports_used[0] - 1


def tcp():
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind((HOST, port()))
    s.listen(16)
    return s


def udp_echo(u):
    while True:
        d, a = u.recvfrom(65536)
        u.sendto(d, a)


servers = [(tcp(), echo), (tcp(), source), (tcp(), sink)]
v = tcp()
u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
u.bind((HOST, port()))
print('ports', *[s.getsockname()[1] for s, _ in servers], u.getsockname()[1], v.getsockname()[1], flush=True)
servers.append((v, verdict))
for s, f in servers:
    threading.Thread(target=serve, args=(s, f), daemon=True).start()
threading.Thread(target=udp_echo, args=(u,), daemon=True).start()
try:
    threading.Event().wait()
except KeyboardInterrupt:
    sys.exit(0)
