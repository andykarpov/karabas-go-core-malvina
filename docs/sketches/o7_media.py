#!/usr/bin/env python3
"""О7.0 sketches for approval: the media programs and the volume. One sheet, 800x600 screens 1:1 in the approved
look (o6_desk.py's desktop, top bar, Dock, toolkit):
    o7-media.png   the player with a WAV, a MOD, a MIDI file; the picture viewer; the volume in the top bar;
                   Settings, the Sound page
    python3 docs/sketches/o7_media.py  ->  docs/sketches/o7-media.png
Decided by the user 2026-12-07: decoders ready-made (uzlib, TJpgDec, micromod), the volume an icon in the top bar
(a click: a slider, the wheel: the volume) and a Sound page in Settings.
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o6_desk as O      # noqa: E402

TK, FR, DK, DS, R, B = O.TK, O.FR, O.DK, O.DS, O.R, O.B
W, H, ACC, ACC_L, TXT, OFF, LINE, WHITE = O.W, O.H, O.ACC, O.ACC_L, O.TXT, O.OFF, O.LINE, O.WHITE
DIM = (96, 104, 116)


# ------------------------------------------------------------------ small drawings
def glyph(kind, col, n=16):
    """a transport sign: play, pause, stop, prev, next; spk / spk0 (the speaker, muted); rew / ff (OS-API 81)"""
    S = 8
    im = Image.new('RGBA', (n * S, n * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S * n / 16 for c in v]
    c = col + (255,)
    if kind == 'play':
        d.polygon(P(4, 2.5, 13, 8, 4, 13.5), fill=c)
    elif kind == 'pause':
        d.rectangle(P(4, 3, 6.8, 13), fill=c)
        d.rectangle(P(9.2, 3, 12, 13), fill=c)
    elif kind == 'stop':
        d.rectangle(P(4, 4, 12, 12), fill=c)
    elif kind in ('prev', 'next'):
        pts = (3, 3.5, 3, 12.5) if kind == 'prev' else (13, 3.5, 13, 12.5)
        d.rectangle(P(pts[0] - 0.8, 3.5, pts[0] + 0.8, 12.5) if kind == 'prev' else P(11.2, 3.5, 12.8, 12.5), fill=c)
        if kind == 'prev':
            d.polygon(P(13, 3.5, 4.5, 8, 13, 12.5), fill=c)
        else:
            d.polygon(P(3, 3.5, 11.5, 8, 3, 12.5), fill=c)
    elif kind in ('rew', 'ff'):              # OS-API 81 (Н3.3, n3-audius.png): 10 s back / forward
        if kind == 'rew':
            d.polygon(P(8, 3.5, 1, 8, 8, 12.5), fill=c)
            d.polygon(P(15, 3.5, 8, 8, 15, 12.5), fill=c)
        else:
            d.polygon(P(1, 3.5, 8, 8, 1, 12.5), fill=c)
            d.polygon(P(8, 3.5, 15, 8, 8, 12.5), fill=c)
    elif kind in ('spk', 'spk0'):
        d.polygon(P(2, 6, 5, 6, 9, 2.5, 9, 13.5, 5, 10, 2, 10), fill=c)
        if kind == 'spk':
            d.arc(P(6, 4.5, 12, 11.5), -55, 55, fill=c, width=int(1.3 * S * n / 16))
            d.arc(P(5, 2, 15, 14), -55, 55, fill=c, width=int(1.3 * S * n / 16))
        else:
            d.line(P(10.5, 5.5, 15, 10.5), fill=c, width=int(1.4 * S * n / 16))
            d.line(P(10.5, 10.5, 15, 5.5), fill=c, width=int(1.4 * S * n / 16))
    return im.resize((n, n), Image.LANCZOS)


def tbutton(b, x, y, kind, default=False, w=34):
    """a button with a sign instead of text (ui: a BUTTON with an icon - NEW)"""
    TK.button(b, x, y, w, '', 'normal', True, default=default)
    FR.put(b, glyph(kind, WHITE if default else (44, 50, 60)), x + (w - 16) // 2, y + 4)


def slider(b, x, y, w, part, vertical=False, h=None):
    """MV_UI_SLIDER (NEW): a groove, the filled part blue, a round thumb"""
    if vertical:
        TK.rect(b, x + 6, y, 4, h, (200, 205, 212))
        f = int(h * part)
        TK.rect(b, x + 6, y + h - f, 4, f, ACC)
        cy = y + h - f
        knob(b, x + 8, cy)
    else:
        TK.rect(b, x, y + 6, w, 4, (200, 205, 212))
        f = int(w * part)
        TK.rect(b, x, y + 6, f, 4, ACC)
        knob(b, x + f, y + 8)


def knob(b, cx, cy):
    im = Image.new('RGBA', (112, 112), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.ellipse((4, 4, 108, 108), fill=(255, 255, 255, 255), outline=(120, 128, 140, 255), width=8)
    FR.put(b, im.resize((14, 14), Image.LANCZOS), cx - 7, cy - 7)


def meters(b, x, y, levels, w=10, h=40, gap=4, labels=None):
    """level bars (green, the top yellow / red), one per channel"""
    for k, v in enumerate(levels):
        xx = x + k * (w + gap)
        TK.rect(b, xx, y, w, h, (40, 44, 52))
        f = int(h * v)
        for j in range(f):
            yy = y + h - 1 - j
            c = (90, 200, 110) if j < h * 0.7 else (240, 200, 70) if j < h * 0.88 else (230, 90, 70)
            if j % 3 != 2:
                TK.rect(b, xx + 1, yy, w - 2, 1, c)
        if labels:
            t = labels[k]
            FR.text(b, R, 11, xx + (w - FR.width(R, 11, t)) // 2, y + h + 13, t, DIM)


def topbar(b, prog, menus, vol_open=False, muted=False):
    O.topbar(b, prog, menus)
    TK.rect(b, W - 92, 2, 30, 20, (236, 238, 242))          # the bar's RU moved: the speaker before it
    TK.label(b, W - 88 + 4, 17, 'RU', (60, 66, 74), B)
    if vol_open:
        TK.rect(b, W - 118, 0, 26, 23, ACC)
    FR.put(b, glyph('spk0' if muted else 'spk', WHITE if vol_open else (40, 46, 56)), W - 113, 4)


def player(b, x, y, kind, playing=True):
    """the player: one window; what is in it depends on the file"""
    w, h = 420, {'wav': 196, 'mod': 268, 'mid': 268}[kind]
    title = {'wav': 'Проигрыватель — дождь.wav', 'mod': 'Проигрыватель — space_debris.mod', 'mid': 'Проигрыватель — вальс.mid'}[kind]
    cx, cy, cw, ch = O.win(b, x, y, w, h, title, True)
    name, info, pos, t, total = {
        'wav': ('дождь.wav', 'WAV · 44,1 кГц · стерео · 16 бит', 0.31, '1:12', '3:52'),
        'mod': ('Space Debris', 'MOD · 4 канала · узор 12 из 40, строка 33', 0.28, '1:43', '6:08'),
        'mid': ('Вальс', 'MIDI · 9 каналов · синтезатор платы (SAM2695)', 0.55, '1:06', '2:01')}[kind]
    FR.put(b, O.png('clock', 48) if False else note_icon(48, kind), cx + 16, cy + 14)
    TK.label(b, cx + 78, cy + 32, name, TXT, B)
    TK.label(b, cx + 78, cy + 52, info, DIM)
    yy = cy + 80
    if kind == 'mod':
        meters(b, cx + 18, yy, [0.8, 0.45, 0.92, 0.3], w=86, h=46, gap=8, labels=['1', '2', '3', '4'])
        O.new_mark(b, cx + cw - 70, yy - 14, 'НОВОЕ')
        yy += 72
    elif kind == 'mid':
        lv = [0.7, 0.5, 0.0, 0.85, 0.3, 0.0, 0.6, 0.0, 0.0, 0.95, 0.4, 0.0, 0.2, 0.0, 0.0, 0.0]
        meters(b, cx + 18, yy, lv, w=18, h=46, gap=6, labels=[str(k + 1) for k in range(16)])
        yy += 72
    FR.text(b, R, 12, cx + 16, yy + 13, t, DIM)
    FR.text(b, R, 12, cx + cw - 16 - FR.width(R, 12, total), yy + 13, total, DIM)
    slider(b, cx + 54, yy, cw - 108, pos)
    O.new_mark(b, cx + 54, yy + 18, 'НОВОЕ: ползунок')
    by = yy + 40
    bx = cx + 16
    for k in ('prev', 'pause' if playing else 'play', 'stop', 'next'):
        tbutton(b, bx, by, k, default=k in ('pause', 'play'), w=44 if k in ('pause', 'play') else 34)
        bx += (44 if k in ('pause', 'play') else 34) + 6
    FR.put(b, glyph('spk', (60, 66, 74)), cx + cw - 140, by + 4)
    slider(b, cx + cw - 116, by + 4, 100, 0.75)
    return cx, cy, cw, ch


def note_icon(n, kind):
    """the player's icon: a note on a round tile (the file's kind: the tile's colour)"""
    S = 8
    im = Image.new('RGBA', (n * S, n * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S * n / 32 for c in v]
    col = {'wav': (70, 140, 220), 'mod': (150, 100, 200), 'mid': (230, 140, 60),
           'esp': (60, 160, 120), 'radio': (210, 80, 70)}[kind]   # Н2.3 (n23-play.png): through ZiFi32, the radio
    d.rounded_rectangle(P(2, 2, 30, 30), radius=6 * S * n / 32, fill=col + (255,), outline=(20, 24, 30, 255), width=int(S * n / 32))
    wc = (255, 255, 255, 255)
    d.ellipse(P(8, 19, 15, 25), fill=wc)
    d.ellipse(P(18, 17, 25, 23), fill=wc)
    d.rectangle(P(13.3, 8, 15, 22), fill=wc)
    d.rectangle(P(23.3, 6, 25, 20), fill=wc)
    d.polygon(P(13.3, 8, 25, 6, 25, 10, 13.3, 12), fill=wc)
    return im.resize((n, n), Image.LANCZOS)


def warn_icon():
    """Н2.3: the message's mark (n23-play.png F): an orange disc with '!'"""
    S = 8
    im = Image.new('RGBA', (16 * S, 16 * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.ellipse((0, 0, 16 * S - 1, 16 * S - 1), fill=(230, 160, 40, 255))
    d.rounded_rectangle((7 * S, 3 * S, 9 * S, 10 * S), radius=S, fill=(255, 255, 255, 255))
    d.ellipse((7 * S, 11 * S, 9 * S, 13 * S), fill=(255, 255, 255, 255))
    return im.resize((16, 16), Image.LANCZOS)


def picture(w, h):
    """a made-up picture: an evening sky, hills, a lake"""
    y = np.linspace(0, 1, h)[:, None]
    sky = np.dstack([40 + 200 * y, 50 + 110 * y, 120 - 40 * y]) * np.ones((1, w, 1))
    im = Image.fromarray(sky.clip(0, 255).astype(np.uint8))
    d = ImageDraw.Draw(im)
    d.ellipse((w * 0.62, h * 0.38, w * 0.74, h * 0.54), fill=(255, 220, 150))
    d.polygon([(0, h * 0.62), (w * 0.2, h * 0.5), (w * 0.45, h * 0.6), (w * 0.7, h * 0.48), (w, h * 0.6), (w, h), (0, h)], fill=(50, 70, 80))
    d.polygon([(0, h * 0.72), (w * 0.3, h * 0.64), (w * 0.6, h * 0.7), (w, h * 0.66), (w, h), (0, h)], fill=(30, 46, 52))
    d.rectangle((0, h * 0.8, w, h), fill=(60, 80, 120))
    for k in range(8):
        d.line((w * 0.6, h * (0.82 + k * 0.02), w * 0.76, h * (0.82 + k * 0.02)), fill=(200, 170, 120), width=1)
    return np.asarray(im).astype(np.int32)


# ------------------------------------------------------------------ cells
def cell_wav():
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], ['clock'])
    player(b, 190, 150, 'wav')
    topbar(b, 'Проигрыватель', ('Файл', 'Воспроизведение', 'Справка'))
    return b


def cell_mod():
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], [])
    player(b, 190, 120, 'mod')
    topbar(b, 'Проигрыватель', ('Файл', 'Воспроизведение', 'Справка'))
    return b


def cell_mid():
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], [])
    player(b, 190, 120, 'mid')
    topbar(b, 'Проигрыватель', ('Файл', 'Воспроизведение', 'Справка'))
    return b


def cell_view():
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], [])
    iw, ih = 560, 350
    cx, cy, cw, ch = O.win(b, 110, 60, iw + 2, ih + 26 + 26, 'Просмотр — закат.jpg', True)
    TK.rect(b, cx, cy, cw, ih, (30, 32, 36))
    b[cy:cy + ih, cx:cx + iw] = picture(iw, ih)
    sy = cy + ih
    TK.rect(b, cx, sy, cw, 1, (210, 214, 220))
    FR.text(b, R, 12, cx + 10, sy + 17, 'закат.jpg — 1024 × 640, 182 КБ · 3 из 12', DIM)
    s = 'Масштаб: по окну (55 %)'
    FR.text(b, R, 12, cx + cw - 10 - FR.width(R, 12, s), sy + 17, s, DIM)
    topbar(b, 'Просмотр', ('Файл', 'Вид', 'Справка'))
    return b


def cell_volume(muted=False):
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], [])
    player(b, 60, 200, 'wav')
    topbar(b, 'Проигрыватель', ('Файл', 'Воспроизведение', 'Справка'), vol_open=True, muted=muted)
    px, py, pw, ph = W - 156, 24, 102, 214
    O.FR.shadow(b, (px, py, pw, ph))
    TK.rect(b, px, py, pw, ph, (250, 251, 252))
    TK.frame(b, px, py, pw, ph, (176, 182, 192), cut=False)
    s = 'без звука' if muted else '75 %'                # muted: the level kept (user 2026-12-09, variant Б)
    TK.label(b, px + (pw - FR.width(B, 13, s)) // 2, py + 22, s, TXT, B)
    slider(b, px + pw // 2 - 8, py + 34, 0, 0.75, vertical=True, h=130)
    TK.check(b, px + 10, py + ph - 34, 'Без звука', muted)
    O.new_mark(b, px - 54, py + 60, 'НОВОЕ')
    return b


def cell_settings():
    b = O.desk()
    O.dock(b, ['files', 'term', 'settings'], ['settings'])
    cx, cy, cw, ch = O.win(b, 40, 50, 660, 440, 'Настройки — Звук', True, buttons=('close',))
    TK.rect(b, cx, cy, 170, ch, O.SIDE)
    TK.rect(b, cx + 169, cy, 1, ch, (210, 214, 220))
    tabs = ['Язык и клавиатура', 'Дата и время', 'Звук', 'О системе']
    icons = ['term', 'clock', 'note', 'settings']
    for k, n in enumerate(tabs):
        yy = cy + 10 + k * 36
        if k == 2:
            TK.rect(b, cx + 4, yy, 161, 32, ACC)
        if icons[k] == 'note':
            FR.put(b, note_icon(24, 'wav'), cx + 10, yy + 4)
        else:
            DS.put(b, O.prog_icon(icons[k], 24), cx + 10, yy + 4)
        TK.label(b, cx + 42, yy + 21, n, WHITE if k == 2 else TXT)
    x0 = cx + 190
    TK.label(b, x0, cy + 30, 'Звук', TXT, B)
    rows = [('Общая громкость', 0.75, '75 %'), ('Синтезатор MIDI (SAM2695)', 0.6, '60 %')]   # «Линейный вход»: no (2026-12-07, 12-09)
    y = cy + 66
    for t, v, s in rows:
        TK.label(b, x0, y + 13, t)
        slider(b, x0 + 210, y + 2, 180, v)
        TK.label(b, x0 + 404, y + 13, s, DIM)
        y += 40
    TK.check(b, x0, y + 4, 'Системные звуки (ошибка, предупреждение)', True)
    y += 36
    TK.check(b, x0, y + 4, 'Значок громкости в строке сверху', True)
    y += 50
    TK.button(b, x0, y, 150, 'Проверить звук', 'normal', True)
    FR.text(b, R, 12, x0, y + 50, 'Выход: 48 кГц, стерео, 16 бит; задержка < 1 мс; потоков: 1 из 2', DIM)
    topbar(b, 'Настройки', ('Файл', 'Правка', 'Справка'))
    return b


def main():
    O.sheet('О7.0, эскизы: проигрыватель, просмотр картинок, громкость (800×600, 1:1)',
            [('A: проигрыватель, WAV: имя, формат, ползунок места, кнопки, громкость окна', cell_wav()),
             ('B: тот же, MOD: уровни 4 каналов (8-канальный — 8 полос), узор и строка', cell_mod()),
             ('C: тот же, MIDI-файл: активность 16 каналов, звучит синтезатор платы', cell_mid()),
             ('D: просмотр: картинка по окну, строка снизу; ← → — соседние в папке, колесо / +− — масштаб', cell_view()),
             ('E: громкость: значок динамика в строке сверху, щелчок — ползунок; колесо над значком — ±5 %', cell_volume()),
             ('F: «Настройки» — раздел «Звук»', cell_settings())],
            ['Проигрыватель — одна программа на WAV / MOD / MIDI («Файлы» открывают ей звук), окно не растягивается; Пробел — пауза, ← → — ±5 с.',
             'Новые элементы ui: ползунок (MV_UI_SLIDER: значение 0..max, по горизонтали и по вертикали), кнопка со значком вместо текста, полосы уровней (рисует программа сама).',
             'Громкость окна проигрывателя — громкость его потока (mv_snd_volume); значок в строке и «Общая громкость» — mv_snd_master; без звука — тот же 0, прежнее значение помнится.',
             'MIDI: громкость синтезатора — сообщением Master Volume в SAM2695 (и «Без звука» — тоже: синтезатор идёт мимо VOL); «Линейный вход» — без регулятора (решение 2026-12-07, 2026-12-09).',
             'Просмотр: большая картинка уменьшается при загрузке (по окну), до 100 % — прокрутка; JPEG до 2048 × 2048, PNG / BMP — сколько войдёт в память.'],
            'o7-media.png')


def emit_icons(path):
    """the player's icons (sdk/apps/play/picons.h, committed): the note tiles 48 of a WAV, a MOD, a MIDI file (the
    window's), the speaker 16 before the volume (o7-media.png A..C); icon.png beside it (MVX2: the WAV's)"""
    def words(im):
        a = np.asarray(im.convert('RGBA')).astype(np.int32) >> 4
        return (a[..., 3] << 12) | (a[..., 0] << 8) | (a[..., 1] << 4) | a[..., 2]
    out = ['/* generated by docs/sketches/o7_media.py --icons (the approved sketch o7-media.png): do not edit. ARGB4444. */']
    def emit(name, im, n):
        v = words(im)
        assert v.shape == (n, n)
        out.append('static const uint16_t %s[%d * %d] = {' % (name, n, n))
        for r in range(n):
            out.append('\t' + ', '.join('0x%04X' % int(x) for x in v[r]) + ',')
        out.append('};')
    for k in ('wav', 'mod', 'mid', 'esp', 'radio'):
        emit('picon48_' + k, O.DS.to4444(note_icon(48, k)), 48)
    emit('pglyph_warn', O.DS.to4444(warn_icon()), 16)   # Н2.3 (n23-play.png F): the message's mark
    for k in ('spk', 'spk0'):
        emit('pglyph_' + k, O.DS.to4444(glyph(k, (60, 66, 74))), 16)
    open(path, 'w').write('\n'.join(out) + '\n')
    O.DS.to4444(note_icon(48, 'wav')).save(os.path.join(os.path.dirname(path), 'icon.png'))


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--icons':
        emit_icons(sys.argv[2])
    else:
        main()
