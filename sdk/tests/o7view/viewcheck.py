#!/usr/bin/env python3
"""О7.3 o7view: the pictures of the test and its frames of View.mvx drawn again here, pixel by pixel.
  viewcheck.py make <dir> <tjref>          the pictures (a.png, b.bmp, c.jpg, z.png, notes.txt) and c.jpg's pixels
  viewcheck.py check <dir> <frames dir> <run output> <fonts dir>
The window as apps/view/view.c draws it: the picture (its RGB565 as the loader makes it, zoomed by the centre rule
with rounded averages), the dark field, the bars, the line under it in Russian."""
import os
import struct
import subprocess
import sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
for d in ('o7img', 'o4ui', 'o4font', 'o4desk'):
    sys.path.insert(0, os.path.join(HERE, '..', d))
import imgcheck as IC  # noqa: E402
import uicheck as UC  # noqa: E402
from mvfdraw import font  # noqa: E402

W0, H0, LINE_H, BAR = 560, 376, 26, 14
DARK, PAGE, SEP, DIM = 0xFF1E2024, 0xFFF7F7F7, 0xFFD2D6DC, 0xFF606874
TRACK, TH_T, TH_B = 0xFFECEEF2, 0xFFC8CED8, 0xFFB0B8C4
NB = ' '
NAMES = ['a.png', 'b.bmp', 'c.jpg', 'z.png']


def pic_a():
    return [[((x * 255) // 899, (y * 255) // 500, ((x // 7) * 37 + (y // 5) * 23) & 255) for x in range(900)] for y in range(501)]


def pic_b():
    return [[(x * 255 // 699) << 16 | ((x ^ y) & 255) << 8 | (y * 255 // 449) for x in range(700)] for y in range(450)]


def make(d, tjref):
    os.makedirs(d, exist_ok=True)
    open(os.path.join(d, 'a.png'), 'wb').write(IC.png(900, 501, 2, 8, pic_a(), filters=[0, 1, 2, 3, 4]))
    open(os.path.join(d, 'b.bmp'), 'wb').write(IC.bmp(700, 450, 24, pic_b()))   # bottom up, over the window: reduced
    from PIL import Image
    im = Image.new('RGB', (200, 120))
    px = im.load()
    for y in range(120):
        for x in range(200):
            px[x, y] = (x + y, 255 - x, (x * y) & 255)
    im.save(os.path.join(d, 'c.jpg'), quality=90, subsampling=2)
    open(os.path.join(d, 'z.png'), 'wb').write(b'not a picture')
    open(os.path.join(d, 'notes.txt'), 'w').write('not shown\n')
    out = subprocess.run([tjref, os.path.join(d, 'c.jpg'), '0'], capture_output=True, check=True).stdout
    open(os.path.join(d, 'c.rgb'), 'wb').write(out)


def to565(rgb):
    """h x w x 3 of 8 bits: the loader's truncation, as fields"""
    a = np.asarray(rgb, np.int32)
    return np.dstack([a[..., 0] >> 3, a[..., 1] >> 2, a[..., 2] >> 3])


def pictures(d):
    a = to565(pic_a())
    b = np.array(pic_b(), np.int32)
    b = to565(np.dstack([b >> 16 & 255, b >> 8 & 255, b & 255]))
    raw = open(os.path.join(d, 'c.rgb'), 'rb').read()
    nl = raw.index(b'\n')
    w, h = map(int, raw[:nl].split())
    c = to565(np.frombuffer(raw[nl + 1:], np.uint8).reshape(h, w, 3))
    return {'a.png': a, 'b.bmp': b, 'c.jpg': c}


def reduce(src, dw, dh):
    """view.c's red_rows_to: the centre rule, rounded averages of the fields"""
    ih, iw = src.shape[:2]
    xm = ((2 * np.arange(iw) + 1) * dw) // (2 * iw)
    ym = ((2 * np.arange(ih) + 1) * dh) // (2 * ih)
    acc = np.zeros((dh, dw, 3), np.int64)
    np.add.at(acc, (ym[:, None], xm[None, :]), src)
    cnt = np.zeros((dh, dw), np.int64)
    np.add.at(cnt, (ym[:, None], xm[None, :]), 1)
    out = np.zeros((dh, dw, 3), np.int32)
    ok = cnt > 0
    out[ok] = ((acc[ok] + (cnt[ok] // 2)[:, None]) // cnt[ok][:, None]).astype(np.int32)
    return out


def size_text(v):
    if v < 1024:
        return '%d%sБ' % (v, NB)
    if v < 1024 * 1024:
        return '%d%sКБ' % ((v + 1023) >> 10, NB)
    t = ((v >> 10) * 10 + 512) >> 10
    return '%d%sМБ' % ((t + 5) // 10, NB) if t >= 100 else '%d,%d%sМБ' % (t // 10, t % 10, NB)


class View:
    """view.c's state and drawing"""

    def __init__(self, d, pics):
        self.d, self.pics = d, pics
        self.ww, self.wh = W0, H0
        self.fit, self.pct, self.sx, self.sy = 1, 100, 0, 0
        self.aw = self.ah = 0

    def open(self, k):
        self.k, self.fit, self.sx, self.sy = k, 1, 0, 0
        p = self.pics.get(NAMES[k])
        self.src = p
        self.iw, self.ih = (p.shape[1], p.shape[0]) if p is not None else (0, 0)
        self.zoom_size()
        self.layout()

    def zoom_size(self):
        iw, ih, mw, mh = self.iw, self.ih, self.ww, self.wh - LINE_H
        if not iw:
            self.dw = self.dh = 0
            return
        if self.fit:
            if iw <= mw and ih <= mh:
                dw, dh = iw, ih
            elif iw * mh >= ih * mw:
                dw, dh = mw, (ih * mw + iw // 2) // iw
            else:
                dw, dh = (iw * mh + ih // 2) // ih, mh
        else:
            dw, dh = (iw * self.pct + 50) // 100, (ih * self.pct + 50) // 100
        self.dw, self.dh = max(dw, 1), max(dh, 1)

    def shown_pct(self):
        return (self.dw * 100 + self.iw // 2) // self.iw if self.iw else 100

    def layout(self):
        self.aw, self.ah = self.ww, self.wh - LINE_H
        self.hbar = self.vbar = 0
        for _ in range(2):
            if not self.hbar and self.dw > self.aw:
                self.hbar, self.ah = 1, self.ah - BAR
            if not self.vbar and self.dh > self.ah:
                self.vbar, self.aw = 1, self.aw - BAR
        mx, my = self.dw - self.aw, self.dh - self.ah
        self.sx = max(min(self.sx, mx), 0)
        self.sy = max(min(self.sy, my), 0)

    def zoom(self, f, p):
        cx = (self.sx + self.aw // 2) * 1000 // self.dw if self.dw else 500
        cy = (self.sy + self.ah // 2) * 1000 // self.dh if self.dh else 500
        self.fit, self.pct = f, p
        self.zoom_size()
        self.layout()
        self.sx = cx * self.dw // 1000 - self.aw // 2
        self.sy = cy * self.dh // 1000 - self.ah // 2
        self.layout()

    def smaller(self):
        now = self.shown_pct() if self.fit else self.pct
        for s in (67, 50, 33, 25):
            if s < now:
                self.zoom(0, s)
                return

    def scroll(self, dx, dy):
        self.sx += dx
        self.sy += dy
        self.layout()

    @staticmethod
    def thumb(ln, total, vis, off):
        i = ln - 4
        size = min(max(i * vis // total, 16), i)
        pos = (i - size) * off // (total - vis) if total > vis else 0
        return pos, size

    def draw(self, F):
        S = UC.Surf(self.ww, self.wh)
        self.layout()
        S.rect(0, 0, self.aw, self.ah, DARK)
        if self.src is not None:
            disp = self.src if (self.dw, self.dh) == (self.iw, self.ih) else reduce(self.src, self.dw, self.dh)
            x = (self.aw - self.dw) // 2 if self.dw <= self.aw else 0
            y = (self.ah - self.dh) // 2 if self.dh <= self.ah else 0
            cw, ch = min(self.dw, self.aw), min(self.dh, self.ah)
            fx = 0 if self.dw <= self.aw else self.sx
            fy = 0 if self.dh <= self.ah else self.sy
            S.a[y:y + ch, x:x + cw] = disp[fy:fy + ch, fx:fx + cw]
        if self.vbar:
            S.rect(self.aw, 0, BAR, self.ah, TRACK)
            S.rect(self.aw, 0, 1, self.ah, SEP)
            p, z = self.thumb(self.ah, self.dh, self.ah, self.sy)
            S.grad(self.aw + 3, 2 + p, 9, z, TH_T, TH_B)
        if self.hbar:
            S.rect(0, self.ah, self.aw, BAR, TRACK)
            S.rect(0, self.ah, self.aw, 1, SEP)
            p, z = self.thumb(self.aw, self.dw, self.aw, self.sx)
            S.grad(2 + p, self.ah + 3, z, 9, TH_T, TH_B)
        if self.hbar and self.vbar:
            S.rect(self.aw, self.ah, BAR, BAR, TRACK)
        y = self.wh - LINE_H
        S.rect(0, y, self.ww, LINE_H, PAGE)
        S.rect(0, y, self.ww, 1, SEP)
        name = NAMES[self.k]
        sz = size_text(os.path.getsize(os.path.join(self.d, name)))
        if self.src is not None:
            left = '%s — %d × %d, %s · %d из %d' % (name, self.iw, self.ih, sz, self.k + 1, len(NAMES))
            right = 'Масштаб: по окну (%d %%)' % self.shown_pct() if self.fit else 'Масштаб: %d %%' % self.pct
        else:
            left = '%s — %s · %d из %d' % (name, sz, self.k + 1, len(NAMES))
            right = 'Не картинка'
        rw = UC.width(F, right.encode())
        S.text(F, 10, y + 17, left.encode(), DIM)
        S.text(F, self.ww - 10 - rw, y + 17, right.encode(), DIM)
        return S


def check(d, fdir, run, fonts):
    F = font(fonts, 'LiberationSans', 'Regular', 12)
    pics = pictures(d)
    v = View(d, pics)
    want = {}
    v.open(0)
    want['v1'] = v.draw(F)
    v.zoom(0, 100)
    want['v2'] = v.draw(F)
    v.scroll(0, 40)
    v.scroll(0, 40)
    v.scroll(40, 0)
    want['v3'] = v.draw(F)
    v.smaller()
    want['v4'] = v.draw(F)
    v.smaller()
    v.smaller()
    want['v9'] = v.draw(F)
    v.open(1)
    want['v5'] = want['v8'] = v.draw(F)
    v.open(3)
    want['v6'] = v.draw(F)
    v.open(2)
    want['v7'] = v.draw(F)
    at = {}
    for ln in open(run, encoding='utf-8', errors='replace').read().split('\n'):
        p = ln.split()
        if len(p) == 4 and p[0] == 'VIEWSHOT':
            at[p[1]] = (int(p[2]), int(p[3]))
    bad = 0
    for name in sorted(want):
        if name not in at:
            print('viewcheck: no frame %s' % name)
            bad += 1
            continue
        bad += UC.compare(fdir, name, at[name][0], at[name][1], want[name], 'view')
    if bad:
        sys.exit(1)
    print('viewcheck: %d frames (by the window 62 %%, 100 %% with the bars, scrolled, 67 %%, 33 %%, a BMP (bottom up, reduced) and a JPEG in the '
          'middle, not a picture, after a stopped load) the same as drawn here, pixel by pixel' % len(want))


if __name__ == '__main__':
    if sys.argv[1] == 'make':
        make(sys.argv[2], sys.argv[3])
    else:
        check(*sys.argv[2:6])
