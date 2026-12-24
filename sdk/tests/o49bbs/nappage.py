#!/usr/bin/env python3
"""О54 o49bbs: NAPLPS pages of our own (the sketch's: docs/sketches/o54_naplps.py), as codes; bbssrv.py sends them.

  nappage.py menu|weather|view > FILE.NAP"""
import math
import sys

DOMAIN, TEXT, TEXTURE, PSETA, SLINER, SARCF, SARC, RECT, RECTF, SPOLYF, SETCOL, WAIT, SELCOL = 0x21, 0x22, 0x23, 0x24, 0x2B, 0x2F, 0x2E, 0x30, 0x31, 0x37, 0x3C, 0x3D, 0x3E
W, H = 640, 480
SMALL, NORMAL, MEDIUM, TALL, DOUBLE = (8, 24), (16, 24), (20, 29), (16, 48), (32, 48)


def rgb(r, g, b):
    return r, g, b


BLUE, SKY, SEA, SUN, SAND, LEAF = rgb(0, 0, 4), rgb(1, 4, 7), rgb(0, 2, 5), rgb(7, 6, 1), rgb(6, 5, 3), rgb(1, 5, 1)
WHITE, GREY, RED, ROOF, HILL, GREEN = rgb(7, 7, 7), rgb(5, 5, 5), rgb(7, 1, 1), rgb(6, 2, 1), rgb(4, 2, 6), rgb(2, 7, 2)


class Page:
    """places in dots from the top left; colours of the map are set when they are first used"""
    def __init__(self, bg=None):
        self.o = bytearray(b'\x0e')
        self.map, self.cur, self.size = [(0, 0, 0)], None, None
        self.op(DOMAIN, 3 << 2)
        self.pair(5, 5)                         # the logical pel: 1.5 dots
        if bg:
            self.rect(0, 0, W, H, bg)

    def op(self, c, *v):
        self.o.append(c)
        self.o += bytes(0x40 | x & 63 for x in v)

    def pair(self, x, y):                       # 1/2048 of the unit screen, 4 bytes
        self.o += bytes(0x40 | (x >> s & 7) << 3 | y >> s & 7 for s in (9, 6, 3, 0))

    @staticmethod
    def unit(x, y):
        return round(x * 3.2), round((H - y) * 10 / 3)

    def points(self, c, p):                     # the first absolute, the others from the one before
        self.op(c)
        a = [self.unit(*q) for q in p]
        self.pair(*a[0])
        for (x0, y0), (x1, y1) in zip(a, a[1:]):
            self.pair(x1 - x0, y1 - y0)

    def col(self, c):
        if c == self.cur:
            return
        self.cur = c
        new = c not in self.map
        if new:
            self.map.append(c)
        self.op(SELCOL, self.map.index(c) << 2)
        if new:
            r, g, b = c
            v = [(g >> k & 1) << 2 | (r >> k & 1) << 1 | b >> k & 1 for k in (2, 1, 0)]
            self.op(SETCOL, v[0] << 3 | v[1], v[2] << 3 | v[0])

    def rect(self, x0, y0, x1, y1, c, outline=False):
        self.col(c)
        self.op(PSETA)
        self.pair(*self.unit(x0, y1))
        self.op(RECT if outline else RECTF)
        self.pair(round((x1 - x0) * 3.2) - 5, round((y1 - y0) * 10 / 3) - 5)

    def poly(self, c, *p):
        self.col(c)
        self.points(SPOLYF, p)

    def line(self, c, *p):
        self.col(c)
        self.points(SLINER, p)

    def arc(self, c, *p, outline=False):
        self.col(c)
        self.points(SARC if outline else SARCF, p)

    def mask(self, k):
        self.op(TEXTURE, k << 3)

    def text(self, x, y, s, c, size=NORMAL):
        self.col(c)
        if size != self.size:
            self.size = size
            self.op(TEXT, 0, 0)
            self.pair(round(size[0] * 3.2), round(size[1] * 10 / 3))
        self.op(PSETA)
        self.pair(*self.unit(x, y + size[1]))
        self.o += b'\x0f' + s.encode('ascii') + b'\x0e'


def head(p, s, right=''):
    p.rect(0, 0, W, 24, BLUE)
    p.text(16, 0, s, WHITE)
    p.text(W - 16 - 16 * len(right), 0, right, SUN)


def foot(p, s):
    p.rect(0, H - 29, W, H - 26, SKY)
    p.text(16, H - 24, s, GREY)


def picture(p, x, y, w, h):
    def at(*q):
        return [(x + w * a, y + h * b) for a, b in q]

    def box(a, b, c, d, col):
        p.rect(round(x + w * a), round(y + h * b), round(x + w * c), round(y + h * d), col)
    p.rect(x, y, x + w, y + h, SKY)
    r = h * .13
    cx, cy = x + w * .62 + r, y + h * .23
    p.arc(SUN, (cx - r, cy), (cx + r, cy))
    p.poly(HILL, *at((0, .62), (.18, .38), (.32, .52), (.5, .30), (.78, .62)))
    p.poly(WHITE, *at((.5, .30), (.56, .373), (.5, .40), (.455, .362)))
    box(0, .62, 1, 1, SEA)
    for k in range(5):
        p.line(SKY, *at((.08 + .17 * k, .70 + .05 * (k % 3)), (.17 + .17 * k, .70 + .05 * (k % 3))))
    e = 1 if w == W else .99                    # the pel must not stick out of the frame
    p.poly(LEAF, *at((.52, 1), (.70, .74), (e, .68), (e, 1)))
    p.poly(WHITE, *at((.80, .74), (.825, .34), (.895, .34), (.92, .74)))
    for k in (.44, .60):
        box(.812, k, .908, k + .06, RED)
    box(.82, .26, .90, .34, SUN)
    p.arc(ROOF, *at((.81, .26), (.86, .18), (.91, .26)))
    p.poly(ROOF, *at((.14, .80), (.40, .80), (.35, .90), (.19, .90)))
    p.poly(WHITE, *at((.27, .50), (.27, .77), (.40, .77)))
    p.poly(SAND, *at((.255, .54), (.255, .77), (.16, .77)))


def menu():
    p = Page()
    p.rect(0, 0, W, 96, BLUE)
    p.text(16, 10, 'MALVINA', SUN, DOUBLE)
    p.text(16, 62, 'videotex service', WHITE)
    p.text(W - 16 - 16 * 10, 62, '24 DEC 26', WHITE)
    for k, s in enumerate(('News', 'Weather', 'Pictures', 'Games', 'Letters')):
        y = 124 + 48 * k
        p.rect(16, y - 4, 48, y + 28, BLUE)
        p.text(24, y, str(k + 1), SUN)
        p.text(64, y, s, WHITE)
    picture(p, 256, 116, 368, 240)
    p.rect(256, 116, 624, 356, WHITE, True)
    p.text(16, 384, 'Merry Christmas to all callers!', GREEN)
    foot(p, 'Choose 1-5   0 Goodbye')
    return p.o


def weather():
    p = Page()
    head(p, 'WEATHER: THE BAY', '1/3')
    y0 = 330
    for k in range(-1, 3):
        y = y0 - 64 * k
        p.line(GREY if k else WHITE, (80, y), (612, y))
        p.text(16, y - 12, '%3d' % (4 * k), GREY)
    for k, v in enumerate((3, 5, 6, 2, -1, -3, 1)):
        x = 92 + 75 * k
        a, b = sorted((y0, y0 - 16 * v))
        if v < 0:
            p.mask(2)
        p.rect(x, a, x + 48, b, SKY if v < 0 else rgb(7, 3, 1))
        if v < 0:
            p.mask(0)
            p.rect(x, a, x + 48, b, SKY, True)
        p.text(x + 8, 408, 'ThFrSaSuMoTuWe'[2 * k:2 * k + 2], WHITE)
    p.text(16, 48, 'NOW', SUN, TALL)
    p.text(80, 48, '3C', WHITE, DOUBLE)
    p.text(168, 48, 'Light rain,', WHITE)
    p.text(168, 72, 'wind W 12 km/h', WHITE)
    p.arc(WHITE, (526, 74), (594, 74), outline=True)

    def at(r, t):
        return 560 + r * math.cos(t + .17), 74 + r * math.sin(t + .17)
    p.poly(RED, at(26, 3.05), at(26, 3.23), at(12, -.2), at(12, .2))
    p.poly(RED, at(28, 0), at(14, 1.1), at(14, -1.1))
    foot(p, '9 Next   7 Menu   0 Top')
    return p.o + b'\x1b\\'                     # the cursor on, steady


def view():                                     # a pause of 6 s before the words
    p = Page()
    picture(p, 0, 0, W, H)
    p.op(WAIT, 0, 60)
    p.text(24, 24, 'THE OLD LIGHT', WHITE, MEDIUM)
    p.text(24, 60, 'drawn by hand, 1984', WHITE, SMALL)
    return p.o


if __name__ == '__main__':
    sys.stdout.buffer.write({'menu': menu, 'weather': weather, 'view': view}[sys.argv[1]]())
