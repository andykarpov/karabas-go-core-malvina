#!/usr/bin/env python3
"""greets.txt -> art/greet.c: the letters used (two sizes, 4 bits a pixel: 0 nothing, 1..5 the outline coming in, 6..15
from the outline to the face) and where each stands. Usage: mkgreet.py greets.txt out.c   (Liberation Sans Bold, OFL)"""
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont
BOLD = '/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf'
W, VIEW = 500, 520                                       # the window of the text
SIZES = [(30, 44, 33), (21, 30, 22)]                     # the font, the cell's height, its base line
FONT = [ImageFont.truetype(BOLD, s[0]) for s in SIZES]
PAD = 3
place, y = [], VIEW                                      # it comes from under the window
def line(t, size, style, step):
    global y
    f = FONT[size]; w = f.getlength(t)
    assert w <= W - 8, (t, w)
    x = (W - w) / 2
    for i, ch in enumerate(t):
        if ch not in ' \u00a0': place.append((size, ch, round(x + f.getlength(t[:i])) - PAD, y, style))
    y += step
for l in open(sys.argv[1], encoding='utf-8'):
    l = l.rstrip('\n')
    if not l or l[0] == '#': continue
    if l == '-': y += 34
    elif l[0] == 'B': y += 16; line(l[2:], 0, 0, 38)
    elif l[0] == 'N': line(l[2:], 1, 1, 28)
    elif l[0] == 'T':
        y += 8
        def wrap(lim):
            out, cur = [], ''
            for w in l[2:].replace(' —', '\u00a0—').split(' '):
                if cur and FONT[1].getlength(cur + ' ' + w) > lim: out.append(cur); cur = w
                else: cur = (cur + ' ' + w).strip()
            return out + [cur]
        lim = W - 30; n = len(wrap(lim))                  # as few lines as fit, all about as long
        while len(wrap(lim - 4)) == n and lim > 200: lim -= 4
        for c in wrap(lim): line(c, 1, 2, 30)
    else: raise SystemExit('? ' + l)
stop = y + 10 - VIEW + (VIEW - 100) // 2                  # where it stops: the last words in the middle
glyphs, data, ofs, gw = {}, [], [0], []
for s, ch, x, yy, st in place:
    if (s, ch) in glyphs: continue
    glyphs[s, ch] = len(glyphs)
    w = (int(FONT[s].getlength(ch)) + 2 * PAD + 3) // 2 * 2
    K = 4                                                 # drawn four times as large: the outline is even
    big = Image.new('L', (w * K, SIZES[s][1] * K), 0)
    ImageDraw.Draw(big).text((PAD * K, SIZES[s][2] * K), ch, font=ImageFont.truetype(BOLD, SIZES[s][0] * K), fill=255, anchor='ls')
    edge = big.filter(ImageFilter.MaxFilter(2 * 2 * K + 1)).filter(ImageFilter.GaussianBlur(2))
    f = np.asarray(big.resize((w, SIZES[s][1]), Image.BOX), float) / 255
    e = np.maximum(np.asarray(edge.resize((w, SIZES[s][1]), Image.BOX), float) / 255, f)
    v = np.where(f > .05, np.clip(5 + np.round(f * 10), 6, 15), np.round(e * 5)).astype(int)
    data += list((v[:, 0::2] << 4 | v[:, 1::2]).flatten()); ofs.append(len(data)); gw.append(w)
with open(sys.argv[2], 'w') as f:
    f.write('/* made by tools/mkgreet.py from greets.txt: do not edit */\n#include "finale.h"\n')
    f.write('const int greet_n = %d, greet_h = %d, greet_stop = %d;\n' % (len(place), y + VIEW, stop))
    def arr(t, n, d):
        f.write('const %s %s[] = {\n' % (t, n))
        for i in range(0, len(d), 32): f.write(','.join(map(str, d[i:i + 32])) + ',\n')
        f.write('};\n')
    arr('uint8_t', 'greet_font', data); arr('uint32_t', 'greet_ofs', ofs); arr('uint8_t', 'greet_w', gw)
    f.write('const greet_t greet[] = {\n' + ''.join('{%d,%d,%d,%d,%d},\n' % (x, yy, glyphs[s, ch], SIZES[s][1], st) for s, ch, x, yy, st in place) + '};\n')
    dg = [glyphs.get((1, c), -1) for c in '0123456789']
    # the line at the bottom: its own words, the same letters' look
    t = 'СВОБОДНО ТАКТОВ ПРОЦЕССОРА'
    def strip(t, w=None):
        ff = ImageFont.truetype(BOLD, 17); w = w or (int(ff.getlength(t)) + 4) // 2 * 2
        m = Image.new('L', (w, 24), 0); ImageDraw.Draw(m).text((w / 2, 18), t, font=ff, fill=255, anchor='ms')
        v = (np.asarray(m, int) + 8) // 17
        return w, list((v[:, 0::2] << 4 | v[:, 1::2]).flatten())
    w, d = strip(t); f.write('const int free_w = %d;\n' % w); arr('uint8_t', 'free_text', d)
    arr('uint8_t', 'free_digit', sum((strip(c, 12)[1] for c in '0123456789 %'), []))
print('letters', len(place), 'glyphs', len(glyphs), 'font bytes', len(data), 'rows', y + VIEW, 'stop', stop)
