"""О59.3: a page as a picture in tiles of 128 x 128, for «Норка»: only those it has not yet.

The answer to /p (big-endian): "MVT1", then records: u32 length, u16 length unpacked, a zlib stream; a length of 0 ends it.
  the first:  u32 session, u16 number of the answer, u16 flags (1: forget all the tiles, 2: another page, 4: the page scrolled itself),
              u32 where to, u16 width, u32 height,
              u16 the first row of tiles, u16 rows, u16 columns, u16 places; the slot of each tile of the rows, + 1 (u16);
              u16 length, the title; u16 length, the address (UTF-8); the places: u16 x, u32 y, u16 w, u16 h,
              u16 kind (1 to press, 2 a text field, 3 a password, 4 a list)
  the others: u16 slot, u16 w, u16 h, u16 colours; the colours (RGB565), a byte a pixel
The session remembers which tiles went out. The machine tells the last answer that came whole ("a"): the tiles of a later one
are taken as not sent."""
import secrets
import struct
import threading
import time
import zlib

import numpy as np
from PIL import Image

T = 128
SLOTS = 400                                     # the tiles the machine keeps: 32 KB each in its video memory
SESSIONS, IDLE = 4, 1800
MOST = 220000                                   # bytes of an answer: the machine has a buffer of 300 KB
LOCK = threading.Lock()


def colours(a):
    a = np.asarray(a).astype(np.uint16)
    return (a[..., 0] >> 3) << 11 | (a[..., 1] >> 2) << 5 | a[..., 2] >> 3


def tile(im, most=256):
    """w, h, colours, the colours and the pixels: as they are, else 64 colours, else 256 where 64 are seen (photographs)"""
    v = colours(im)
    u, ix = np.unique(v, return_inverse=True)
    if len(u) > 64:
        src = np.asarray(im).astype(np.int32)
        for k in (64, 256) if most > 64 else (most,):
            q = im.quantize(k, dither=Image.Dither.NONE)
            pal = np.array((q.getpalette() or []) + [0] * 768, np.uint8)[:3 * k].reshape(-1, 3)
            i = np.asarray(q)
            if k == 64 and ((pal[i].astype(np.int32) - src) ** 2).mean() < 12:
                break
        if len(u) > k:
            u, ix = colours(pal), i
    return struct.pack('>HHH', im.width, im.height, len(u)) + u.astype('>u2').tobytes() + ix.astype(np.uint8).tobytes()


class Session:
    def __init__(self, page, w, h):
        self.id, self.page, self.w, self.h = secrets.randbelow(1 << 31) + 1, page, w, h
        self.zoom, self.nav = 100, None
        self.n, self.asked, self.used = 0, 0, time.time()
        self.forget()

    def forget(self):
        self.have, self.free, self.late = {}, list(range(SLOTS)), {}    # tile -> slot; answers not confirmed: number -> their tiles
        self.wiped = 0                          # the answer that says so

    def heard(self, a):
        """a: the last answer that came whole; True: "forget all" did not reach the machine, to be said again"""
        if self.wiped > a:
            self.forget()
            return True
        for n in list(self.late):
            tiles = self.late.pop(n)
            for t in tiles if n > a else ():
                self.free.append(self.have.pop(t))
        return False

    def gone(self, slots):
        """the machine had no room and let these tiles go"""
        for t in [t for t, k in self.have.items() if k in slots]:
            self.free.append(self.have.pop(t))


class Tiles:
    """browser: () -> what has open(w, h, lang) -> a page with go, info, shot, click, text, size, close (chrome.py, or a test's)"""
    def __init__(self, browser):
        self.make, self.browser, self.all = browser, None, {}

    def drop(self, s):
        self.all.pop(s.id, None)
        s.page.close()

    def stop(self):
        self.all.clear()
        if self.browser:
            self.browser.close()
        self.browser = None

    def sweep(self):
        """the sessions left alone go, with their cookies; the last one takes the browser along"""
        for s in [s for s in self.all.values() if time.time() - s.used > IDLE or s.n >= 65000]:
            self.drop(s)
        if self.browser and not self.all:
            self.stop()

    def session(self, w, h, lang):
        while len(self.all) >= SESSIONS:
            self.drop(min(self.all.values(), key=lambda s: s.used))
        if not self.browser:
            self.browser = self.make()
        s = Session(self.browser.open(w, h, lang), w, h)
        self.all[s.id] = s
        return s

    def answer(self, q, lang):
        """q: s, a, w, h, y, z (the zoom, per cent), x (the slots let go, two digits of base 36 each), u (open), c = "x,y" (press), t (type); -> bytes, or None: no such session"""
        self.sweep()
        num = lambda k, lo, hi, d: min(hi, max(lo, int(q[k]))) if q.get(k, '').isdigit() else d
        w, h, y, z = num('w', 200, 1024, 726), num('h', 100, 768, 454), num('y', 0, 30000, 0), num('z', 50, 200, 100)
        s = self.all.get(num('s', 0, 1 << 31, 0))
        flags = 0
        if not s:
            if not q.get('u'):
                return None
            s = self.session(w, h, lang)
            flags = 1
        s.used = time.time()
        k = num('k', 0, 1 << 31, s.asked + 1)   # the machine's own count: one that was given up may come here after the next
        if k <= s.asked:
            return None
        s.asked = k
        flags |= s.heard(num('a', 0, 65535, 0))
        if len(q.get('x', '')) % 2 == 0 and q.get('x', '').isalnum() and q['x'].isascii():
            s.gone({int(q['x'][j:j + 2], 36) for j in range(0, len(q['x']), 2)})
        if 'r' in q:                            # the machine has let its tiles go
            s.forget()
            flags |= 1
        if (w, h, z) != (s.w, s.h, s.zoom):
            s.page.size(w, h, z)
            s.w, s.h, s.zoom = w, h, z
        if q.get('u'):
            s.page.go(q['u'])
            flags |= 2
        elif q.get('c'):
            x, cy = (int(v) for v in q['c'].split(','))
            under = y >= T and s.page.covered(x, cy)    # not pressed: the machine is shown the window that lies there, at the top
            if under:
                s.page.at = 0
            elif s.page.click(x, cy):
                flags |= 2
            if 't' in q and not under and not flags & 2 and s.page.text(q['t']):
                flags |= 2
        i = s.page.info()
        if i.get('nav') != s.nav:               # also by itself, between two questions
            flags |= 2
        s.nav = i.get('nav')
        at = 0
        if q.get('c') or (q.get('u') and not y):
            at = min(s.page.at, max(0, i['h'] - h))
            if at or (q.get('c') and under):
                flags |= 4
            y = at if flags & 6 else y
        y = min(y, max(0, i['h'] - h))
        row, end, cols = y // T, min(-(-i['h'] // T), -(-(y + h) // T)), -(-w // T)
        y0, y1 = row * T, min(end * T, i['h'])
        im = s.page.shot(y0, y1)
        cells = [tile(im.crop((x, r, min(x + T, w), min(r + T, y1 - y0)))) for r in range(0, y1 - y0, T) for x in range(0, w, T)]
        new = [c for c in dict.fromkeys(cells) if c not in s.have]
        if sum(len(zlib.compress(c, 1)) for c in new) > MOST:            # all photographs: fewer colours
            cells = [tile(im.crop((x, r, min(x + T, w), min(r + T, y1 - y0))), 16) for r in range(0, y1 - y0, T) for x in range(0, w, T)]
            new = [c for c in dict.fromkeys(cells) if c not in s.have]
        if len(new) > len(s.free):
            s.forget()
            flags |= 1
            new = list(dict.fromkeys(cells))
        for c in new:
            s.have[c] = s.free.pop(0)
        s.n += 1
        s.late[s.n] = new
        if flags & 1:
            s.wiped = s.n
        o = sorted((p for p in i['o'] if y0 <= max(0, p[1]) < y1 and p[1] + p[3] > 0 and p[0] < w and p[0] + p[2] > 0), key=lambda p: (max(0, p[1]) // 8, p[0]))[:700]
        title, url = i['title'].encode()[:150], i['url'].encode()[:1000]
        b = struct.pack('>IHHIHIHHHH', s.id, s.n, flags, at, w, i['h'], row, end - row, cols, len(o)) + struct.pack('>%dH' % len(cells), *(s.have[c] + 1 for c in cells))
        b += struct.pack('>H', len(title)) + title + struct.pack('>H', len(url)) + url
        b += b''.join(struct.pack('>HIHHH', max(0, px), max(0, py), min(w, pw), min(2000, ph), k) for px, py, pw, ph, k in o)
        out = [b] + [struct.pack('>H', s.have[c]) + c for c in new]
        return b'MVT1' + b''.join(struct.pack('>IH', len(z), len(x)) + z for x, z in ((x, zlib.compress(x, 9)) for x in out)) + b'\0\0\0\0'
