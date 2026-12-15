#!/usr/bin/env python3
"""Н3 sketches for approval: the Audius client (OS-PLAN Н3), in the look of n23-play.png / o7-media.png. One sheet,
800x600 screens 1:1:
    python3 docs/sketches/n3_audius.py  ->  docs/sketches/n3-audius.png
User 2026-12-14: an ordinary window (frame, «развернуть») plus a real full screen of wm for every program (F11),
the player a bar at the bottom of the window under the list, the content as karabas-audius 1.6.0 (tsconf): popular
by week / month / all time and by genre, search, an artist's tracks, the next 20 at the list's end, seek, volume,
previous / next, the spectrum. Track names, artists and covers here are made up."""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o7_media as M     # noqa: E402

O, TK, FR, DK, R, B = M.O, M.TK, M.FR, M.DK, M.R, M.B
W, H = M.W, M.H
TXT, DIM, ACC, ACC_L, WHITE, OFF, LINE = M.TXT, M.DIM, M.ACC, M.ACC_L, M.WHITE, M.OFF, M.LINE
MENUS = ('Файл', 'Вид', 'Воспроизведение', 'Справка')
TABS = ['Популярное', 'Поиск', 'Жанры']
BANDS = [0.55, 0.78, 0.9, 0.82, 0.7, 0.66, 0.6, 0.52, 0.47, 0.4, 0.36, 0.3, 0.24, 0.18, 0.12, 0.07]
BAR = (238, 240, 244)        # the player's bar

# made-up tracks: title, artist, genre, length, plays, cover seed
TRACKS = [('Северный ветер', 'Lumen Tide', 'Электроника', '3:56', '48 тыс.', 1),
          ('Night Drive 84', 'Arcadia Grid', 'Synthwave', '4:12', '31 тыс.', 2),
          ('Огни над рекой', 'Тихая гавань', 'Инди', '3:20', '27 тыс.', 3),
          ('Low Orbit', 'Kepler Kids', 'Хип-хоп', '2:48', '22 тыс.', 4),
          ('Paper Planes (VIP)', 'Mira Vale', 'Хаус', '5:03', '19 тыс.', 5),
          ('Медленный дождь', 'Lumen Tide', 'Лоу-фай', '2:35', '15 тыс.', 6),
          ('Glass Garden', 'Okto', 'Эмбиент', '6:40', '12 тыс.', 7),
          ('Pixel Heart', 'Chip & Dale Wave', 'Чиптюн', '3:02', '9,8 тыс.', 8),
          ('Last Tram Home', 'Arcadia Grid', 'Synthwave', '3:44', '8,1 тыс.', 9)]
GENRES = ['Все жанры', 'Электроника', 'Рок', 'Метал', 'Альтернатива', 'Хип-хоп / рэп', 'Эксперимент', 'Панк',
          'Фолк', 'Поп', 'Эмбиент', 'Саундтрек', 'Мировая музыка', 'Джаз', 'Акустика', 'Фанк', 'R&B / соул',
          'Госпел', 'Классика', 'Регги', 'Кантри', 'Блюз', 'Латина', 'Детская', 'Аудиокниги', 'Комедия',
          'Танцевальная', 'Дабстеп', 'Драм-н-бейс', 'Электро', 'Даунтемпо', 'Хаус', 'Дип-хаус', 'Техно',
          'Транс', 'Тропик-хаус', 'Фьюче-хаус', 'Чиптюн', 'Лоу-фай', 'Лаунж', 'Synthwave', 'Хардстайл', 'Трэп',
          'Глитч-хоп', 'Ворлд', 'K-pop', 'Подкасты', 'Спокен-ворд', 'Индастриал', 'Инди', 'Электро-поп']


# ------------------------------------------------------------------ drawings
def cover(seed, n):
    """a made-up cover: a gradient, circles and a band (each track its own)"""
    rng = np.random.default_rng(seed * 7 + 3)
    c1, c2 = rng.integers(30, 230, 3), rng.integers(30, 230, 3)
    t = np.linspace(0, 1, 4 * n)
    g = (c1[None, None, :] * (1 - t[:, None, None]) + c2[None, None, :] * t[None, :, None] * 0.6
         + c2[None, None, :] * t[:, None, None] * 0.4)
    im = Image.fromarray(g.clip(0, 255).astype(np.uint8))
    d = ImageDraw.Draw(im)
    S = 4 * n
    for k in range(3):
        r = rng.integers(S // 8, S // 3)
        x, y = rng.integers(0, S), rng.integers(0, S)
        col = tuple(int(v) for v in rng.integers(60, 255, 3))
        d.ellipse((x - r, y - r, x + r, y + r), fill=col)
    y0 = int(rng.integers(S // 2, S - S // 6))
    d.rectangle((0, y0, S, y0 + S // 12), fill=(250, 245, 235))
    return np.asarray(im.resize((n, n), Image.LANCZOS)).astype(np.int32)


def put_rgb(b, im, x, y):
    h, w = im.shape[:2]
    b[y:y + h, x:x + w] = im


def avatar(b, seed, x, y, n):
    """an artist's picture: a round crop of a cover"""
    im = cover(seed + 40, n)
    yy, xx = np.mgrid[0:n, 0:n]
    m = (xx - n / 2 + 0.5) ** 2 + (yy - n / 2 + 0.5) ** 2 <= (n / 2) ** 2
    sub = b[y:y + n, x:x + n]
    sub[m] = im[m]


def glyph2(kind, col, n=16):
    """« » (10 s back / forward): two triangles"""
    S = 8
    im = Image.new('RGBA', (n * S, n * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S * n / 16 for c in v]
    c = col + (255,)
    if kind == 'rew':
        d.polygon(P(8, 3.5, 1, 8, 8, 12.5), fill=c)
        d.polygon(P(15, 3.5, 8, 8, 15, 12.5), fill=c)
    else:
        d.polygon(P(1, 3.5, 8, 8, 1, 12.5), fill=c)
        d.polygon(P(8, 3.5, 15, 8, 8, 12.5), fill=c)
    return im.resize((n, n), Image.LANCZOS)


def tbutton(b, x, y, kind, default=False, w=34, off=False):
    TK.button(b, x, y, w, '', 'disabled' if off else 'normal', True, default=default)
    col = WHITE if default else (170, 176, 186) if off else (44, 50, 60)
    g = glyph2(kind, col) if kind in ('rew', 'ff') else M.glyph(kind, col)
    FR.put(b, g, x + (w - 16) // 2, y + 5)


def spinner(b, cx, cy, r=10):
    """a busy circle: 8 dots, one dark (turning)"""
    for k in range(8):
        a = k * np.pi / 4
        x, y = cx + r * np.cos(a), cy + r * np.sin(a)
        c = int(90 + 20 * k)
        TK.rect(b, int(x) - 2, int(y) - 2, 4, 4, (c, c + 4, c + 10))


def head_row(b, x, y, w, title, sub, back=None):
    """the list's title: (← back), bold name, a dim note at the right"""
    tx = x
    if back:
        bw = FR.width(R, 13, back) + 34
        TK.button(b, x, y - 18, bw, '', 'normal', True)
        FR.put(b, TK.mark('right', (44, 50, 60)).transpose(Image.FLIP_LEFT_RIGHT), x + 6, y - 13)
        TK.label(b, x + 24, y, back, TXT)
        tx += bw + 10
    FR.text(b, B, 15, tx, y, title, TXT)
    if sub:
        FR.text(b, R, 12, x + w - FR.width(R, 12, sub), y, sub, DIM)


def tracks(b, x, y, w, h, rows, sel=0, play=None, more=False, genre=True, big=False):
    """the track list (MV_UI_LIST with columns, rows with a cover): #, cover, title / artist, genre, length, plays"""
    rh, cn = (52, 44) if big else (44, 36)
    TK.rect(b, x, y, w, h, WHITE)
    DK.gradv(b, x, y, w - 15, 22, (250, 251, 252), (228, 231, 236))
    TK.rect(b, x, y + 22, w, 1, LINE)
    cols = [('#', 34), ('Название', w - 15 - 34 - (130 if genre else 0) - 64 - 84)] + \
        ([('Жанр', 130)] if genre else []) + [('Длина', 64), ('Слушали', 84)]
    cx = x
    for k, (n, cw) in enumerate(cols):
        TK.label(b, cx + 8, y + 16, n, (60, 66, 74), R)
        if k:
            TK.rect(b, cx, y + 3, 1, 16, (200, 204, 210))
        cx += cw
    yy = y + 23
    vis = (h - 23) // rh
    for k, t in enumerate(rows[:vis]):
        title, artist, gen, ln, plays, seed = t
        on = k == sel
        if on:
            TK.rect(b, x, yy, w - 15, rh, ACC)
        tc = WHITE if on else TXT
        dc = (214, 222, 236) if on else DIM
        if play == k:
            FR.put(b, M.glyph('play', WHITE if on else ACC, 14), x + 10, yy + (rh - 14) // 2)
        else:
            s = str(k + 1)
            FR.text(b, R, 12, x + 26 - FR.width(R, 12, s), yy + rh // 2 + 5, s, dc)
        put_rgb(b, cover(seed, cn), x + 38, yy + (rh - cn) // 2)
        tx, tw = x + 38 + cn + 10, cols[1][1] - cn - 14
        FR.text(b, B, 13, tx, yy + rh // 2 - 3, O.clip(title, B, 13, tw), tc)
        FR.text(b, R, 12, tx, yy + rh // 2 + 13, O.clip(artist, R, 12, tw), dc)
        cx = x + cols[0][1] + cols[1][1]
        if genre:
            FR.text(b, R, 12, cx + 8, yy + rh // 2 + 5, gen, dc)
            cx += 130
        FR.text(b, R, 12, cx + 64 - 8 - FR.width(R, 12, ln), yy + rh // 2 + 5, ln, dc)
        FR.text(b, R, 12, cx + 64 + 84 - 8 - FR.width(R, 12, plays), yy + rh // 2 + 5, plays, dc)
        yy += rh
    if more:                                   # the end of the list: the next 20 are coming
        spinner(b, x + 30, yy + 18, 7)
        FR.text(b, R, 12, x + 48, yy + 22, 'Загрузка следующих 20…', DIM)
    TK.scrollbar(b, x + w - 15, y + 23, h - 23, 30 if more else 2, (h - 27) * vis // 40, True)
    TK.frame(b, x, y, w, h, LINE, cut=False)


def bar(b, x, y, w, h, t, pos=0.42, times=('1:39', '3:56'), state='play', seek=True, note=None, big=False):
    """the player's bar: cover, title / artist, |< « play » >|, volume, the spectrum, the place"""
    TK.rect(b, x, y, w, h, BAR)
    TK.rect(b, x, y, w, 1, (200, 205, 212))
    title, artist, gen, ln, plays, seed = t
    cn = h - 24
    put_rgb(b, cover(seed, cn), x + 12, y + 12)
    tx = x + 12 + cn + 14
    FR.text(b, B, 14 if big else 13, tx, y + 28, O.clip(title, B, 13, 250), TXT)
    FR.text(b, R, 12, tx, y + 46, artist, DIM)
    by = y + 14
    bx = tx + 220
    for k in ('prev', 'rew', 'pause' if state == 'play' else 'play', 'ff', 'next'):
        wide = k in ('play', 'pause')
        tbutton(b, bx, by, k, default=wide, w=44 if wide else 34, off=k in ('rew', 'ff') and not seek)
        bx += (44 if wide else 34) + 6
    FR.put(b, M.glyph('spk', (60, 66, 74)), bx + 8, by + 5)
    M.slider(b, bx + 30, by + 5, 60, 0.75)
    sx = x + w - 12 - 16 * 9
    M.meters(b, sx, by - 2, BANDS if state == 'play' else [0.0] * 16, w=7, h=40 if not big else 52, gap=2)
    ty = y + h - 22
    if note:                                   # connecting / buffering: text instead of the place
        spinner(b, tx + 8, ty + 1, 6)
        FR.text(b, R, 12, tx + 22, ty + 6, note[0], DIM)
        if note[1] is not None:
            O.progress(b, tx + 22 + FR.width(R, 12, note[0]) + 10, ty - 6, 120, note[1])
        return
    FR.text(b, R, 12, tx, ty + 6, times[0], DIM)
    FR.text(b, R, 12, x + w - 12 - FR.width(R, 12, times[1]), ty + 6, times[1], DIM)
    M.slider(b, tx + 40, ty - 7, x + w - 12 - 44 - tx - 40, pos)


def body(b, cx, cy, cw, ch, view, big=False, **kw):
    """the window's content: the tabs and the period, the list's title, the list or the genres, the bar"""
    bh = 120 if big else 96
    act = {'top': 0, 'search': 1, 'genres': 2, 'genre': 2, 'artist': kw.get('tab', 0)}[view]
    TK.tabs(b, cx + 10, cy + 8, TABS, act, True, w=cw - 20)
    if view in ('top', 'genre'):
        O.drop(b, cx + cw - 10 - 150, cy + 6, 150, kw.get('period', 'За неделю'))
    ly = cy + 44
    lh = ch - (ly - cy) - bh - 10
    if view == 'search':
        TK.field(b, cx + 10, ly + 4, cw - 20 - 110, kw.get('q', 'северный ветер'), 'focus')
        TK.button(b, cx + cw - 10 - 100, ly + 3, 100, 'Найти', 'normal', True, default=True)
        ly += 38
        lh -= 38
    if view == 'genres':
        head_row(b, cx + 10, ly + 18, cw - 20, 'Жанры', 'Enter — популярное жанра')
        gy, gx, cols = ly + 30, cx + 10, 4
        gw = (cw - 20 - 15) // cols
        rows = (lh - 30) // 24
        TK.rect(b, gx, gy, cw - 20, lh - 30, WHITE)
        for k, g in enumerate(GENRES[:rows * cols]):
            c, r = k // rows, k % rows
            xx, yy = gx + c * gw, gy + 1 + r * 24
            if k == kw.get('gsel', 1):
                TK.rect(b, xx + 1, yy, gw - 2, 24, ACC)
            TK.label(b, xx + 10, yy + 17, g, WHITE if k == kw.get('gsel', 1) else TXT)
        TK.scrollbar(b, gx + cw - 20 - 15, gy + 1, lh - 32, 2, (lh - 36) * rows * cols // len(GENRES), True)
        TK.frame(b, gx, gy, cw - 20, lh - 30, LINE, cut=False)
    else:
        ty = ly + 18
        if view == 'top':
            head_row(b, cx + 10, ty, cw - 20, 'Популярное ' + kw.get('period', 'За неделю').lower(), '1–20 · в конце списка — ещё 20')
        elif view == 'search':
            head_row(b, cx + 10, ty, cw - 20, 'Найдено: «' + kw.get('q', 'северный ветер') + '»', '14 треков')
        elif view == 'genre':
            head_row(b, cx + 10, ty, cw - 20, 'Электроника — за неделю', '1–20', back='Жанры')
        elif view == 'artist':
            avatar(b, 1, cx + 10 + 100, ly + 2, 32)
            head_row(b, cx + 10, ty, cw - 20, '', '37 треков · 2,1 тыс. подписчиков', back='Назад')
            FR.text(b, B, 15, cx + 10 + 142, ty, 'Lumen Tide', TXT)
        rows = kw.get('rows', TRACKS)
        tracks(b, cx + 10, ly + 30, cw - 20, lh - 30, rows, kw.get('sel', 0), kw.get('play', 0),
               more=kw.get('more', False), genre=view != 'genre', big=big)
        if kw.get('loading'):
            TK.rect(b, cx + 11, ly + 54, cw - 37, lh - 55, WHITE)
            spinner(b, cx + cw // 2 - 70, ly + 30 + lh // 2 - 30, 10)
            TK.label(b, cx + cw // 2 - 50, ly + 30 + lh // 2 - 25, 'Загрузка списка…', DIM)
        if kw.get('err'):
            ex, ew, ey = cx + 60, cw - 120, ly + 80
            TK.rect(b, cx + 11, ly + 54, cw - 37, lh - 55, WHITE)
            TK.rect(b, ex, ey, ew, 70, (252, 244, 230))
            TK.frame(b, ex, ey, ew, 70, (230, 190, 120), cut=False)
            FR.put(b, M.warn_icon(), ex + 12, ey + 12)
            TK.label(b, ex + 38, ey + 25, kw['err'][0], TXT, B)
            TK.label(b, ex + 38, ey + 45, kw['err'][1], DIM)
            if kw['err'][2]:
                TK.button(b, ex + ew - 12 - 110, ey + 34, 110, kw['err'][2], 'normal', True, default=True)
    pb = kw.get('bar', TRACKS[0])
    if pb is None:                             # nothing played yet: an empty bar
        TK.rect(b, cx, cy + ch - bh, cw, bh, BAR)
        TK.rect(b, cx, cy + ch - bh, cw, 1, (200, 205, 212))
        TK.label(b, cx + 16, cy + ch - bh // 2 + 5, 'Выберите трек: Enter или двойной щелчок', OFF)
    else:
        bar(b, cx, cy + ch - bh, cw, bh, pb, big=big, **kw.get('bar_kw', {}))


def window(view, title='Audius', open_menu=None, **kw):
    """the window developed («развернуть»): the field 800x512 between the top line and the Dock"""
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], ['audius'] if False else [])
    cx, cy, cw, ch = O.win(b, 0, 24, W, 512, title, True)
    body(b, cx, cy, cw, ch, view, **kw)
    mx = M.topbar(b, 'Audius', MENUS)
    if open_menu:
        x = 32 + FR.width(B, 13, 'Audius') + 10
        for m in MENUS:
            mw = FR.width(R, 13, m) + 16
            if m == open_menu:
                break
            x += mw
        TK.rect(b, x, 0, mw, 23, ACC)
        TK.label(b, x + 8, 17, m, WHITE)
        O.menu(b, x, 23, open_menu_items(open_menu), w=260)
    return b


def open_menu_items(m):
    if m == 'Вид':
        return [('Популярное', 'F1', 'checked'), ('Поиск', 'F2', 'normal'), ('Жанры', 'F3', 'normal'), None,
                ('За неделю', 'T', 'checked'), ('За месяц', 'T', 'normal'), ('За всё время', 'T', 'normal'), None,
                ('Треки исполнителя', 'A', 'normal'), ('Обновить список', 'R', 'normal'), None,
                ('Во весь экран', 'F11', 'hover')]
    return [('Пауза', 'Пробел', 'normal'), ('Стоп', 'S', 'normal'), None,
            ('Назад на 10 с', 'Влево', 'normal'), ('Вперёд на 10 с', 'Вправо', 'normal'), ('В начало', 'Home', 'normal'), None,
            ('Предыдущий трек', 'Ctrl+Влево', 'normal'), ('Следующий трек', 'Ctrl+Вправо', 'hover'), None,
            ('Громче', '+', 'normal'), ('Тише', '−', 'normal')]


# ------------------------------------------------------------------ cells
def cell_top():
    return window('top', 'Audius — Популярное', sel=2)


def cell_search():
    rows = [TRACKS[0], ('Северный ветер (live)', 'Lumen Tide', 'Электроника', '4:40', '3,2 тыс.', 11),
            ('Ветер северный', 'Полярный круг', 'Фолк', '3:31', '1,1 тыс.', 12),
            ('North Wind', 'Okto', 'Эмбиент', '7:05', '860', 13)] + TRACKS[5:8]
    return window('search', 'Audius — Поиск', rows=rows, sel=3, play=0)


def cell_genres():
    return window('genres', 'Audius — Жанры', open_menu='Вид', gsel=1)


def cell_artist():
    rows = [TRACKS[0], TRACKS[5], ('Туман', 'Lumen Tide', 'Эмбиент', '4:18', '6,0 тыс.', 21),
            ('Station 9', 'Lumen Tide', 'Электроника', '3:47', '4,4 тыс.', 22),
            ('Утро', 'Lumen Tide', 'Лоу-фай', '2:22', '2,9 тыс.', 23),
            ('Ice Lake', 'Lumen Tide', 'Электроника', '5:10', '2,1 тыс.', 24)]
    return window('artist', 'Audius — Lumen Tide', rows=rows, sel=1, play=0, more=True,
                  open_menu='Воспроизведение')


def cell_full():
    """full screen (F11, NEW in wm): no frame, no top line, no Dock; the same content, bigger rows and bar"""
    b = np.zeros((H, W, 3), np.int32)
    TK.rect(b, 0, 0, W, H, M.O.PAGE)
    body(b, 0, 0, W, H, 'genre', big=True, sel=0, play=1, bar=TRACKS[1], bar_kw={'pos': 0.7, 'times': ('2:57', '4:12')},
         rows=[TRACKS[0], TRACKS[1], TRACKS[4], TRACKS[6], ('Signal', 'Okto', '', '4:01', '5,5 тыс.', 31),
               ('Dots & Lines', 'Mira Vale', '', '3:33', '4,8 тыс.', 32), ('Tundra', 'Kepler Kids', '', '3:12', '4,0 тыс.', 33)])
    s = 'Во весь экран · F11 — обратно в окно'
    tw = FR.width(R, 13, s)
    x0 = (W - tw) // 2 - 14
    sub = b[10:38, x0:x0 + tw + 28]
    b[10:38, x0:x0 + tw + 28] = (sub * 3 + np.array([20, 24, 30]) * 7) // 10
    TK.label(b, x0 + 14, 29, s, WHITE)
    O.new_mark(b, x0 + tw + 36, 14)
    return b


def cell_wait():
    return window('top', 'Audius — Популярное', loading=True, bar=TRACKS[3],
                  bar_kw={'note': ('Подключение…', 0.35), 'state': 'pause'})


def cell_err():
    return window('top', 'Audius — Популярное', bar=None,
                  err=('Нет сети: ZiFi32 не подключён к Wi-Fi', 'Сеть настраивается в «Настройках», страница «Сеть».', 'Повторить'))


def cell_noseek():
    return window('top', 'Audius — Популярное', sel=4, play=4, period='За всё время', bar=TRACKS[4],
                  bar_kw={'pos': 0.2, 'times': ('1:01', '5:03'), 'seek': False},
                  err=None)


def main():
    O.sheet('Н3, эскизы: Audius (800×600, 1:1; треки, исполнители и обложки выдуманы)',
            [('A: популярное за неделю (F1): окно развёрнуто; строки с обложками 36; внизу полоса проигрывания', cell_top()),
             ('B: поиск (F2): поле с кириллицей, Enter / «Найти»; ▶ — играющий трек', cell_search()),
             ('C: жанры (F3): 51 жанр в 4 столбца, Enter — популярное жанра; меню «Вид» (F11 — во весь экран)', cell_genres()),
             ('D: исполнитель (A): его треки, «Назад»; в конце списка — следующие 20; меню «Воспроизведение»', cell_artist()),
             ('E: во весь экран (F11, НОВОЕ в wm): без рамки, строки сверху и Dock; строки 52, обложка 96; подсказка 3 с', cell_full()),
             ('F: загрузка списка; трек ещё подключается («Подключение…», буфер); пауза до звука', cell_wait()),
             ('G: нет сети / ZiFi32 / Audius не отвечает: сообщение в списке и «Повторить»; полоса пуста', cell_err()),
             ('H: перемотки нет (прошивка без AUDIO_URL_FILE или сервер без Range): « » серые', cell_noseek())],
            ['Клавиши как в tsconf: F1 / F2 / F3, ↑ ↓ PgUp PgDn, Enter — слушать, Пробел — пауза, ← → ±10 с (Shift — минута), Home, Ctrl+← → — трек, + / − громкость,',
             'S — стоп, T — период, A — исполнитель, R — обновить, Esc — назад; мышь: щелчок — строка, двойной — слушать, кнопки и ползунки полосы, колесо — список.',
             'Сообщения (как G): «Нет ZiFi32 — Audius слушают через модуль ZiFi32», «Нет сети…», «Audius не отвечает (ошибка B2)» + «Повторить»; трек не играет — следующий.',
             'Обложки: 150 px в строку (уменьшенная до 36 / 52), в полосе — та же; кэш только на сеанс (условия API). Спектр — 16 полос модуля, как в Проигрывателе.',
             'Во весь экран (E) — для любой программы с MV_WIN_RESIZE: F11 или «Вид → Во весь экран»; Alt+Tab и Ctrl+Esc выводят из него; правка OS-API — отдельно.',
             '«Справка → Об Audius»: неофициальный клиент, ссылки на условия и конфиденциальность Audius; запросы discoveryprovider.audius.co без ключа.'],
            'n3-audius.png')


def app_icon(n):
    """the program's tile (not Audius' logo): headphones on a violet-blue tile, a wave under them"""
    S = 8
    im = Image.new('RGBA', (n * S, n * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S * n / 48 for c in v]
    d.rounded_rectangle(P(2, 2, 46, 46), radius=9 * S * n / 48, fill=(92, 70, 190, 255))
    d.rounded_rectangle(P(2, 24, 46, 46), radius=9 * S * n / 48, fill=(60, 90, 180, 255))
    d.rectangle(P(2, 24, 46, 34), fill=(60, 90, 180, 255))
    w = int(3.2 * S * n / 48)
    d.arc(P(11, 9, 37, 37), 180, 360, fill=(255, 255, 255, 255), width=w)
    d.rounded_rectangle(P(9, 22, 16, 34), radius=2 * S * n / 48, fill=(255, 255, 255, 255))
    d.rounded_rectangle(P(32, 22, 39, 34), radius=2 * S * n / 48, fill=(255, 255, 255, 255))
    for k, h in enumerate((3, 6, 4, 8, 5, 3)):
        x = 13 + k * 4
        d.rectangle(P(x, 40 - h / 2, x + 2, 40 + h / 2), fill=(255, 255, 255, 220))
    return im.resize((n, n), Image.LANCZOS)


def emit_icons(path):
    """the program's icons (sdk/apps/audius/aicons.h, committed): the speaker 16 before the volume, the message's mark
    (as the Player's, n23-play.png), the playing row's ▶ 14; icon.png beside it (MVX2)"""
    def words(im):
        a = np.asarray(im.convert('RGBA')).astype(np.int32) >> 4
        return (a[..., 3] << 12) | (a[..., 0] << 8) | (a[..., 1] << 4) | a[..., 2]
    out = ['/* generated by docs/sketches/n3_audius.py --icons (the approved sketch n3-audius.png): do not edit. ARGB4444. */']
    def emit(name, im, n):
        v = words(im)
        assert v.shape == (n, n)
        out.append('static const uint16_t %s[%d * %d] = {' % (name, n, n))
        for r in range(n):
            out.append('\t' + ', '.join('0x%04X' % int(x) for x in v[r]) + ',')
        out.append('};')
    emit('aglyph_warn', M.O.DS.to4444(M.warn_icon()), 16)
    for k in ('spk', 'spk0'):
        emit('aglyph_' + k, M.O.DS.to4444(M.glyph(k, (60, 66, 74))), 16)
    emit('aglyph_play_acc', M.O.DS.to4444(M.glyph('play', ACC, 14)), 14)      # the playing row's ▶ (A, B)
    emit('aglyph_play_white', M.O.DS.to4444(M.glyph('play', WHITE, 14)), 14)  # on a selected row
    emit('aicon48', M.O.DS.to4444(app_icon(48)), 48)
    open(path, 'w').write('\n'.join(out) + '\n')
    M.O.DS.to4444(app_icon(48)).save(os.path.join(os.path.dirname(path), 'icon.png'))


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--icons':
        emit_icons(sys.argv[2])
    else:
        main()
