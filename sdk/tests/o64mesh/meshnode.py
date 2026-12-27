#!/usr/bin/env python3
"""О64: a made-up Meshtastic node for the program «Меш-чат»: the protocol's frames, no radio.
   meshnode.py --listen PORT          for the emulator: --usb-net 127.0.0.1:PORT (PORT 0: a free one, printed)
   meshnode.py --tty /dev/ttyACM1     for the board: its second USB serial port ("Karabas core serial", ...-if02)
Who answers how: Дача (0xDA0A) delivers and answers; Крыша (0x4B05) in the channel; Рюкзак: no key at first, delivered the second time;
Маяк: never. Commands on stdin (a line each): "say TEXT" (Крыша, the channel), "dm TEXT" (Дача), "sealed", "reboot", "silent", "talk",
"managed" (a new name is not taken from here on),
"pace N" (the answers N times slower), "unplug" (the connection closed), "lose N" (every Nth byte to the program is lost, 0: none), "log TEXT" (the node's debug text).
What the program sends is printed: "got ..."."""
import argparse
import os
import select
import socket
import struct
import sys
import termios
import time
import tty

ME, DACHA, ROOF, BAG, LIGHT, NONAME = 0x4D4C564E, 0xDA0A, 0x4B05, 0x5257, 0x4D41, 0xA1B2C3D4
ALL = 0xFFFFFFFF


def vi(v):
    b = b''
    while v > 127:
        b += bytes([v & 127 | 128])
        v >>= 7
    return b + bytes([v])


def V(f, v): return vi(f << 3) + vi(v)
def B(f, b): return vi(f << 3 | 2) + vi(len(b)) + (b.encode() if isinstance(b, str) else b)
def X(f, v): return vi(f << 3 | 5) + struct.pack('<I', v)
def F(f, v): return vi(f << 3 | 5) + struct.pack('<f', v)


def B8(f, s): return B(f, s.encode())


def fields(b):
    """{number: value}; the wire types a program may use"""
    out, i = {}, 0

    def rd():
        nonlocal i
        v = k = 0
        while True:
            c = b[i]
            i += 1
            v |= (c & 127) << k
            k += 7
            if c < 128:
                return v
    while i < len(b):
        t = rd()
        if t & 7 == 0:
            out[t >> 3] = rd()
        elif t & 7 == 5:
            out[t >> 3] = struct.unpack('<I', b[i:i + 4])[0]
            i += 4
        elif t & 7 == 2:
            n = rd()
            if i + n > len(b):
                raise ValueError('short')
            out[t >> 3] = b[i:i + n]
            i += n
        else:
            raise ValueError('wire type')
    return out


class Node:
    def __init__(self, put, clock):
        self.put, self.clock = put, clock
        self.buf, self.later, self.ids, self.keys = b'', [], 0x7000, set()
        self.silent, self.lose, self.count, self.pace = False, 0, 0, 1
        self.mine, self.managed = ['Малина', 'MLVN', V(9, 1)], False       # its own name and flags: "unmessagable"

    def raw(self, b):
        if self.silent:
            return
        if self.lose:
            k = b''
            for c in b:
                self.count += 1
                if self.count % self.lose:
                    k += bytes([c])
            b = k
        self.put(b)

    def send(self, m): self.raw(b'\x94\xc3' + struct.pack('>H', len(m)) + m)

    def at(self, sec, m): self.later.append((time.time() + sec * self.pace, m))

    def node(self, num, name, short, ago=None, hops=None, snr=None, battery=None, flags=b''):
        m = V(1, num)
        if name:
            m += B(2, B8(1, '!%08x' % num) + B8(2, name) + B8(3, short) + flags)
        if snr is not None:
            m += F(4, snr)
        if ago is not None:
            m += X(5, self.clock() - ago)
        if battery is not None:
            m += B(6, V(1, battery))
        if hops is not None:
            m += V(9, hops)
        self.send(B(4, m))

    def config(self, nonce):
        self.send(B(3, V(1, ME) + B8(13, 'heltec-v3')))
        self.send(B(13, B8(1, '2.7.26.test')))
        self.send(B(10, B(2, B(2, b'\x01')) + V(3, 1)))
        self.send(B(10, V(1, 1) + B(2, B(2, b'0' * 16) + B8(3, 'karabas')) + V(3, 2)))
        for i in range(2, 8):
            self.send(B(10, V(1, i)))
        self.send(B(5, B(6, V(1, 1) + V(7, 3) + V(8, 3))))
        self.node(ME, *self.mine[:2], battery=101, flags=self.mine[2])
        self.node(ROOF, 'Крыша', 'KRSH', 60, 0, 11.0, 98)
        self.node(DACHA, 'Дача', 'DACH', 240, 2, 6.0, 84)
        self.node(BAG, 'Рюкзак', 'RKZK', 720, 3, -4.2, 71)
        self.node(NONAME, None, None, 1200, 1, 2.0)
        self.node(LIGHT, 'Маяк', 'MAYK', 90000, 4, -9.5)
        self.send(V(7, nonce))

    def packet(self, frm, to, data, chan=0, start=3, left=3, snr=None, id=None, sealed=False):
        self.ids += 1
        m = X(1, frm) + X(2, to) + (V(3, chan) if chan else b'')
        m += B(5, b'\x55' * 20) if sealed else B(4, data)
        m += X(6, id or self.ids) + X(7, self.clock())
        if snr is not None:
            m += F(8, snr)
        return B(2, m + (V(9, left) if left else b'') + V(15, start))

    def text(self, frm, to, t, **kw): return self.packet(frm, to, V(1, 1) + B8(2, t), **kw)
    def fate(self, frm, id, err): return self.packet(frm, ME, V(1, 5) + B(2, V(3, err)) + X(6, id))

    def got(self, m):
        f = fields(m)
        if 3 in f:
            print('got config', flush=True)
            self.config(f[3])
        elif 7 in f:
            print('got heartbeat', flush=True)
            self.send(B(11, V(2, 16) + V(3, 16)))
        elif 1 in f:
            p = fields(f[1])
            d = fields(p[4])
            to, id, chan = p[2], p[6], p.get(3, 0)
            if d[1] == 6:                       # AdminMessage.set_owner: a name left out stays, the flags do not; then it starts anew
                o = fields(fields(d[2])[32])
                name, short = o.get(2, b'').decode(), o.get(3, b'').decode()
                print('got name to %08x "%s" "%s" licensed %d unmessagable %s' % (to, name, short, o.get(6, 0), o.get(9)), flush=True)
                if not self.managed and to == ME:
                    self.mine = [name or self.mine[0], short or self.mine[1], (V(6, 1) if o.get(6) else b'') + (V(9, o[9]) if 9 in o else b'')]
                    self.at(7, V(8, 1))
                return
            print('got text to %08x chan %d ack %d hops %d: %s' % (to, chan, p.get(10, 0), p.get(9, 0), d[2].decode()), flush=True)
            self.send(B(11, V(2, 15) + V(3, 16) + V(4, id)))
            if to == ALL:
                self.at(1, self.fate(ME, id, 0))
            elif to == DACHA:
                self.at(1, self.fate(DACHA, id, 0))
                self.at(2, self.text(DACHA, ME, 'да, утром', left=1, snr=6.0))
            elif to == BAG:
                self.at(1, self.fate(BAG, id, 0 if BAG in self.keys else 35))
                self.keys.add(BAG)
            else:
                self.at(4, self.fate(ME, id, 5))

    def feed(self, b):
        self.buf += b
        while True:
            i = self.buf.find(b'\x94\xc3')
            if i < 0:
                self.buf = self.buf[-1:]
                return
            self.buf = self.buf[i:]
            if len(self.buf) < 4:
                return
            n = self.buf[2] << 8 | self.buf[3]
            if n > 512:
                self.buf = self.buf[2:]
                continue
            if len(self.buf) < n + 4:
                return
            m, self.buf = self.buf[4:n + 4], self.buf[n + 4:]
            try:
                if not self.silent:
                    self.got(m)
            except (ValueError, IndexError, KeyError, UnicodeDecodeError) as e:
                print('got rubbish: %r %s' % (e, m.hex()), flush=True)

    def tick(self):
        now = time.time()
        due = [m for t, m in self.later if t <= now]
        self.later = [x for x in self.later if x[0] > now]
        for m in due:
            self.send(m)

    def command(self, s):
        c, _, t = s.strip().partition(' ')
        if c == 'say':
            self.send(self.text(ROOF, ALL, t, snr=11.0))
        elif c == 'dm':
            self.send(self.text(DACHA, ME, t, left=1, snr=6.0))
        elif c == 'sealed':
            self.send(self.packet(DACHA, ME, b'', sealed=True))
        elif c == 'reboot':
            self.send(V(8, 1))
        elif c in ('silent', 'talk'):
            self.silent = c == 'silent'
        elif c == 'pace':
            now, k = time.time(), float(t) / self.pace
            self.later = [(now + (at - now) * k, m) for at, m in self.later]
            self.pace = float(t)
        elif c == 'managed':
            self.managed = True
        elif c == 'lose':
            self.lose = int(t)
        elif c == 'log':
            self.raw(t.encode() + b'\r\n')
        elif c:
            print('? ' + c, flush=True)


def tty_open(name):
    try:
        f = os.open(name, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    except OSError:
        return None
    try:
        tty.setraw(f, termios.TCSANOW)
    except (OSError, termios.error):
        os.close(f)
        return None
    return f


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('--listen', type=int)
    a.add_argument('--tty')
    a.add_argument('--quick', action='store_true', help='answers at once (the emulator without a window runs faster than the clock)')
    a.add_argument('--time', type=int, help='the node\'s clock stands at this (seconds of UTC)')
    a.add_argument('--cmds', action='store_true', help='stdin is the emulator\'s output: its lines "NODE command"')
    o = a.parse_args()

    def clock(): return int(time.time()) if o.time is None else o.time
    srv = con = None
    if o.tty:
        con = tty_open(o.tty)
        if con is None:
            sys.exit('no ' + o.tty)
    elif o.listen is not None:
        srv = socket.create_server(('127.0.0.1', o.listen))
        print('port %d' % srv.getsockname()[1], flush=True)
    else:
        a.error('--listen or --tty')

    def put(b):
        while b and con is not None:
            try:
                b = b[os.write(con, b):]
            except BlockingIOError:
                time.sleep(0.005)
            except OSError:
                return
    node, sock, stdin, typed = Node(put, clock), None, True, b''
    if o.quick:
        node.pace = 0.02
    while True:
        r = select.select([x for x in (con, srv, 0 if stdin else None) if x is not None], [], [], 0.05)[0]
        if 0 in r:                              # the commands first; every whole line of what came
            b = os.read(0, 65536)
            stdin = bool(b)
            *lines, typed = (typed + b).split(b'\n')
            for s in lines:
                s = s.decode(errors='replace').strip()
                if o.cmds:
                    s = s[5:] if s.startswith('NODE ') else ''
                if s == 'unplug' and sock:
                    sock.close()
                    sock = con = None
                elif s:
                    node.command(s)
        if o.tty and con is None:
            con = tty_open(o.tty)
            if con is None:
                time.sleep(0.5)
            else:
                print('the port is back', flush=True)
                node.buf = b''
        if srv in r:
            if sock:
                sock.close()
            sock = srv.accept()[0]
            sock.setblocking(False)
            con = sock.fileno()
            print('connected', flush=True)
        elif con is not None and con in r:
            try:
                b = os.read(con, 4096)
            except BlockingIOError:
                continue
            except OSError:
                b = b''
            if b:
                node.feed(b)
            elif sock:
                sock.close()
                sock = con = None
                print('gone', flush=True)
            else:
                os.close(con)                   # USB was reset, the board restarted: the port comes back
                con = None
                print('gone', flush=True)
        node.tick()


if __name__ == '__main__':
    main()
