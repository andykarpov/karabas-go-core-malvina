#!/usr/bin/env python3
"""О7.3 sketches for approval: «Просмотр» (apps/view) - its icon, the menus, the loading, 100 % with scrolling.
One sheet, 800x600 screens 1:1 in the approved look (o6_desk.py, o7_media.py's window D):
    python3 docs/sketches/o7_view.py  ->  docs/sketches/o7-view.png
    python3 docs/sketches/o7_view.py --icons sdk/apps/view/vicons.h  (and icon.png beside it)
OS-API 65 (approved 2026-12-08): the icon and the menus (Файл: Предыдущая, Следующая, Закрыть; Вид: По окну, 100 %,
Крупнее, Мельче; Справка) by a sketch before the code.
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o6_desk as O      # noqa: E402
import o7_media as M     # noqa: E402

TK, FR, DK, DS, CU, R, B = O.TK, O.FR, O.DK, O.DS, O.CU, O.R, O.B
W, H, ACC, TXT, OFF, LINE, WHITE = O.W, O.H, O.ACC, O.TXT, O.OFF, O.LINE, O.WHITE
DIM = M.DIM
DARK = (30, 32, 36)             # around the picture


def view_icon(n):
    """the viewer's icon: a picture (evening sky, sun, hills) on a rounded tile, like the player's note"""
    S = 8
    N = n * S
    P = lambda *v: [c * N / 32 for c in v]
    im = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    sky = Image.new('RGBA', (N, N))
    y = np.linspace(0, 1, N)[:, None, None]
    top, bot = np.array([70, 120, 210]), np.array([250, 180, 120])
    a = (top + (bot - top) * y) * np.ones((1, N, 1))
    sky = Image.fromarray(np.dstack([a, np.full((N, N, 1), 255)]).astype(np.uint8), 'RGBA')
    d = ImageDraw.Draw(sky)
    d.ellipse(P(18, 8, 26, 16), fill=(255, 236, 150, 255))
    d.polygon(P(2, 22, 10, 13, 17, 20, 23, 15, 30, 21, 30, 30, 2, 30), fill=(60, 120, 90, 255))
    d.polygon(P(2, 26, 12, 20, 21, 25, 30, 23, 30, 30, 2, 30), fill=(34, 80, 64, 255))
    mask = Image.new('L', (N, N), 0)
    ImageDraw.Draw(mask).rounded_rectangle(P(2, 2, 30, 30), radius=6 * N / 32, fill=255)
    im.paste(sky, (0, 0), mask)
    ImageDraw.Draw(im).rounded_rectangle(P(2, 2, 30, 30), radius=6 * N / 32, outline=(20, 24, 30, 255), width=int(N / 32))
    return im.resize((n, n), Image.LANCZOS)


def viewer(b, iw=560, ih=350, title='Просмотр — закат.jpg', left=None, right=None, x=110, y=60):
    """the viewer's window as in o7-media D: the picture, a line under it"""
    cx, cy, cw, ch = O.win(b, x, y, iw + 2, ih + 26 + 26, title, True)
    TK.rect(b, cx, cy, cw, ih, DARK)
    sy = cy + ih
    TK.rect(b, cx, sy, cw, 1, (210, 214, 220))
    FR.text(b, R, 12, cx + 10, sy + 17, left or 'закат.jpg — 1024 × 640, 182 КБ · 3 из 12', DIM)
    s = right or 'Масштаб: по окну (55 %)'
    FR.text(b, R, 12, cx + cw - 10 - FR.width(R, 12, s), sy + 17, s, DIM)
    return cx, cy, cw, ih


def hscroll(b, x, y, w, pos, size):
    """the horizontal twin of TK.scrollbar (the approved look)"""
    TK.rect(b, x, y, w, 14, (236, 238, 242))
    TK.rect(b, x, y, w, 1, (210, 214, 220))
    DK.gradv(b, x + 2 + pos, y + 3, size, 9, (200, 206, 216), (176, 184, 196))


def base(menu=None):
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ih = viewer(b)
    b[cy:cy + ih, cx:cx + cw - 2] = M.picture(cw - 2, ih)
    return b, topbar(b, menu)


def topbar(b, menu=None):
    """o7_media's bar (the speaker before RU) with a menu open"""
    mx = O.topbar(b, 'Просмотр', ('Файл', 'Вид', 'Справка'), open_menu=menu)
    TK.rect(b, W - 92, 2, 30, 20, (236, 238, 242))
    TK.label(b, W - 84, 17, 'RU', (60, 66, 74), B)
    FR.put(b, M.glyph('spk', (40, 46, 56)), W - 113, 4)
    return mx


# ------------------------------------------------------------------ cells
def cell_icon():
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], [])
    # the icon itself, 48 / 32 / 16, and 4x to look at
    x0, y0 = 120, 120
    TK.rect(b, x0 - 20, y0 - 30, 560, 300, (246, 247, 249))
    TK.frame(b, x0 - 20, y0 - 30, 560, 300, LINE, cut=False)
    TK.label(b, x0, y0 - 8, 'Значок «Просмотра» (ARGB4444)', TXT, B)
    big = DS.to4444(view_icon(48)).resize((192, 192), Image.NEAREST)
    FR.put(b, big, x0, y0 + 10)
    xx = x0 + 230
    for n in (48, 32, 16):
        DS.put(b, DS.to4444(view_icon(n)), xx, y0 + 10 + (48 - n))
        TK.label(b, xx + (n - FR.width(R, 13, str(n))) // 2, y0 + 78, str(n), DIM)
        xx += n + 30
    TK.label(b, x0 + 230, y0 + 130, '48 — Dock и «О программе»,', DIM)
    TK.label(b, x0 + 230, y0 + 150, '32 — крупные значки «Файлов»,', DIM)
    TK.label(b, x0 + 230, y0 + 170, '16 — меню «Открыть с помощью».', DIM)
    TK.label(b, x0 + 230, y0 + 200, 'Картинки в «Файлах» — свой значок', DIM)
    TK.label(b, x0 + 230, y0 + 220, 'вида «картинка», как сейчас.', DIM)
    topbar(b)
    return b


def cell_file():
    b, mx = base('Файл')
    items = [('Предыдущая', 'Влево', 'normal'), ('Следующая', 'Вправо', 'hover'), None, ('Закрыть', 'Ctrl+W', 'normal')]
    O.menu(b, mx, 24, items, w=210)
    CU.show(b, O.ARROW, mx + 120, 24 + 4 + 24 + 12)
    return b


def cell_view():
    b, mx = base('Вид')
    items = [('По окну', '0', 'checked'), ('100 %', '1', 'normal'), None,
             ('Крупнее', '+', 'hover'), ('Мельче', '−', 'normal')]
    O.menu(b, mx, 24, items, w=200)
    CU.show(b, O.ARROW, mx + 100, 24 + 4 + 24 * 2 + 8 + 12)
    return b


def cell_help():
    b, mx = base('Справка')
    O.menu(b, mx, 24, [('О программе', '', 'hover')], w=190)
    # the box it opens (as Files' «О программе»): the icon, the name, a line
    aw, ah = 320, 170
    ax, ay = (W - aw) // 2 + 60, 250
    cx, cy, cw, ch = O.win(b, ax, ay, aw, ah, 'О программе', True, buttons=('close',))
    DS.put(b, DS.to4444(view_icon(48)), cx + 16, cy + 16)
    TK.label(b, cx + 80, cy + 34, 'Просмотр', TXT, B)
    TK.label(b, cx + 80, cy + 54, 'Картинки PNG, BMP, JPEG', DIM)
    TK.label(b, cx + 80, cy + 72, 'Malvina, 2026', DIM)
    TK.button(b, cx + cw - 96, cy + ch - 40, 80, 'OK', 'normal', True, default=True)
    return b


def cell_loading():
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], [])
    cx, cy, cw, ih = viewer(b, title='Просмотр — горы.png', left='горы.png — 1024 × 640, 1,2 МБ · 4 из 12',
                            right='Загрузка… 40 %')
    pic = M.picture(cw - 2, ih)
    k = int(ih * 0.4) // 9 * 9                   # bands of 16 rows at 55 %: ~9 rows each on the screen
    b[cy:cy + k, cx:cx + cw - 2] = pic[:k]
    topbar(b)
    return b


def cell_100():
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], [])
    iw, ih = 560, 350
    cx, cy, cw, _ = viewer(b, right='Масштаб: 100 %')
    full = M.picture(1024, 640)
    ox, oy = 300, 150                            # the part shown
    b[cy:cy + ih - 14, cx:cx + iw - 14] = full[oy:oy + ih - 14, ox:ox + iw - 14]
    TK.scrollbar(b, cx + iw - 14, cy, ih - 14, int((ih - 18) * oy / 640), int((ih - 18) * (ih - 14) / 640), True)
    hscroll(b, cx, cy + ih - 14, iw - 14, int((iw - 18) * ox / 1024), int((iw - 18) * (iw - 14) / 1024))
    TK.rect(b, cx + iw - 14, cy + ih - 14, 14, 14, (236, 238, 242))
    CU.show(b, O.ARROW, cx + 300, cy + 180)
    topbar(b)
    return b


def main():
    O.sheet('О7.3, эскизы: «Просмотр» — значок, меню, загрузка, 100 % (800×600, 1:1)',
            [('A: значок «Просмотра»: картинка на скруглённой плитке (как нота у проигрывателя)', cell_icon()),
             ('B: меню «Файл»: Предыдущая (←), Следующая (→), Закрыть (Ctrl+W)', cell_file()),
             ('C: меню «Вид»: По окну 0, 100 % 1, Крупнее +, Мельче −; галочка — текущий', cell_view()),
             ('D: «Справка» — «О программе»', cell_help()),
             ('E: загрузка: полосы сверху вниз, в строке «Загрузка… 40 %»; ← → и закрытие прерывают', cell_loading()),
             ('F: 100 %: картинка больше окна — полосы прокрутки, тянуть мышью, стрелки', cell_100())],
            ['Окно — как в утверждённом o7-media D: картинка на тёмном поле по центру, строка снизу «имя — W × H, размер · i из n» и масштаб.',
             'Масштаб: По окну (не больше 100 %) → Крупнее / Мельче шагами 25, 33, 50, 67, 100 %; колесо — то же; при 100 % и больше окна — прокрутка (↑ ↓ ← → с Shift, мышь тянет).',
             '← → без Shift — соседние картинки папки (по имени, как «Файлы»); Home / End — первая / последняя; Esc — закрыть.',
             'Пока грузится — уже показано то, что загружено; новая картинка прерывает загрузку старой; ошибка — в строке снизу («Не картинка», «JPEG прогрессивный — не умею»).'],
            'o7-view.png')


def emit_icons(path):
    """the viewer's icon (sdk/apps/view/vicons.h, committed): 48 for «О программе»; icon.png beside it (MVX2)"""
    def words(im):
        a = np.asarray(im.convert('RGBA')).astype(np.int32) >> 4
        return (a[..., 3] << 12) | (a[..., 0] << 8) | (a[..., 1] << 4) | a[..., 2]
    im = DS.to4444(view_icon(48))
    v = words(im)
    assert v.shape == (48, 48)
    out = ['/* generated by docs/sketches/o7_view.py --icons (the approved sketch o7-view.png): do not edit. ARGB4444 48. */',
           'static const uint16_t vicon48[48 * 48] = {']
    for r in range(48):
        out.append('\t' + ', '.join('0x%04X' % int(x) for x in v[r]) + ',')
    out.append('};')
    open(path, 'w').write('\n'.join(out) + '\n')
    im.save(os.path.join(os.path.dirname(path), 'icon.png'))


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--icons':
        emit_icons(sys.argv[2])
    else:
        main()
