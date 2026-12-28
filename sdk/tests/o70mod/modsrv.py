#!/usr/bin/env python3
# О70 o70mod: the loaded module of the emulator's ZiFi32 (src/emu/zifi32.c: its wire). modsrv.py <socket> <log>
# The start's word tells what it does: echo (requests of many sizes, their answers checked), end (ends by itself), stop (a request
# nobody answers, more after the stop), fast (a run of big answers), orph (one request, then waits for the stop)
import socket, sys, time

path, log = sys.argv[1], open(sys.argv[2], 'w', buffering=1)
s = socket.socket(socket.AF_UNIX)
s.bind(path)
s.listen(4)
print('READY', flush=True)


class Stop(Exception):
    pass


def get(c, n):
    b = b''
    while len(b) < n:
        k = c.recv(n - len(b))
        if not k:
            raise EOFError
        b += k
    return b


def frame(c):
    return get(c, int.from_bytes(get(c, 4), 'little'))


def pat(n, seed):
    return bytes((i * 7 + (i >> 8) + seed) & 255 for i in range(n))


def ask(c, op, body=b''):
    c.sendall((1 + len(body)).to_bytes(4, 'little') + bytes([op]) + body)
    a = frame(c)
    if not a:                       # the stop came first; the answer comes all the same
        log.write('stop\n')
        ask.stopped = True
        a = frame(c)
    return a[0], a[1:]


while True:
    c, _ = s.accept()
    ask.stopped = False
    try:
        word = frame(c).decode()
        log.write('start %s\n' % word)
        bad = 0
        if word == 'echo':
            for i, n in enumerate((0, 1, 2, 3, 511, 512, 4096, 15870, 15871)):
                st, a = ask(c, 0x43, pat(n, i))     # its bytes back, each ^ 0x55, status = i
                want = bytes(b ^ 0x55 for b in pat(n, i))
                if (st, a) != (i, want):
                    log.write('BAD echo %d: status %d, %d bytes\n' % (n, st, len(a)))
                    bad += 1
            st, a = ask(c, 0x44, b'max')            # 16384 bytes of the pattern
            if st or a != pat(16384, 3):
                log.write('BAD max: status %d, %d bytes\n' % (st, len(a)))
                bad += 1
            log.write('echo %d bad\n' % bad)
            ask(c, 0x45, bytes([bad]))
        elif word == 'fast':
            for i in range(32):
                st, a = ask(c, 0x44, b'max')
                bad += a != pat(16384, 3)
            ask(c, 0x45, bytes([bad]))
        elif word == 'stop':
            st, a = ask(c, 0x43, b'nobody')
            log.write('unanswered: %d %d\n' % (st, len(a)))
            for i in range(3):
                st, a = ask(c, 0x46, b'more')
                log.write('more: %d %d\n' % (st, len(a)))
            time.sleep(0.3)                         # still at work with nothing to ask: must not be deleted yet
        elif word == 'orph':
            ask(c, 0x45, b'\0')
        if word not in ('end',) and not ask.stopped:
            if frame(c) == b'':
                log.write('stop\n')
    except EOFError:
        log.write('cut\n')
    c.close()
    log.write('end\n')
