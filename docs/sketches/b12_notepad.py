#!/usr/bin/env python3
"""Б1.2 sketch for approval: «Блокнот», in the approved look (o6_desk.py's desktop, toolkit B):
    b12-notepad.png  A: the window (text, selection, cursor, status line); B: «Файл»; C: «Правка»; D: «Вид», no wrap;
                     E: find and replace; F: «Открыть» (NEW: the standard file dialog); G: «Сохранить как»;
                     H: closing with changes; I: icon variants
    python3 docs/sketches/b12_notepad.py  ->  docs/sketches/b12-notepad.png
    python3 docs/sketches/b12_notepad.py --icon B  ->  sdk/apps/notepad/icon.png, nicon.h (B chosen 2026-12-10)
Fonts: only those of the OS (sdk/fonts: Liberation Sans 10..24, Mono 13 / 16)."""
import os
import sys
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o6_desk as OD     # noqa: E402
import o4_frame as FR    # noqa: E402
import o4_toolkit as TK  # noqa: E402
import o4_dock_small as DS  # noqa: E402

R, B = FR.REG, FR.BOLD
MONO = FR.L + 'LiberationMono-Regular.ttf'
TXT, OFF, ACC, ACC_L, PAGE, LINE = TK.TXT, TK.TXT_OFF, TK.ACC, TK.ACC_L, TK.PAGE, TK.LINE
DIM = (100, 106, 116)
WHITE = (255, 255, 255)
SEL = (196, 214, 240)           # the selection (the window focused)
FOUND = (255, 226, 120)         # the other matches of a search
MENUS = ('Файл', 'Правка', 'Вид', 'Справка')
PX, ROW = 13, 17                # Liberation Mono 13, its line pitch
CW = FR.width(MONO, PX, 'M')

_text = FR.text


def _no_sample(buf, ttf, px, x, y, s, col):
    """FR.window writes sample lines into a window's page: not here"""
    if ttf == FR.REG and px == 13 and ('13 px' in s or 'quick brown' in s or s in ('Третья строка содержимого', 'и ещё одна')):
        return 0
    return _text(buf, ttf, px, x, y, s, col)


FR.text = _no_sample

TEXT = ['Список дел на неделю',
        '',
        '1. Дописать «Блокнот» для Malvina: перенос строк по словам, поиск и замена, отмена правок без ограничения по шагам.',
        '2. Проверить на плате, как он открывает длинный файл — тысячу строк и больше.',
        '3. Купить батарейку CR2032 для часов.',
        '',
        'Заметки',
        'Текст хранится в UTF-8; концы строк сохраняются такими, какими были в файле (LF или CR LF).',
        'Табуляция — до следующей позиции, кратной 8.',
        '',
        'Идеи',
        '— календарь на рабочем столе;',
        '— быстрые заметки из меню знака.']


def wrap(lines, cols):
    """visual rows: (text, line no., first column) - words kept whole when they fit"""
    out = []
    for n, s in enumerate(lines):
        if not s:
            out.append(('', n, 0))
            continue
        c = 0
        while c < len(s):
            part = s[c:c + cols]
            if c + cols < len(s) and ' ' in part:
                cut = part.rfind(' ') + 1
                part = part[:cut]
            out.append((part, n, c))
            c += len(part)
    return out


def textarea(b, x, y, w, h, rows, sel=None, cursor=None, found=(), left=0, hbar=False):
    """the text: white, Mono 13, a scrollbar; sel / found: (row, col1, col2) on visual rows; cursor (row, col)"""
    TK.rect(b, x, y, w, h, WHITE)
    vis = (h - (15 if hbar else 0) - 6) // ROW
    for k, (s, _, _) in enumerate(rows[:vis]):
        yy = y + 4 + k * ROW
        for (r, c1, c2), col in [(f, FOUND) for f in found] + ([(sel, SEL)] if sel else []):
            if r == k:
                TK.rect(b, x + 6 + (c1 - left) * CW, yy, (c2 - c1) * CW, ROW, col)
        FR.text(b, MONO, PX, x + 6, yy + 13, s[left:left + (w - 27) // CW], TXT)
    if cursor:
        TK.rect(b, x + 6 + (cursor[1] - left) * CW, y + 4 + cursor[0] * ROW, 2, ROW, TXT)
    TK.scrollbar(b, x + w - 15, y, h - (15 if hbar else 0), 0, max(30, (h - 20) * vis // max(vis, len(rows) + 30)), True)
    if hbar:     # a horizontal bar: the long lines not wrapped
        TK.rect(b, x, y + h - 15, w - 15, 15, (236, 238, 242))
        TK.rect(b, x + 4 + 60, y + h - 12, (w - 30) // 2, 9, (196, 202, 212))
    return vis


def status(b, x, y, w, left, right):
    TK.rect(b, x, y, w, 22, PAGE)
    TK.rect(b, x, y, w, 1, (214, 218, 224))
    FR.text(b, R, 12, x + 8, y + 16, left, (90, 96, 106))
    FR.text(b, R, 12, x + w - 10 - FR.width(R, 12, right), y + 16, right, (90, 96, 106))


def notepad(b, x=70, y=50, w=640, h=460, title='заметки.txt — Блокнот', focus=True, wrapped=True, sel=True,
            find=False, left=0, st=None):
    cx, cy, cw, ch = OD.win(b, x, y, w, h, title, focus)
    cols = (cw - 27) // CW
    rows = wrap(TEXT, cols) if wrapped else [(s, n, 0) for n, s in enumerate(TEXT)]
    th = ch - 22 - (64 if find else 0)
    selr = None
    if sel and not find:          # «перенос строк по словам» selected on visual row 3
        r = next(k for k, (s, n, c) in enumerate(rows) if 'перенос' in s)
        c1 = rows[r][0].find('перенос')
        selr = (r, c1, c1 + len('перенос строк по словам'))
    found, cur = (), None
    if find:                      # «стр» found 3 times, the current one selected
        hits = [(k, s.find('стр')) for k, (s, _, _) in enumerate(rows) if 'стр' in s]
        found = [(k, c, c + 3) for k, c in hits]
        selr = found[1]
        found = [found[0]] + found[2:]
    elif sel:
        cur = (selr[0], selr[2])
    else:
        cur = (4, 12)
    textarea(b, cx, cy, cw, th, rows, selr, cur if not find else None, found, left, hbar=not wrapped)
    if find:
        fy = cy + th
        TK.rect(b, cx, fy, cw, 64, PAGE)
        TK.rect(b, cx, fy, cw, 1, (214, 218, 224))
        TK.label(b, cx + 10, fy + 23, 'Найти:')
        TK.field(b, cx + 84, fy + 6, 220, 'стр', 'focus')
        for k, m in enumerate(('up', 'down')):
            TK.box(b, cx + 310 + k * 30, fy + 6, 26, 24, (255, 255, 255), (228, 231, 236), True)
            TK.frame(b, cx + 310 + k * 30, fy + 6, 26, 24, LINE)
            FR.put(b, TK.mark(m, (60, 66, 74)), cx + 315 + k * 30, fy + 10)
        TK.check(b, cx + 378, fy + 10, 'Аа', False)
        FR.text(b, R, 12, cx + 440, fy + 23, '2 из 3', DIM)
        FR.text(b, R, 18, cx + cw - 24, fy + 24, '×', (90, 96, 106))     # closes the bar (Esc)
        TK.label(b, cx + 10, fy + 53, 'Заменить:')
        TK.field(b, cx + 84, fy + 36, 220, 'строк', 'normal')
        TK.button(b, cx + 310, fy + 36, 100, 'Заменить', 'normal', True)
        TK.button(b, cx + 416, fy + 36, 120, 'Заменить все', 'normal', True)
    left_s = st or ('Строка 3, столбец 64' if not find else 'Строка 3, столбец 26')
    status(b, cx, cy + ch - 22, cw, left_s, 'UTF-8 · LF · 13 строк')
    return cx, cy, cw, ch


def base(open_menu=None):
    b = OD.desk('Блокнот', MENUS)
    mx = OD.topbar(b, 'Блокнот', MENUS, open_menu=open_menu)
    OD.dock(b, ['files', 'term', 'settings'], [])
    return b, mx


# ------------------------------------------------------------------ cells
def cell_a():
    b, _ = base()
    notepad(b)
    return b


def cell_b():
    b, mx = base('Файл')
    notepad(b, title='*заметки.txt — Блокнот')
    OD.menu(b, mx, 23, [('Создать', 'Ctrl+N', 'normal'), ('Открыть…', 'Ctrl+O', 'hover'), ('Недавние', '>', 'normal'), None,
                        ('Сохранить', 'Ctrl+S', 'normal'), ('Сохранить как…', 'Ctrl+Shift+S', 'normal'), None,
                        ('Закрыть', 'Ctrl+W', 'normal')], w=250)
    return b


def cell_c():
    b, mx = base('Правка')
    notepad(b, title='*заметки.txt — Блокнот')
    OD.menu(b, mx, 23, [('Отменить', 'Ctrl+Z', 'normal'), ('Повторить', 'Ctrl+Y', 'normal'), None,
                        ('Вырезать', 'Ctrl+X', 'normal'), ('Копировать', 'Ctrl+C', 'hover'), ('Вставить', 'Ctrl+V', 'normal'),
                        ('Удалить', 'Del', 'normal'), None, ('Выделить всё', 'Ctrl+A', 'normal'), None,
                        ('Найти…', 'Ctrl+F', 'normal'), ('Найти далее', 'F3', 'normal'), ('Заменить…', 'Ctrl+H', 'normal'),
                        ('Перейти к строке…', 'Ctrl+G', 'normal')], w=250)
    return b


def cell_d():
    b, mx = base('Вид')
    notepad(b, wrapped=False, sel=False, left=0, st='Строка 5, столбец 13')
    OD.menu(b, mx, 23, [('Перенос по словам', '', 'normal'), None, ('Шрифт 13', '', 'checked'), ('Шрифт 16', '', 'hover'), None,
                        ('Строка состояния', '', 'checked')], w=220)
    return b


def cell_e():
    b, _ = base()
    notepad(b, title='*заметки.txt — Блокнот', find=True)
    return b


DOCS = [('dir', 'Папка', '', '07.12.2026 18:40'), ('dir', 'Картинки', '', '08.12.2026 11:02'),
        ('dir', 'Звуки', '', '09.12.2026 16:15'), ('txt', 'readme.txt', '78 Б', '06.12.2026 09:12'),
        ('txt', 'заметки.txt', '612 Б', '10.12.2026 17:58'), ('txt', 'план.md', '3 КБ', '04.12.2026 21:30'),
        ('lua', 'hello.lua', '48 Б', '06.12.2026 09:12'), ('txt', 'demo.sh', '25 Б', '06.12.2026 09:12')]


def file_dialog(b, title, save):
    """NEW: the standard dialog of ui (mv_ui_file): places, the folder's files, the name (Save), the type, the buttons"""
    aw, ah = 620, 420
    ax, ay = (800 - aw) // 2, 70
    FR.shadow(b, (ax, ay, aw, ah))
    FR.window(b, OD.DK.STB, ax, ay, aw, ah, title, True, buttons=('close',))
    cx, cy, cw, ch = ax + 1, ay + 25, aw - 2, ah - 26
    TK.rect(b, cx, cy, cw, ch, PAGE)
    OD.sidebar(b, cx, cy, ch)
    rx, rw = cx + 150, cw - 160
    OD.toolbar(b, rx, cy + 10, rw, '/disk/Документы')
    th = ch - 10 - 34 - (70 if save else 44) - 10
    OD.table(b, rx, cy + 44, rw, th, DOCS, sel=4 if not save else -1)
    yy = cy + 44 + th + 10
    if save:
        TK.label(b, rx, yy + 17, 'Имя:')
        TK.field(b, rx + 50, yy, rw - 50, 'заметки (2).txt', 'focus', sel=(0, 11))
        yy += 32
    TK.label(b, rx, yy + 17, 'Тип:')
    OD.drop(b, rx + 50, yy, rw - 50 - 230, 'Текст (txt, md, lua, sh …)')
    TK.button(b, cx + cw - 10 - 110, yy, 110, 'Сохранить' if save else 'Открыть', 'normal', True, default=True)
    TK.button(b, cx + cw - 10 - 110 - 10 - 100, yy, 100, 'Отмена', 'normal', True)
    OD.new_mark(b, ax + aw - 70, ay + 6)


def cell_f():
    b, _ = base()
    notepad(b, focus=False)
    file_dialog(b, 'Открыть', False)
    return b


def cell_g():
    b, _ = base()
    notepad(b, title='*Без имени — Блокнот', focus=False)
    file_dialog(b, 'Сохранить как', True)
    return b


def cell_h():
    b, _ = base()
    notepad(b, title='*заметки.txt — Блокнот', focus=False)
    OD.ask(b, 'Блокнот', ['Сохранить изменения', 'в «заметки.txt»?'], ['Сохранить', 'Не сохранять', 'Отмена'], 400)
    return b


# ------------------------------------------------------------------ icons
OL_ = (20, 24, 30, 255)


def note_icon(var, n):
    S = 8
    im = Image.new('RGBA', (32 * S, 32 * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    P = lambda *v: [c * S for c in v]
    if var == 'A':        # a white sheet with lines, a blue pencil across it
        d.polygon(P(6, 2, 21, 2, 26, 7, 26, 30, 6, 30), fill=(252, 252, 252, 255), outline=OL_, width=int(1.2 * S))
        d.polygon(P(21, 2, 21, 7, 26, 7), fill=(214, 220, 230, 255), outline=OL_, width=int(0.8 * S))
        for k in range(5):
            d.line(P(9, 11 + k * 3.5, 23 if k % 2 == 0 else 19, 11 + k * 3.5), fill=(120, 130, 146, 255), width=int(1.0 * S))
        d.polygon(P(15, 27, 27, 15, 30, 18, 18, 30), fill=(70, 120, 200, 255), outline=OL_, width=int(0.8 * S))
        d.polygon(P(15, 27, 18, 30, 13.5, 31.5), fill=(240, 200, 150, 255), outline=OL_, width=int(0.6 * S))
    elif var == 'B':      # a yellow pad with a spiral
        d.rounded_rectangle(P(5, 4, 27, 30), radius=1.5 * S, fill=(252, 232, 140, 255), outline=OL_, width=int(1.2 * S))
        d.rectangle(P(5, 4, 27, 8), fill=(200, 80, 70, 255), outline=OL_, width=int(1.0 * S))
        for k in range(5):
            d.ellipse(P(7.5 + k * 4, 2, 10 + k * 4, 6.5), outline=(90, 96, 106, 255), width=int(0.9 * S))
        for k in range(5):
            d.line(P(8, 12 + k * 3.5, 24, 12 + k * 3.5), fill=(170, 150, 90, 255), width=int(0.9 * S))
    else:                 # a sheet with «Aa»
        d.polygon(P(6, 2, 21, 2, 26, 7, 26, 30, 6, 30), fill=(252, 252, 252, 255), outline=OL_, width=int(1.2 * S))
        d.polygon(P(21, 2, 21, 7, 26, 7), fill=(214, 220, 230, 255), outline=OL_, width=int(0.8 * S))
        f = FR.ImageFont.truetype(B, 11 * S) if hasattr(FR, 'ImageFont') else None
        from PIL import ImageFont
        f = ImageFont.truetype(B, 12 * S)
        d.text(P(8.5, 10), 'Aa', font=f, fill=(60, 90, 140, 255))
        for k in range(2):
            d.line(P(9, 25 + k * 2.8, 23 - k * 5, 25 + k * 2.8), fill=(120, 130, 146, 255), width=int(0.9 * S))
    return DS.to4444(im.resize((n, n), Image.LANCZOS))


def cell_i():
    b, _ = base()
    cx, cy, cw, ch = OD.win(b, 130, 90, 540, 340, 'Значок «Блокнот»', True, ('close',))
    names = {'A': 'A: лист и карандаш', 'B': 'B: жёлтый блокнот', 'C': 'C: лист с «Aa»'}
    for k, var in enumerate('ABC'):
        x = cx + 30 + k * 170
        DS.put(b, note_icon(var, 48), x, cy + 30)
        DS.put(b, note_icon(var, 24), x + 60, cy + 42)
        DS.put(b, note_icon(var, 16), x + 92, cy + 46)
        FR.text(b, R, 12, x, cy + 100, names[var], TXT)
    FR.text(b, R, 12, cx + 30, cy + 150, 'В Dock рядом с Файлами, Терминалом и Настройками:', TXT)
    OD.dock(b, ['files', 'term', 'settings'], [])
    for k, var in enumerate('ABC'):
        x = cx + 60 + k * 150
        TK.rect(b, x - 10, cy + 170, 160 if False else 120, 56, (40, 48, 64))
        for j, ic in enumerate(('files', 'term')):
            DS.put(b, OD.prog_icon(ic, 24), x + j * 32, cy + 186)
        DS.put(b, note_icon(var, 24), x + 64, cy + 186)
        FR.text(b, R, 12, x + 70, cy + 245, var, TXT)
    return b


def main():
    OD.sheet('Б1.2: «Блокнот» (800×600, 1:1)',
             [('A: окно — текст моноширинным 13, выделение, курсор, строка состояния', cell_a()),
              ('B: меню «Файл» (* в заголовке — есть несохранённые правки)', cell_b()),
              ('C: меню «Правка»', cell_c()),
              ('D: меню «Вид»; перенос выключен — полоса прокрутки снизу', cell_d()),
              ('E: поиск и замена — полоса внизу окна (Ctrl+F / Ctrl+H), Esc закрывает', cell_e()),
              ('F: «Открыть» — НОВОЕ: стандартный диалог ui (для всех программ)', cell_f()),
              ('G: «Сохранить как» — тот же диалог с полем имени', cell_g()),
              ('H: закрытие с несохранёнными правками', cell_h()),
              ('I: значок, три варианта', cell_i())],
             ['Текст — своё поле на ядре редактора edcore.c (О9.6, то же, что у edit в Commander): UTF-8, отмена / повтор, выделение, буфер ОС; OS-API не меняется.',
              'Шрифт — Liberation Mono 13 или 16 (моноширинный: столбцы, табуляция по 8); перенос по словам по ширине окна, окно растягивается; концы строк LF / CR LF сохраняются.',
              'Открытие из «Файлов»: .txt .md .cfg .log .ini — «Блокнот» в open.cfg и «Открыть с помощью ▸»; файл из аргумента; перетаскивание файла на окно.',
              'Поиск: ▲▼ / F3 / Shift+F3, «Аа» — с учётом регистра, «2 из 3»; замена по одной или все (одним шагом отмены).',
              'Диалог «Открыть / Сохранить как» — новое в ui (OS-API): места как в «Файлах», список с колонками, имя, тип; его потом возьмут Рисовалка и другие.',
              'Без своего диалога можно иначе: «Открыть» — через «Файлы», «Сохранить как» — только поле с путём (проще, но неудобно).',
              'Настройки (шрифт, перенос, строка состояния, недавние файлы) — /disk/System/Settings/notepad.cfg. Предлагаю значок A.'],
             'b12-notepad.png')


if __name__ == '__main__':
    if sys.argv[1:2] == ['--icon']:
        # icon.png (MVX2) and nicon.h (the About box's 48 x 48, ARGB4444), committed
        import numpy as np
        app = os.path.join(HERE, '..', '..', 'sdk', 'apps', 'notepad')
        os.makedirs(app, exist_ok=True)
        im = note_icon(sys.argv[2], 48)
        im.save(os.path.join(app, 'icon.png'))
        a = np.asarray(im.convert('RGBA')).astype(np.int32) >> 4
        v = (a[..., 3] << 12) | (a[..., 0] << 8) | (a[..., 1] << 4) | a[..., 2]
        out = ['/* generated by docs/sketches/b12_notepad.py --icon %s (the approved sketch b12-notepad.png I): do not edit. ARGB4444. */' % sys.argv[2],
               'static const uint16_t nicon48[48 * 48] = {']
        out += ['\t' + ', '.join('0x%04X' % int(x) for x in v[r]) + ',' for r in range(48)]
        out.append('};')
        open(os.path.join(app, 'nicon.h'), 'w').write('\n'.join(out) + '\n')
    else:
        main()
