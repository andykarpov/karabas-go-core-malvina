"""О46 o46plasma: a PLATO host of our own for «Плазма» in the emulator, on 127.0.0.1 (until killed): made-up pages with every
kind of drawing the protocol has. Prints "ports P C": PLATO, the control port.

What the terminal sends is kept, a line each, and written to argv[1]: "conn"; "tty XX" (before the PLATO mode); "key XX" (a byte
of the keyset); "esc XX" (ESC and a byte); "key10 XXX" (a key of 10 bits: an echo's answer, a touch's square); "touch X Y".
The first page after the connection, NEXT: the second, BACK: the first.
The control port (the test in the emulator): a line each, the answer a line:
  wait REGEX    "ok" when a kept line matches (60 s at most: "timeout")
  count REGEX   how many kept lines match
  close         the PLATO connections closed: "ok"
  keep LINE     kept too, for a server that waits for the test (o49bbs): "ok"
  more N        N rows of text sent to them (longer than what the terminal keeps for another look): "ok" """
import math
import re
import socket
import sys
import threading
import time

LOG = open(sys.argv[1], 'w', buffering=1) if len(sys.argv) > 1 else None
kept, conns = [], []
lock = threading.Condition()

INVERSE, WRITE, ERASE, REWRITE = b'\x1b\x11', b'\x1b\x12', b'\x1b\x13', b'\x1b\x14'
WHITE, GREEN, YELLOW, BLUE, PINK, RED = 0xFFFFFF, 0x50C878, 0xF0C850, 0x5AB4F0, 0xDC5A96, 0xC02020


def keep(line):
    with lock:
        kept.append(line)
        if LOG:
            LOG.write(line + '\n')
        lock.notify_all()


def xy(x, y):
    return bytes([0x20 | y >> 5, 0x60 | y & 31, 0x20 | x >> 5, 0x40 | x & 31])


def word(c, w):
    return b'\x1b' + bytes([c]) + data(w)


def data(w):
    return bytes([0x40 | w & 63, 0x40 | w >> 6 & 63, 0x40 | w >> 12 & 63])


def colour(rgb, back=False):
    return b'\x1b' + (b'b' if back else b'a') + bytes(0x40 | rgb >> 6 * k & 63 for k in range(4))


def at(x, y):
    return b'\x1b\x32' + xy(x, y)


def text(x, y, s):
    return at(x, y) + b'\x1f' + s.encode('ascii')


def lines(*pts):
    return b'\x1d' + b''.join(xy(*p) for p in pts)


def block(x0, y0, x1, y1):
    return b'\x19' + xy(x0, y0) + xy(x1, y1)


def frame(x0, y0, x1, y1):
    return lines((x0, y0), (x1, y0), (x1, y1), (x0, y1), (x0, y0))


def columns(rows):                              # 16 strings of 8 -> 8 words, bit 0 the foot
    return [sum((rows[15 - b][c] == '#') << b for b in range(16)) for c in range(8)]


CAT = ['........', '#.....#.', '##...##.', '#######.', '#.###.#.', '#######.', '##.#.##.', '.#####..',
       '..###...', '.#####..', '.######.', '.######.', '.#####.#', '.#####.#', '.#.#.###', '........']


def page1():
    b = colour(0, True) + colour(WHITE) + b'\x1b\x0c' + WRITE + text(24, 480, 'MALVINA TEST LESSON')
    b += colour(GREEN) + lines((0, 470), (511, 470))
    b += colour(YELLOW) + b'\x1b\x4f' + text(24, 420, 'Lines') + b'\x1b\x4e'                       # double size
    c = [(round(256 + 170 * math.sin(3 * a)), round(270 + 110 * math.sin(2 * a))) for a in (k * math.pi / 40 for k in range(81))]
    b += colour(BLUE) + lines(*c)
    b += colour(PINK) + b''.join(lines((256, 270), (round(256 + 90 * math.cos(k * math.pi / 8)), round(270 + 90 * math.sin(k * math.pi / 8)))) for k in range(16))
    b += b'\x1c' + b''.join(xy(440 + 4 * k, 440 + (k & 3) * 3) for k in range(12))                  # dots
    b += colour(YELLOW) + frame(40, 105, 150, 140) + text(56, 116, 'touch me') + frame(360, 105, 470, 140) + text(384, 116, 'or me')
    b += colour(RED) + at(365, 110) + b'\x1b\x63@@'                                                # the box painted (not the text's islands)
    b += colour(WHITE) + word(0x57, 0x3000 + 16 * 1) + b'\x1b\x50' + b''.join(data(w) for w in columns(CAT))   # the loaded character 1
    b += text(200, 116, '') + b'\x1b\x44!!!\x1b\x42 cats'
    b += text(200, 90, 'x') + b'\x1b\x402\x1b\x41 + y' + b'\x1b\x412\x1b\x40' + b' \x1b\x43ABCDEFG\x1b\x42'          # super, sub, M1
    b += INVERSE + text(24, 60, ' inverse ') + REWRITE + text(104, 60, ' rewrite ') + WRITE + block(200, 55, 330, 78)
    b += ERASE + text(210, 60, 'erased') + block(280, 60, 320, 70) + WRITE
    b += b'\x1b\x4b' + text(500, 300, 'turned') + b'\x1b\x4a'
    b += text(24, 30, 'Press NEXT to go on, BACK to return.')
    b += word(0x51, 1 << 10 | 1 << 5)                                                              # the touch panel on
    return b


def page2():
    return colour(0xFFFFE0, True) + colour(0x203040) + b'\x1b\x0c' + REWRITE + text(24, 480, 'The second page') + word(0x51, 1 << 10) \
        + text(24, 440, 'A light ground, no touch.')


def plato(c):
    with lock:
        conns.append(c)
    keep('conn')
    try:
        c.sendall(b'MALVINA TEST HOST\r\nready\r\n')
        time.sleep(0.1)
        c.sendall(b'\x1b\x02' + word(0x59, 0x70) + word(0x59, 0x71) + word(0x59, 0x73) + word(0x59, 0x52) + page1() + word(0x59, 0x2A))
        f = c.makefile('rb')
        while True:
            k = f.read(1)
            if not k:
                return
            if k != b'\x1b':
                keep('key %02x' % k[0])
                if k == b'\r':
                    c.sendall(page2())
                elif k == b'\x02':
                    c.sendall(page1())
                continue
            k = f.read(1)
            if k == b'\x1f':
                p = f.read(4)
                keep('touch %d %d' % ((p[0] & 31) | (p[1] & 15) << 5, (p[2] & 31) | (p[3] & 15) << 5))
            elif k[0] & 0x40:
                keep('key10 %x' % (k[0] & 63 | (f.read(1)[0] & 15) << 6))
            else:
                keep('esc %02x' % k[0])
    except (OSError, IndexError):
        pass


def drop():
    with lock:
        for c in conns:
            try:
                c.shutdown(socket.SHUT_RDWR)
                c.close()
            except OSError:
                pass
        conns.clear()


def control(c):
    f = c.makefile('rb')
    for ln in f:
        verb, _, arg = ln.decode().rstrip('\r\n').partition(' ')
        if verb == 'wait':
            rx, end = re.compile(arg), time.time() + 60
            with lock:
                while not any(rx.search(x) for x in kept) and time.time() < end:
                    lock.wait(0.2)
                ok = any(rx.search(x) for x in kept)
            c.sendall(b'ok\n' if ok else b'timeout\n')
        elif verb == 'count':
            with lock:
                n = sum(1 for x in kept if re.search(arg, x))
            c.sendall(b'%d\n' % n)
        elif verb == 'keep':
            keep(arg)
            c.sendall(b'ok\n')
        elif verb == 'close':
            drop()
            c.sendall(b'ok\n')
        elif verb == 'more':
            for k in range(int(arg) if conns else 0):
                conns[-1].sendall(text(0, 496 - 16 * (k % 32), ('%04d ' % k + 'abcdefghijklmnopqrstuvwxyz' * 3)[:64]))
            c.sendall(b'ok\n')
        else:
            c.sendall(b'?\n')


def accept(s, fn):
    while True:
        c, _ = s.accept()
        threading.Thread(target=fn, args=(c,), daemon=True).start()


def main():
    s = []
    for fn in (plato, control):
        k = socket.socket()
        k.bind(('127.0.0.1', 0))
        k.listen(8)
        s.append(k)
        threading.Thread(target=accept, args=(k, fn), daemon=True).start()
    print('ports %d %d' % tuple(k.getsockname()[1] for k in s), flush=True)
    while True:
        time.sleep(60)


if __name__ == '__main__':
    main()
