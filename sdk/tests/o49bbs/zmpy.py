"""О52 o49bbs: a BBS's side of ZMODEM for bbssrv.py: written from the paper (Forsberg, Oct-14-88) apart from apps/bbs/zmodem.c, in
another way: whole headers and subpackets, blocking, on a telnet connection with 8 bits both ways."""
import binascii
import zlib

ZRQINIT, ZRINIT, ZSINIT, ZACK, ZFILE, ZSKIP, ZNAK, ZABORT, ZFIN, ZRPOS, ZDATA, ZEOF = range(12)
END = {b'h': 'E', b'i': 'G', b'j': 'Q', b'k': 'W'}


class Cancelled(Exception):
    pass


class Bad(Exception):
    pass


class Line:
    def __init__(self, sock, f, telnet):        # telnet(verb): what follows IAC verb, read by the server
        self.sock, self.f, self.telnet = sock, f, telnet

    def put(self, b):
        self.sock.sendall(b.replace(b'\xff', b'\xff\xff'))

    def get(self):                              # a byte without telnet
        while True:
            c = self.f.read(1)
            if not c:
                raise EOFError
            if c != b'\xff':
                return c
            v = self.f.read(1)
            if v == b'\xff':
                return c
            self.telnet(v[0])

    def zdle(self):                             # a byte of a binary part, or (end,)
        c = self.get()
        while c in b'\x11\x13\x91\x93':
            c = self.get()
        if c != b'\x18':
            return c[0]
        c = self.get()
        n = 1
        while c == b'\x18':
            n += 1
            if n == 5:
                raise Cancelled
            c = self.get()
        if c in END:
            return (END[c],)
        if c in b'lm':
            return 0x7F if c == b'l' else 0xFF
        if c[0] & 0x60 != 0x40:
            raise Bad('escape %r' % c)
        return c[0] ^ 0x40

    def hexh(self, t, p=0):
        b = bytes([t]) + p.to_bytes(4, 'little')
        self.put(b'**\x18B' + (b + binascii.crc_hqx(b, 0).to_bytes(2, 'big')).hex().encode() + b'\r\n' + (b'' if t in (ZACK, ZFIN) else b'\x11'))

    @staticmethod
    def esc(b):
        o = bytearray()
        for c in b:
            if c in (0x18, 0x10, 0x90, 0x11, 0x91, 0x13, 0x93) or (c & 0x7F == 13 and o and o[-1] & 0x7F == 0x40):
                o += bytes([0x18, c ^ 0x40])
            else:
                o.append(c)
        return bytes(o)

    def binh(self, t, p=0):
        b = bytes([t]) + p.to_bytes(4, 'little')
        self.put(b'*\x18C' + self.esc(b + zlib.crc32(b).to_bytes(4, 'little')))

    def sub(self, b, end, harm=False):
        e = {v: k for k, v in END.items()}[end]
        w = self.esc(b) + b'\x18' + e + self.esc(zlib.crc32(b + e).to_bytes(4, 'little'))
        if harm:
            w = bytes([w[0] ^ 1]) + w[1:]       # still a byte of data
        self.put(w)

    def head(self):                             # the next header: type, position
        cans, last = 0, b''
        while True:
            c = self.get()
            cans = cans + 1 if c == b'\x18' else 0
            if cans == 5:
                raise Cancelled
            if c == b'\x18' and last == b'*':
                k = self.get()
                if k == b'B':
                    b = bytes.fromhex(b''.join(self.get() for _ in range(14)).decode())
                    if binascii.crc_hqx(b, 0):
                        raise Bad('hex header')
                elif k in b'AC':
                    n = 9 if k == b'C' else 7
                    b = bytes(self.zdle() for _ in range(n))
                    if (zlib.crc32(b[:5]).to_bytes(4, 'little') != b[5:]) if n == 9 else binascii.crc_hqx(b, 0):
                        raise Bad('binary header')
                    self.wide = n == 9
                else:
                    raise Bad('header %r' % k)
                return b[0], int.from_bytes(b[1:5], 'little')
            last = c

    def data(self):                             # a subpacket after a binary header: bytes, its end
        b = bytearray()
        while True:
            c = self.zdle()
            if isinstance(c, tuple):
                break
            b.append(c)
        e = {v: k for k, v in END.items()}[c[0]]
        f = bytes(self.zdle() for _ in range(4 if self.wide else 2))
        good = zlib.crc32(bytes(b) + e).to_bytes(4, 'little') if self.wide else binascii.crc_hqx(bytes(b) + e, 0).to_bytes(2, 'big')
        if f != good:
            raise Bad('subpacket')
        return bytes(b), c[0]


def send(ln, files, half=None, harm=None):
    """files: (name, bytes) each; half(): called in the middle of the first; harm: the subpacket to be damaged once.
    -> how many times the other side asked to go back"""
    back = 0
    ln.put(b'rz\r')
    ln.hexh(ZRQINIT)
    while ln.head()[0] != ZRINIT:
        pass
    for i, (name, b) in enumerate(files):
        ln.binh(ZFILE, 1 << 24)
        ln.sub(name.encode() + b'\0%d %o 0 0 %d %d\0' % (len(b), 1700000000, len(files) - i, sum(len(x) for _, x in files[i:])), 'W')
        t, p = ln.head()
        while t != ZRPOS:
            if t == ZSKIP:
                break
            t, p = ln.head()
        else:
            while True:
                ln.binh(ZDATA, p)
                while True:
                    n = min(1024, len(b) - p)
                    if half and p <= len(b) // 2 < p + n:
                        half()
                        half = None
                    ln.sub(b[p:p + n], 'E' if p + n == len(b) else 'G', harm == p // 1024)
                    if harm == p // 1024:
                        harm = None
                    p += n
                    if p == len(b):
                        break
                ln.hexh(ZEOF, p)
                t, q = ln.head()
                if t == ZRINIT:
                    break
                if t != ZRPOS:
                    raise Bad('%d after ZEOF' % t)
                p = q
                back += 1
    ln.hexh(ZFIN)
    while ln.head()[0] != ZFIN:
        pass
    ln.get(), ln.get()                          # its CR LF
    ln.put(b'OO')
    return back


def receive(ln):
    """one file -> name, the size told, its bytes"""
    ln.hexh(ZRINIT, 0x23 << 24)
    name, told, b = '', -1, bytearray()
    while True:
        t, p = ln.head()
        if t == ZRQINIT:
            ln.hexh(ZRINIT, 0x23 << 24)
        elif t == ZFILE:
            s, _ = ln.data()
            name, _, rest = s.partition(b'\0')
            told = int(rest.split()[0])
            ln.hexh(ZRPOS, 0)
        elif t == ZDATA:
            if p != len(b):
                raise Bad('ZDATA %d, have %d' % (p, len(b)))
            e = 'G'
            while e in 'GQ':
                s, e = ln.data()
                b += s
                if e in 'QW':
                    ln.hexh(ZACK, len(b))
        elif t == ZEOF:
            if p != len(b):
                raise Bad('ZEOF %d, have %d' % (p, len(b)))
            ln.hexh(ZRINIT, 0x23 << 24)
        elif t == ZFIN:
            ln.get(), ln.get()
            ln.hexh(ZFIN)
            if ln.get() + ln.get() != b'OO':
                raise Bad('no OO')
            return name, told, bytes(b)
