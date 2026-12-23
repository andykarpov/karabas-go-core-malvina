#!/usr/bin/env python3
"""О46 o46videotex: a viewdata service with pages made up here, and a control port (../o46plasma/platosrv.py's: wait, count, close).

  vdsrv.py [LOG]                prints "ports SERVICE CONTROL"

A page by "*n_": 0 the start, 1 the attributes; "*_" back, "*00_" the page again, "_" the next one. Kept for the control
port: "key XX" (each byte), "cmd ..." (up to _), "conn", "page n" (sent)."""
import os
import sys
import threading
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '../o46plasma'))
import platosrv as P  # noqa: E402

E = b'\x1b'
RED, GREEN, YELLOW, BLUE, MAG, CYAN, WHITE = (E + bytes([0x40 + k]) for k in range(1, 8))
GR = [E + bytes([0x50 + k]) for k in range(8)]
FLASH, STEADY, NORMAL, DOUBLE = E + b'H', E + b'I', E + b'L', E + b'M'
HIDE, JOIN, SEP, BLACK, GROUND, HOLD, RELEASE = (E + c for c in (b'X', b'Y', b'Z', b'\\', b']', b'^', b'_'))
NL = b'\r\n'


def at(x, y):                                           # as the live services do: home and steps
    return b'\x1e' + b'\n' * y + b'\t' * x


def hills():
    rows = []
    for r in range(5):
        s = b''
        for c in range(36):
            v = 0
            for k in range(6):
                x, y = c * 2 + k % 2, r * 3 + k // 2
                if y >= 14 - max(0, 13 - abs(x - 20) * 3 // 4, 10 - abs(x - 52) // 2):
                    v |= (1, 2, 4, 8, 16, 64)[k]
            s += bytes([0x20 | v])
        rows.append((GR[6] if r < 2 else GR[2]) + s)
    return rows


def start():
    b = b'\x0c\x14' + CYAN + b'MALVINA' + b' ' * 20 + WHITE + b'0a' + b' ' * 6 + YELLOW + b'0p' + at(0, 2)
    b += BLUE + GROUND + YELLOW + DOUBLE + b'       TEST SERVICE' + at(0, 5)
    for r in hills():
        b += r + NL
    b += NL + YELLOW + b' 1' + WHITE + b' The attributes' + NL + YELLOW + b' 2' + GREEN + b' Nothing' + NL
    b += at(0, 21) + RED + GROUND + WHITE + b'0 Index   * Command   _ Next' + at(0, 23) + CYAN + b'Choose:' + b'\x11'
    return b


def attrs():
    b = b'\x0c\x14' + b'Attributes' + b' ' * 20 + b'1a' + at(0, 2)
    for k, c in enumerate((RED, GREEN, YELLOW, BLUE, MAG, CYAN, WHITE)):
        b += c + b'C%d' % (k + 1) + GR[k + 1] + b'5j7'
    b += at(0, 4) + b'\x23 \x5f \x5b \x5c \x5d \x5e \x60 \x7b \x7c \x7d \x7e \x7f @ "quick" (brown) fox.'
    b += at(0, 6) + GR[3] + SEP + b'\x7f\x7f\x35\x6a' + JOIN + b'\x7f\x7f\x35\x6a' + HOLD + GR[1] + GR[2] + GR[4] + b'\x7f' + RELEASE + GR[5] + b'\x7f' + WHITE + b'held'
    b += at(0, 8) + FLASH + b'blinking' + STEADY + b'steady' + HIDE + b'the answer' + WHITE + b'seen'
    b += at(0, 10) + DOUBLE + b'Double' + NORMAL + b'usual' + GR[6] + DOUBLE + b'\x7f\x35\x6a\x7f' + at(0, 11) + b'never seen'
    b += at(0, 13) + GREEN + GROUND + BLUE + b'on green' + BLACK + b'on black'
    b += at(30, 15) + b'over the edge' + at(39, 23) + b'E'
    return b + at(3, 18) + b'\x11'


PAGES = {'0': start, '1': attrs}


def serve(c):
    with P.lock:
        P.conns.append(c)
    P.keep('conn')
    seen, now, line = [], '0', None

    def go(n):
        nonlocal now
        if n in PAGES:
            now = n
            c.sendall(PAGES[n]())
        else:
            c.sendall(at(0, 23) + b' ' * 30 + at(0, 23) + YELLOW + b'No page' + b'\x11')
        P.keep('page ' + n)
    try:
        go('0')
        f = c.makefile('rb')
        while True:
            k = f.read(1)
            if not k:
                return
            P.keep('key %02x' % k[0])
            k = k.decode('latin-1')
            if k == '*':
                line = ''
            elif k == '_':
                P.keep('cmd ' + ('_' if line is None else '*' + line + '_'))
                if line is None:
                    seen.append(now)
                    go('1' if now == '0' else '0')
                elif line == '':
                    go(seen.pop() if seen else '0')
                elif line == '00':
                    go(now)
                else:
                    seen.append(now)
                    go(line)
                line = None
            elif line is not None:
                line += k
            elif k.isdigit():
                seen.append(now)
                go(k)
    except OSError:
        pass


def main():
    s = []
    for fn in (serve, P.control):
        k = P.socket.socket()
        k.bind(('127.0.0.1', 0))
        k.listen(8)
        s.append(k)
        threading.Thread(target=P.accept, args=(k, fn), daemon=True).start()
    print('ports %d %d' % tuple(k.getsockname()[1] for k in s), flush=True)
    while True:
        time.sleep(60)


if __name__ == '__main__':
    main()
