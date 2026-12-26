#!/usr/bin/env python3
"""О49 o49bbs: a BBS with screens made up here, and a control port (../o46plasma/platosrv.py's: wait, count, close).

  bbssrv.py [LOG [DIR]]         prints "ports BBS CONTROL"; DIR: the files sent and got are put there

Telnet's options are asked at the start. A key: 0 the start, 1 a page in CP866, 2 sixty lines, 3 three lines more. Files by ZMODEM
(zmpy.py): 4 one, in its middle "zhalf" and the line "go" waited for; 5 two, a byte damaged; 6 one, stopped in the middle for ever;
7 one is taken; 8 one, the connection closed in its middle. 9 a RIPscrip screen (О53). x: pictures for the BBS's folder (|9: an icon, in its
middle "zhalf" and "go", a program, a .RIP), drawn, asked for ("files ..."); w: a file by XMODEM offered ("nox" + what comes back). u: a page in NAPLPS (О54; nappage.py), h: the next one, l: a pause of 6 s, then a letter
in it, o: the text again, ESC % A cut in two before it. P, q: a page in PETSCII, in ATASCII (О63).
f, g: a file sent, taken by XMODEM; F, G: by Punter ("xsent N", "psent N", "xgot SIZE", "pgot SIZE KIND"). Kept for the control port: "conn", "key XX" (each byte), "tel XX XX" (an
option answered), "sub HEX" (a subnegotiation), "page N" (sent), "zsent N" (N: how often back), "zgot NAME TOLD GOT", "zcan".
O49_LRZSZ=1: the two files of 5 and the first of 7 go by sz and rz of this PC (not in make check: its frames are the same)."""
import re
import os
import random
import select
import subprocess
import sys
import threading
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '../o46plasma'))
import platosrv as P  # noqa: E402
import nappage  # noqa: E402
import xfpy  # noqa: E402
import zmpy  # noqa: E402

ASK = bytes([255, 253, 24, 255, 251, 1, 255, 251, 3, 255, 253, 31, 255, 253, 0, 255, 251, 0])


def go(x, y):
    return '\x1b[%d;%dH' % (y, x)


def start():
    s = '\x1b[0m\x1b[2J\x1b[1;37;44m' + ' Test board '.center(79, '░') + '\x1b[0m'
    for k, c in enumerate((37, 36, 34)):
        s += go(12, 3 + k) + '\x1b[%d;%dm' % (k < 2, c) + ('▄█▀█▄ ' * 9)
    s += go(4, 8) + ''.join('\x1b[0;%dm██\x1b[1;%dm▓▒░ ' % (30 + c, 30 + c) for c in range(8))
    s += go(4, 10) + ''.join('\x1b[0;30;%dm %d ' % (40 + c, c) for c in range(8)) + '\x1b[0;1;5;33;41m blinks \x1b[0;7m inverse \x1b[0;1;30m dark '
    s += go(4, 12) + '\x1b[0;36m╔' + '═' * 30 + '╗' + go(4, 13) + '║\x1b[0m [\x1b[1;33m1\x1b[0m] Кириллица'.replace('Кириллица', 'Cyrillic') + go(35, 13) + '\x1b[36m║'
    s += go(4, 14) + '╚' + '═' * 30 + '╝'
    s += go(4, 16) + '\x1b[0m☺ ♥ ♫ ► ≡ ± ÷ √ π Σ ½ é ñ' + go(4, 20) + '\x1b[1;36mCommand: \x1b[0m'
    out = b''
    for c in s:
        n = '☺☻♥♦♣♠•◘○◙♂♀♪♫☼►◄'.find(c)
        out += bytes([n + 1]) if n >= 0 else c.encode('cp437')
    return out


def cyr():
    s = '\x1b[0;33m\x1b[2J┌' + '─' * 40 + '┐\r\n│ \x1b[1mСтанция проверки, узел 1\x1b[0;33m' + ' ' * 15 + '│\r\n└' + '─' * 40 + '┘\r\n\r\n'
    return (s + '\x1b[0mСъешь ещё этих мягких французских булок\r\nда выпей чаю № 5.\r\n\r\nВаш выбор: ').encode('cp866')


def lines():
    return b'\x1b[0m\x1b[2J' + b''.join(b'\x1b[%dmline %02d of 60 %s\r\n' % (31 + k % 7, k, b'.' * (k % 30)) for k in range(1, 61)) + b'\x1b[0mEnd: '


def few():
    return b''.join(b'\r\n\x1b[1;33mmore %d' % k for k in range(1, 4))


def b36(*v):
    d = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ'
    return ''.join(d[k // 36] + d[k % 36] for k in v)


def rip():                                      # О53: the sketch's screen: a list, a question, a plain button, text
    def poly(c, *p):
        return '!|c%s|S01%s|p%s%s\r\n' % (b36(c), b36(c), b36(len(p) // 2), b36(*p))
    s = '\r\n\x1b[!!|*|S0201|B%s|S0305|B%s\r\n' % (b36(0, 0, 639, 199), b36(0, 130, 639, 199))
    s += '!|S0108|B%s|c0F|S010E|o%s\r\n' % (b36(0, 200, 639, 349), b36(505, 97, 50, 37))
    s += poly(3, 0, 199, 90, 110, 150, 160, 240, 80, 380, 199) + poly(2, 280, 199, 400, 130, 470, 172, 540, 140, 639, 199)
    s += '!|c00|Y01000400|@%sMalvina BBS|c0E|@%sMalvina BBS\r\n' % (b36(30, 15), b36(27, 12))
    s += '!|Y06000100|1K|1B00000201DU03010F0F080700000000000000\r\n'
    for x, y, t, k, cmd in ((30, 227, 'Messages', 'M', 'm^M'), (180, 227, 'Files', 'F', '((*File area::new@New files,pic@_Pictures,mus@Music,find@Search by name))^M'),
                            (330, 227, 'Games', 'G', '$X$^M'), (480, 227, 'Chat', 'C', '<$FULL_NAME$>^M'), (480, 293, 'Bye', 'B', 'b^M')):
        s += '!|1U%s0000<>%s<>%s\r\n' % (b36(x, y, x + 130, y + 33, ord(k)), t, cmd)
    s = s.replace('0000<>', '00<>')
    s += '!|S0100|B%s|c0F|R%s|w%s10\r\n' % (b36(30, 293, 460, 326), b36(30, 293, 460, 326), b36(5, 38, 56, 39))
    return (s + '\x1b[1;32mClick a button or press its key\r\n').encode('cp437')


def icon(w, h, dot):                            # О53: an .ICN: dot(x, y) its colour
    b = bytes([w - 1 & 255, w - 1 >> 8, h - 1 & 255, h - 1 >> 8])
    for y in range(h):
        for p in (8, 4, 2, 1):
            b += bytes(sum(0x80 >> k for k in range(8) if x + k < w and dot(x + k, y) & p) for x in range(0, w, 8))
    return b + b'\0\0'


def tree(x, y):
    return 6 if y > 90 and 34 <= x < 46 else 10 if y <= 90 and abs(x - 40) * 9 < y * 4 else 1


PUSHED = [('art\\tree.icn', icon(80, 110, tree)), ('evil.exe', b'MZ' * 300), ('tree.hic', icon(80, 110, lambda x, y: tree(x, y) ^ 5)),
          ('note.rip', ('!|c0E|Y01000400|@%sfrom the card|1I%s000' % (b36(230, 150), b36(20, 200)) + '10tree\r\n').encode())]


def pushed():
    s = '\r\n!|*|S0201|B%s|1I%s00010TREE|1I%s00010NONE.ICN|1I%s00010SHARE\r\n' % (b36(0, 0, 639, 349), b36(20, 20), b36(230, 20), b36(480, 20))
    s += '!|c0F|Y00000100|1B000002%s030F080F080700000000000000|1U%s0000TREE<><>t^M|1R00000000note\r\n' % (HOT, b36(120, 20, 0, 0, ord('T')))
    return s.replace('0000TREE<>', '00TREE<>').encode() + b'!|1F020000TREE.ICN\r\n!|1F010000EVIL.EXE\r\n!|1F010000NOTE.RIP\r\n!|1F010000SHARE.ICN\r\n'      # SHARE: the user's own, in Icons: seen, not told


SHOWN = [('show.rip', ('!|*|1K|S0101|B%s|Y01000400|c0E|@%sshown at once|1M00ZZZZZZZZ1100000x^M|1M00%s1100000y^M\r\n!|c0F|1B00000201DU03010F0F080700000000000000\r\n!|1U%s00<>Play<>$>ASK.RIP$q^M\r\n\x1b[6n\r\n'
                        % (b36(0, 0, 639, 349), b36(30, 60), b36(200, 200, 100, 100), b36(30, 200, 160, 233, 0x50))).encode()),
         ('ask.rip', b'!|1\x1b0000asked^M\r\n')]     # each shown at once, then by a button: it asks while the button's own command runs


HOT = '%s%s' % (b36(5762 // 1296), b36(5762 % 1296))   # 1024 + 128 + 2 + 512 + 4096: a mouse button, an icon, turned round, a bevel, hot


def petscii():                                  # О63: our own: colours, both kinds of line, reversed, the small letters' set
    s = b'\x93\x8e\x05' + b'\xb0' + b'\x60' * 36 + b'\xae\r' + b'\x7d' + b' MALVINA TEST BOARD'.ljust(36) + b'\x7d\r' + b'\xad' + b'\x60' * 36 + b'\xbd\r\r'
    for k, c in enumerate((144, 5, 28, 159, 156, 30, 31, 158, 129, 149, 150, 151, 152, 153, 154, 155)):
        s += bytes([c, 18]) + b'  ' + bytes([146]) + (b'\r' if k == 15 else b'')
    s += b'\r\x9e' + b' '.join(bytes([c]) for c in range(0xA1, 0xB1)) + b'\r' + b' '.join(bytes([c]) for c in range(0xB1, 0xC0)) + b'\r'
    s += b'\x9a' + b' '.join(bytes([c]) for c in range(0xC0, 0xD0)) + b'\r' + b' '.join(bytes([c]) for c in range(0xD0, 0xE0)) + b'\r\r'
    return s + b'\x99' + b'\xcd\xce' * 10 + b'\r' + b'\xce\xcd' * 10 + b'\r\r\x9f' + b'\x12 1 \x92 NEWS   \x12 2 \x92 GAMES\r\r\x9bYOUR CHOICE: '


def atascii():
    s = b'\x7d\x11' + b'\x12' * 34 + b'\x05\x9b' + b'\x7c' + b' Malvina test board'.ljust(34) + b'\x7c\x9b' + b'\x1a' + b'\x12' * 34 + b'\x03\x9b\x9b'
    s += b' '.join(bytes([c]) for c in range(0, 16)) + b'\x9b' + b' '.join(bytes([c]) for c in range(16, 27)) + b' \x1b\x1b \x1b\x1c \x1b\x1d \x1b\x1e \x1b\x1f\x9b'
    s += b'\x60 \x7b \x1b\x7d \x1b\x7e \x1b\x7f\x9b\x9b' + b'\x06\x07' * 10 + b'\x9b' + b'\x07\x06' * 10 + b'\x9b\x9b'
    return s + bytes(c | 128 for c in b' 1 ') + b' News   ' + bytes(c | 128 for c in b' 2 ') + b' Games\x9b\x9bYour choice: '


PAGES = {0x30: start, 0x31: cyr, 0x32: lines, 0x33: few, 0x39: rip, 0x50: petscii, 0x71: atascii}


DIR = sys.argv[2] if len(sys.argv) > 2 else None
R = random.Random(52)
ODD = b'\x18\x18\xff\xff\r\0\r\n@\r\x11\x13\x91\x93\x10\x90**\x18B00\x7f'


def stuff(n):                                   # a file's bytes: with all that ZMODEM and telnet care for
    b = b''
    while len(b) < n:
        b += ODD + bytes(R.randrange(256) for _ in range(200)) + b'text ' * 20
    return b[:n]


SENT = {0x34: [('picture.ans', stuff(60000))], 0x35: [('../readme.txt', stuff(3000)), ('picture.ans', stuff(20000))],
        0x36: [('never.zip', stuff(90000))], 0x38: [('cut.zip', stuff(90000))]}


def put(name, b):
    if DIR:
        with open(os.path.join(DIR, name), 'wb') as f:
            f.write(b)


def real(c, cmd):                               # sz, rz: their stdin and stdout on the connection, 255 twice
    p = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, cwd=DIR, bufsize=0)
    fds, held = [c, p.stdout], b''
    while p.stdout in fds:
        for x in select.select(fds, [], [], 60)[0]:
            b = c.recv(4096) if x is c else os.read(p.stdout.fileno(), 4096)
            if not b:
                fds.remove(x)
            elif x is not c:
                c.sendall(b.replace(b'\xff', b'\xff\xff'))
            else:
                b, held, o = held + b, b'', b''
                while b:
                    n = 1 if b[0] != 255 else 2 if b[1:2] == b'\xff' else 3
                    if len(b) < n:
                        held = b
                        break
                    o += b[:1] if n < 3 else b''
                    b = b[n:]
                try:
                    p.stdin.write(o)
                except BrokenPipeError:
                    pass
    return p.wait()


def files(c, f, k):
    if k == 0x77:
        c.sendall(b'\r\n!|9\x1b01010000X.ICN<>\r\n')
        P.keep('nox ' + f.read(18).hex())
        return
    if k == 0x76:
        c.sendall(b'\r\n!|9\x1b07000000<>\r\n')
    if k == 0x78:
        c.sendall(b'\r\n!|9\x1b07040000<>\r\n')
    ln = zmpy.Line(c, f, lambda v: P.keep('tel %02x %02x' % (v, f.read(1)[0])))
    goes = sum(x == 'go' for x in P.kept)

    def half():
        P.keep('zhalf')
        if k == 0x36:
            ln.head()                           # until it is cancelled
        elif k == 0x38:
            time.sleep(1)
            c.shutdown(P.socket.SHUT_RDWR)
            raise EOFError
        else:
            with P.lock:
                while sum(x == 'go' for x in P.kept) == goes:
                    P.lock.wait(0.2)
    if os.environ.get('O49_LRZSZ') and (k == 0x35 or (k == 0x37 and not any(x.startswith('zgot') for x in P.kept))):
        if k == 0x35:
            for name, b in SENT[k]:
                put(os.path.basename(name), b)
            c.sendall(b'\x1b[0m\x1b[2JSending, ZMODEM...\r\n')
            P.keep('zsent 1' if real(c, ['sz', '-b', 'readme.txt', 'picture.ans']) == 0 else 'zbad sz')
        else:
            c.sendall(b'\x1b[0m\r\nSend your file now.\r\n')
            r, n = real(c, ['rz', '-b', '-y']), '_______1.txt'
            os.rename(os.path.join(DIR, n), os.path.join(DIR, 'got'))
            size = os.path.getsize(os.path.join(DIR, 'got'))
            P.keep('zgot %s %d %d' % (n, size, size) if r == 0 else 'zbad rz')
        c.sendall(b'\r\nYour choice: ')
        return
    try:
        if k == 0x37:
            c.sendall(b'\x1b[0m\r\nSend your file now.\r\n')
            name, told, b = zmpy.receive(ln)
            put('got', b)
            P.keep('zgot %s %d %d' % (name.decode('cp437'), told, len(b)))
        else:
            if k not in (0x76, 0x78):
                c.sendall(b'\x1b[0m\x1b[2J' + b'Sending, ZMODEM...\r\n')
            n = zmpy.send(ln, SHOWN if k == 0x76 else PUSHED if k == 0x78 else SENT[k], None if k in (0x35, 0x76) else half, 1 if k == 0x35 else None)
            P.keep('zsent %d' % n)
            if k == 0x76:
                a = b''
                while not a.endswith(b'asked\r'):
                    a += f.read(1)
                P.keep('shown %d' % (re.fullmatch(rb'\x1b\[\d+;\d+Rasked\r', a) is not None))
                return
            if k == 0x78:
                c.sendall(pushed())
                a = b''
                while a.count(b'\r') < 4:
                    a += f.read(1)
                P.keep('files ' + a.decode().replace('\r', ';'))
                return
    except zmpy.Cancelled:
        P.keep('zcan')
        c.settimeout(0.5)                       # the rest of the CANs, the backspaces
        for _ in range(13):
            f.read(1)
        c.settimeout(None)
    c.sendall(b'\r\nYour choice: ')


def xfer(c, f, k):                              # О63: the terminal is told by its user
    ln = zmpy.Line(c, f, lambda v: P.keep('tel %02x %02x' % (v, f.read(1)[0])))
    c.sendall(b'\r\nREADY\r\n')
    P.keep('ready')
    if k == 0x66:
        b = stuff(3300)
        put('xsent', b + b'\x1a' * (-len(b) % 128))
        P.keep('xsent %d' % xfpy.x_send(ln, b))
    elif k == 0x67:
        b = xfpy.x_recv(ln)
        put('xgot', b)
        P.keep('xgot %d' % len(b))
    elif k == 0x46:
        b = stuff(3000)
        put('psent', b)
        P.keep('psent %d' % xfpy.p_send(ln, b, 0))
    else:
        b, kind, _ = xfpy.p_recv(ln)
        put('pgot', b)
        P.keep('pgot %d %d' % (len(b), kind))
    c.sendall(b'\r\nDONE\r\n')


def serve(c):
    with P.lock:
        P.conns.append(c)
    P.keep('conn')
    try:
        c.sendall(ASK + start())
        P.keep('page 0')
        f = c.makefile('rb')
        while True:
            k = f.read(1)
            if not k:
                return
            if k == b'\xff':
                v = f.read(1)[0]
                if v == 250:
                    s = b''
                    while not s.endswith(b'\xff\xf0'):
                        s += f.read(1)
                    P.keep('sub ' + s[:-2].hex())
                    continue
                if v != 255:
                    P.keep('tel %02x %02x' % (v, f.read(1)[0]))
                    continue
            P.keep('key %02x' % k[0])
            if k == b'R':                           # the answer to ESC[!
                P.keep('rip R' + f.read(13).decode('latin-1'))
                continue
            if 0x34 <= k[0] <= 0x38 or k in (b'v', b'w', b'x'):
                files(c, f, k[0])
            if k in (b'f', b'g', b'F', b'G'):
                xfer(c, f, k[0])
            if k[0] in PAGES:
                c.sendall(PAGES[k[0]]())
                P.keep('page %c' % k[0])
            if k == b'u':                           # cut where a program might stumble
                c.sendall(b'\r\nA picture: \x1b[1m\x1b')
                time.sleep(0.2)
                c.sendall(b'%')
                time.sleep(0.2)
                c.sendall(b'A' + nappage.menu())
                P.keep('nap n')
            if k == b'h':
                c.sendall(b'\x1b%A\x1f\x0c' + nappage.weather())
                P.keep('nap m')
            if k == b'l':                           # much more than a program can keep waits behind the pause
                c.sendall(b'\x0e\x3d\x40\x7f' + b'\x24\x40\x40\x40\x40' * 4000 + b'\x1b%@\x1b[0m\x1b[2JText again: ')
                P.keep('nap k')
            if k == b'o':
                c.sendall(b'\x1b%@\x1b[0m\x1b[2JThe picture is gone. \x1b%G%% \x1b[1;32mText: \x1b[0m')
                P.keep('nap u')
    except (OSError, IndexError, EOFError):
        pass
    except zmpy.Bad as e:
        P.keep('zbad %s' % e)
        c.close()


def main():
    s = []
    for k, v in SENT.items():
        for i, (name, b) in enumerate(v):
            put('%c%d' % (k, i), b)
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
