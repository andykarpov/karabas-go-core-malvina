#!/usr/bin/env python3
"""О31 sketch for approval: one «О программе» for every program:
    python3 docs/sketches/o31_about.py  ->  docs/sketches/o31-about.png
The look and the dark theme are those of o27_look.py; the icons are the programs' own."""
import os
from PIL import Image
import o27_look as L
import o28_power as P
import o24_store as ST

OD, FR, TK, DS = L.OD, L.FR, L.TK, ST.DS
R, B, W, TXT, DIM = L.R, L.B, L.W, L.TXT, L.DIM
DAW = os.path.join(L.HERE, '../../../malvina-daw/icon.png')


def icon(kind):
    if kind == 'daw' and os.path.exists(DAW):
        return DS.to4444(Image.open(DAW).convert('RGBA').resize((48, 48), Image.LANCZOS))
    return ST.app_icon(kind, 48)


def about(b, x, y, kind, name, ver, what, more=(), tail='Malvina, 2026 · GPL 3.0', title='О программе', word='Версия', mid=False):
    """the icon, the name, the version; what it is; whose pieces are in it; the licence; OK. As wide as its longest line, 340 at least"""
    lines = [(t, TXT) for t in what] + [(t, DIM) for t in more] + [(tail, DIM)]
    left = 80
    w = max([340] + [left + P.width(t) + 20 + 2 for t, _ in lines])
    if mid:
        w = max([300] + [P.width(t) + 40 for t, _ in lines])
    h = 24 + (72 if not mid else 122) + 18 * len(lines) + (6 if more else 0) + 56
    cx, cy, cw, ch = L.win(b, x, y, w, h, title, True, ('close',))
    if mid:
        put = lambda yy, t, c, f=R: L.lab(b, cx + (cw - P.width(t, f)) // 2, yy, t, c, f)
        DS.put(b, icon(kind), cx + (cw - 48) // 2, cy + 14)
        put(cy + 82, name, TXT, B)
        put(cy + 100, word + ' ' + ver, DIM)
        yy = cy + 126
    else:
        put = lambda yy, t, c, f=R: L.lab(b, cx + left, yy, t, c, f)
        DS.put(b, icon(kind), cx + 16, cy + 16)
        put(cy + 30, name, TXT, B)
        put(cy + 48, word + ' ' + ver, DIM)
        yy = cy + 74
    for k, (t, c) in enumerate(lines):
        if more and k == len(what):
            yy += 6
        put(yy, t, c)
        yy += 18
    TK.button(b, cx + (cw - 90) // 2 if mid else cx + cw - 14 - 90, cy + ch - 38, 90, 'OK', 'normal', True, default=True)
    return w, h


CHESS = ('Шахматы', '1.2', ['Против компьютера, вдвоём и по сети'], ['Фигуры: Merida (A. H. Marroquin),', 'mpchess (M. Chupin), papercut (N. Anzarov)'])


def c_a():
    b = L.desk()
    about(b, 60, 60, 'paint', 'Рисовалка', '1.4', ['Рисунки PNG и BMP: кисти, заливка, текст'])
    about(b, 330, 250, 'chess', *CHESS)
    return P.finish(b, 'Шахматы', ())


def c_b():
    b = L.desk()
    about(b, 60, 60, 'paint', 'Рисовалка', '1.4', ['Рисунки PNG и BMP: кисти, заливка, текст'], mid=True)
    about(b, 410, 200, 'chess', *CHESS, mid=True)
    return P.finish(b, 'Шахматы', ())


def c_more():
    b = L.desk()
    about(b, 40, 50, 'files', 'Файлы', '1.2', ['Диски, папки, Корзина'])
    about(b, 400, 190, 'irc', 'Чат IRC', '1.1', ['Каналы irc.karabas.uk и других серверов'])
    about(b, 90, 330, 'daw', 'Malvina DAW', '1.0.1', ['MIDI-секвенсор: дорожки, ноты, ударные, запись'], tail='Andy Karpov, 2026')
    return P.finish(b, 'Malvina DAW', ())


def c_dark():
    L.TH = L.THEMES['night']
    b = L.desk()
    about(b, 60, 60, 'chess', *CHESS)
    L.S = L.SMALL
    about(b, 360, 290, 'play', 'Player', '1.0', ['Music: MOD, WAV, MP3, internet radio'], ['micromod (c) M. Cameron'], title='About', word='Version')
    L.S = L.BIG
    P.finish(b, 'Шахматы', ())
    L.TH = None
    return b


if __name__ == '__main__':
    OD.sheet('О31: «О программе» — одно окно на все программы (800×600, 1:1)',
             [('A (предлагаю): значок слева, как было у большинства', c_a()), ('B: всё по середине', c_b()),
              ('C: те, где был оранжевый знак, и программа из каталога (вид A)', c_more()), ('D: тёмная тема; по-английски, мелкий шрифт (вид A)', c_dark())],
             ['Порядок строк у всех один: значок, имя, версия, что это; чужое внутри, если есть; автор, год и лицензия.',
              'Ширина — по самой длинной строке, поэтому тексты не режутся ни на одном языке. Значок и имя программа берёт у себя, версия — та же, что в каталоге.',
              'Закрывают OK, Enter, Esc и крестик. Окон одинаковых два не бывает.'], 'o31-about.png')
