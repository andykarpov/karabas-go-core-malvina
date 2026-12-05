#!/usr/bin/env python3
"""О5 sketch for approval: the terminal window (a program of its own: VT100 / ANSI, UTF-8, the Lua shell in it).
80 x 25 cells of Liberation Mono 13 (8 x 16, the committed sdk/fonts/LiberationMono-13.mvf), 4 pixels of
margin, a scroll bar of the ui library (16, flat arrows) for the scrollback, in the approved frame style.
Over a real frame of the desktop (o4demo in the emulator). Two themes:
    A  dark:  background #1E2228, text #D0D4DA
    B  light: background #FAFAF8, text #282C32 (the editor's page)
Each with the 16 colours of its palette (ANSI 0-15), a block cursor, a selection; below, the cursor shapes
(block, underline, bar) at 4 x.

    python3 docs/sketches/o5_term.py <desktop frame.png>  ->  docs/sketches/o5-term.png
"""
import os
import sys
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o4_frame as FR   # noqa: E402

MONO = FR.L + 'LiberationMono-Regular.ttf'
MONOB = FR.L + 'LiberationMono-Bold.ttf'
CW, CH, COLS, ROWS, PAD, SB = 8, 16, 80, 25, 4, 16
W, H = 800, 600

THEMES = {
    'A': dict(bg=(0x1E, 0x22, 0x28), fg=(0xD0, 0xD4, 0xDA), sel=(0x3C, 0x5A, 0x8C), cur=(0xD0, 0xD4, 0xDA), sb=(0x2A, 0x2F, 0x37),
              thumb=(0x55, 0x5D, 0x6A), arrow=(0x9A, 0xA2, 0xAE),
              pal=[(0x1E, 0x22, 0x28), (0xE0, 0x6C, 0x6C), (0x8C, 0xC8, 0x6E), (0xE0, 0xB8, 0x5C), (0x6C, 0x9C, 0xE8), (0xC0, 0x84, 0xD8), (0x5C, 0xC0, 0xC8), (0xD0, 0xD4, 0xDA),
                   (0x5A, 0x62, 0x6E), (0xFF, 0x8C, 0x8C), (0xAC, 0xE8, 0x8E), (0xFF, 0xD8, 0x7C), (0x8C, 0xBC, 0xFF), (0xE0, 0xA4, 0xF8), (0x7C, 0xE0, 0xE8), (0xFF, 0xFF, 0xFF)]),
    'B': dict(bg=(0xFA, 0xFA, 0xF8), fg=(0x28, 0x2C, 0x32), sel=(0xB8, 0xD0, 0xF0), cur=(0x28, 0x2C, 0x32), sb=(0xEE, 0xEF, 0xF1),
              thumb=(0xB4, 0xBA, 0xC4), arrow=(0x60, 0x66, 0x70),
              pal=[(0x28, 0x2C, 0x32), (0xC0, 0x30, 0x30), (0x2E, 0x8A, 0x2E), (0xA0, 0x70, 0x00), (0x2A, 0x5C, 0xB8), (0x8C, 0x3C, 0xA8), (0x1C, 0x84, 0x8C), (0xB4, 0xBA, 0xC4),
                   (0x6A, 0x70, 0x7A), (0xE0, 0x48, 0x48), (0x3C, 0xA8, 0x3C), (0xC8, 0x90, 0x10), (0x40, 0x78, 0xD8), (0xAC, 0x54, 0xC8), (0x28, 0xA4, 0xAC), (0xFA, 0xFA, 0xF8)]),
}

# the session: segments (text, palette index or None = the text colour, bold)
P = ('/disk> ', 4, True)
SESSION = [
    [('Malvina 0.1, Lua 5.4.4. help — справка, Ctrl+D — выход', 8, False)],
    [P, ('ls', None, False)],
    [('System/  Fonts/  ', 4, True), ('lua.mvx  AUTORUN.MVX  ', 2, False), ('отчёт.txt  заметки.lua', None, False)],
    [P, ('ls -l | grep mvx > /ram/list.txt', None, False)],
    [P, ('cat /ram/list.txt', None, False)],
    [('-rw-  163380  2026-12-05 23:48  lua.mvx', None, False)],
    [('-rw-  206940  2026-12-05 23:48  AUTORUN.MVX', None, False)],
    [P, ('x = 6 * 7', None, False)],
    [P, ('print(x, x / 4, x // 4, #"привет")', None, False)],
    [('42      10.5    10      12', None, False)],
    [P, ("for _, v in ipairs({'а', 'б', 'в'}) do io.write(v, ' ') end print()", None, False)],
    [('а б в', None, False)],
    [P, ('cat /ram/nope.txt', None, False)],
    [('cat: /ram/nope.txt: нет такого файла', 1, False)],
    [P, ('ps', None, False)],
    [('  PID  ПАМЯТЬ  ИМЯ', 8, True)],
    [('    1    12 KB  fs', None, False)],
    [('    2    48 KB  wm', None, False)],
    [('  258   164 KB  terminal', None, False)],
    [('  261   280 KB  lua', None, False)],
    [P, ('', None, False)],
]
SEL = (5, 32, 39)       # row, first col, last col + 1: "lua.mvx" selected


def rect(buf, x, y, w, h, c):
    buf[y:y + h, x:x + w] = FR.q(c)


def term(buf, th, x0, y0, name, focus=True):
    T = THEMES[th]
    cw, chh = PAD * 2 + COLS * CW + SB, PAD * 2 + ROWS * CH
    w, h = cw + 2, chh + 2 + FR.TB
    FR.shadow(buf, (x0, y0, w, h))
    FR.window(buf, FR.STYLES[1], x0, y0, w, h, name, focus)
    cx, cy = x0 + 1, y0 + 1 + FR.TB
    rect(buf, cx, cy, cw, chh, T['bg'])
    tx, ty = cx + PAD, cy + PAD
    for r, segs in enumerate(SESSION):
        c = 0
        for s, col, bold in segs:
            if r == SEL[0]:
                pass
            for ch in s:
                if r == SEL[0] and SEL[1] <= c < SEL[2]:
                    rect(buf, tx + c * CW, ty + r * CH, CW, CH, T['sel'])
                fg = T['fg'] if col is None else T['pal'][col]
                FR.text(buf, MONOB if bold else MONO, 13, tx + c * CW, ty + r * CH + 12, ch, fg)
                c += 1
        if r == len(SESSION) - 1:              # the cursor: a block, the cell's character drawn in the background
            rect(buf, tx + c * CW, ty + r * CH, CW, CH, T['cur'])
    # the palette under the last line
    pr = ROWS - 2
    for k in range(16):
        rect(buf, tx + k * 3 * CW, ty + pr * CH + 2, 3 * CW - 4, CH - 4, T['pal'][k])
    FR.text(buf, MONO, 13, tx + 49 * CW, ty + pr * CH + 12, '<- ANSI 0..15', T['pal'][8])
    # the scroll bar: the scrollback (500 lines), at its end
    sx = cx + cw - SB
    rect(buf, sx, cy, SB, chh, T['sb'])
    tri(buf, sx + 4, cy + 6, T['arrow'], up=True)
    tri(buf, sx + 4, cy + chh - 10, T['arrow'], up=False)
    th_h = max(16, (chh - 32) * ROWS // 500)
    rect(buf, sx + 4, cy + chh - 16 - th_h - 2, SB - 8, th_h, T['thumb'])
    return w, h


def tri(buf, x, y, c, up):
    for j in range(4):
        k = j if up else 3 - j
        rect(buf, x + 4 - k, y + j, 2 * k + 1, 1, c)


def cursors(buf, th, x0, y0):
    T = THEMES[th]
    for i, kind in enumerate(('блок', 'черта', 'полоса')):
        big = np.zeros((CH, CW * 3, 3), np.int32)
        big[:] = FR.q(T['bg'])
        FR.text(big, MONO, 13, 0, 12, 'ab', T['fg'])
        if kind == 'блок':
            big[:, CW:2 * CW] = FR.q(T['cur'])
            FR.text(big, MONO, 13, CW, 12, 'b', T['bg'])
        elif kind == 'черта':
            big[CH - 2:, CW:2 * CW] = FR.q(T['cur'])
        else:
            big[:, CW:CW + 2] = FR.q(T['cur'])
        z = np.repeat(np.repeat(big, 4, 0), 4, 1)
        x = x0 + i * (CW * 12 + 40)
        buf[y0:y0 + z.shape[0], x:x + z.shape[1]] = z
        FR.text(buf, FR.REG, 13, x, y0 + z.shape[0] + 16, kind, (30, 34, 40))


def main():
    frame = np.asarray(Image.open(sys.argv[1]).convert('RGB')).astype(np.int32)
    panels = []
    for th in ('A', 'B'):
        buf = frame.copy()
        term(buf, th, 40, 46, 'Терминал')
        head = np.full((30, W, 3), 0xF4, np.int32)
        FR.text(head, FR.BOLD, 14, 10, 20, {'A': 'A: тёмная', 'B': 'B: светлая'}[th] + ' — 80 × 25, Liberation Mono 13 (8 × 16), окно 666 × 434', (30, 34, 40))
        cur = np.full((100, W, 3), 0xF4, np.int32)
        cursors(cur, th, 10, 6)
        panels += [head, buf, cur]
    Image.fromarray(np.concatenate(panels).clip(0, 255).astype(np.uint8)).save(os.path.join(HERE, 'o5-term.png'))


if __name__ == '__main__':
    main()
