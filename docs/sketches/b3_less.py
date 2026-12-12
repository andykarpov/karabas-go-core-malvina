#!/usr/bin/env python3
"""Б3 · less on the terminal (b3-less.png): o9_mc.py's grid and theme A, as more (o96a-more.png) does. less, unlike
more: the alternate screen (the shell's screen back after q), back and forth anywhere, the found words highlighted,
the status line always there, line numbers (-N), long lines cut (-S) with Left / Right, G / g, ? back search,
F follow (a growing file: PLAY_STATS), h help. Not a terminal: as cat."""
import os
from PIL import Image, ImageDraw
from o9_mc import Scr, label, UI, HERE

TEXT = """Это текстовый файл Malvina OS.
Открой меня двойным щелчком: cat в Терминале.

# Malvina Commander

Две панели, клавиатура прежде всего:
  F3  просмотр      F4  правка
  F5  копия        F6  перенос / имя
  F7  папка        F8  в корзину
  Ctrl+O  панели прочь (вывод программ)
  Alt+F1 / Alt+F2  тома слева / справа

Строки длиннее экрана переносятся (F2) или режутся: так в просмотре, так и в less -S, где длинная строка уходит вправо за край экрана и видна стрелками.

Шестнадцатеричный вид — F4.

# Командная строка

Команды идут в sh на том же терминале, панели
убираются на время их работы.
  ls, cat, head, tail, more, less, grep, find, wc
  cp, mv, rm, mkdir, rmdir, touch, df, du
  sort, uniq, cut, tr, tee, diff, cmp, od
  строка поиска: / вперёд, ? назад, n и N — дальше
""".split('\n')

STATUS_FG, STATUS_BG = 0, 7     # black on light grey, as more's prompt
HIT_FG, HIT_BG = 0, 3           # a found word: black on yellow
NUM_FG = 8                      # line numbers: dark grey


def wrap(lines, cols):
    """Rows as less shows them without -S: long lines wrapped (the line's number on its first row)."""
    out = []
    for n, t in enumerate(lines, 1):
        if not t:
            out.append((n, ''))
            continue
        first = True
        while t:
            out.append((n if first else None, t[:cols]))
            t = t[cols:]
            first = False
    return out


def text_rows(s, rows, y0=0, hit=None, num=False, chop=False, shift=0):
    cols = s.c - (7 if num else 0)
    src = [(n, t) for n, t in enumerate(TEXT, 1)] if chop else wrap(TEXT, cols)
    for i, (n, t) in enumerate(src[y0:y0 + rows]):
        x = 0
        if num:
            if n is not None:
                s.put(0, i, '%5d ' % n, NUM_FG, 0)
            x = 7
        if chop:
            t = t[shift:]
            if len(t) > cols:
                t = t[:cols - 1]
                s.put(s.c - 1, i, '>', 0, 7)
        s.put(x, i, t[:cols], 7, 0)
        if hit:
            k = t.find(hit)
            while k >= 0 and k < cols:
                s.put(x + k, i, hit, HIT_FG, HIT_BG)
                k = t.find(hit, k + 1)


def status(s, left, right, cur=None):
    s.put(0, s.r - 1, ' ' * s.c, STATUS_FG, STATUS_BG)
    s.put(0, s.r - 1, left, STATUS_FG, STATUS_BG)
    s.put(s.c - len(right) - 1, s.r - 1, right, STATUS_FG, STATUS_BG)
    s.cur = (cur if cur is not None else len(left), s.r - 1)


def page():
    s = Scr(80, 25)
    text_rows(s, 24)
    status(s, ':', 'readme.md · строки 1–24 из 31 · 68 %', 1)
    return s


def search():
    s = Scr(80, 25)
    text_rows(s, 24, y0=0, hit='стро')
    status(s, '/стро', 'найдено: 5 · readme.md · 68 %')
    return s


def numbered():
    s = Scr(80, 25)
    text_rows(s, 24, y0=0, num=True, chop=True, shift=0)
    status(s, ':', '-N -S · readme.md · строки 1–24 из 30', 1)
    return s


def follow():
    s = Scr(80, 25)
    log = ['STAT %d 2 %d 0 %d %d 0 %d %d %d' % (298779 + 1020 * i, 36 + i % 9, 430 + i % 8, 42 + i % 5,
                                               5000 + 731 * (i % 7), 4400 + 512 * (i % 6), -15 - i % 3)
           for i in range(30)]
    for i, t in enumerate(log[-24:]):
        s.put(0, i, t, 7, 0)
    status(s, 'Жду новых строк… Ctrl+C — стоп', '/disk/s6.txt · 217 строк')
    return s


def help_scr():
    s = Scr(80, 25)
    H = [
        ('', 'less — клавиши'),
        ('пробел f PgDn', 'страница вперёд          b PgUp      страница назад'),
        ('Enter j ↓', 'строка вперёд            k ↑         строка назад'),
        ('d', 'полстраницы вперёд       u           полстраницы назад'),
        ('g Home <', 'начало                   G End >     конец'),
        ('/текст', 'искать вперёд            ?текст      искать назад'),
        ('n', 'следующее                N           предыдущее'),
        ('Esc u', 'убрать подсветку'),
        ('-N', 'номера строк вкл / выкл  -S          резать длинные строки'),
        ('← →', 'вбок на полэкрана (при -S)'),
        ('F', 'ждать новых строк (как tail -f), Ctrl+C — стоп'),
        ('=', 'имя, строки, байты, %'),
        (':n :p', 'следующий / предыдущий файл'),
        ('h', 'эта справка               q Q Ctrl+C  выход'),
        ('', ''),
        ('', 'Поиск без регистра (латиница, кириллица); буквы в нём заглавные — с регистром.'),
        ('', 'less ФАЙЛ...   less < файл   ls -l | less   less -N -S ФАЙЛ'),
    ]
    for i, (k, t) in enumerate(H):
        if k:
            s.put(2, 1 + i, k, 15, 0, True)
            s.put(18, 1 + i, t, 7, 0)
        else:
            s.put(2, 1 + i, t, 15 if i == 0 else 7, 0, i == 0)
    status(s, 'Справка — q назад', '')
    return s


def after():
    s = Scr(80, 25)
    s.put(0, 0, '/disk> ls', 12, 0, True)
    s.put(len('/disk> '), 0, 'ls', 7, 0)
    s.put(0, 1, 'Documents  Programs  System  readme.md  s6.txt', 7, 0)
    s.put(0, 2, '/disk> ', 12, 0, True)
    s.put(len('/disk> '), 2, 'less readme.md', 7, 0)
    s.put(0, 3, '/disk> ', 12, 0, True)
    s.cur = (7, 3)
    return s


def main():
    tiles = [
        label(page().image(), 'L1 · страница', 'свой экран терминала; внизу всегда строка: «:» слева, файл, строки, % справа'),
        label(search().image(), 'L2 · / — поиск', 'все совпадения на экране подсвечены; n / N — следующее / предыдущее'),
        label(numbered().image(), 'L3 · -N и -S', 'номера строк; длинные режутся, «>» — есть ещё; ← → — вбок'),
        label(follow().image(), 'L4 · F — ждать новых строк', 'для растущего файла (PLAY_STATS, журналы); Ctrl+C — снова листать'),
        label(help_scr().image(), 'L5 · h — справка', 'одна страница; q — обратно к тексту'),
        label(after().image(), 'L6 · q — выход', 'экран оболочки как был до less (в отличие от more текст не остаётся)'),
    ]
    W = 2 * tiles[0].width + 30
    H = 3 * (tiles[0].height + 20) + 50
    sheet = Image.new('RGB', (W, H), (0xFF, 0xFF, 0xFF))
    d = ImageDraw.Draw(sheet)
    d.text((10, 8), 'Б3 · less — просмотр с прокруткой назад, поиском и подсветкой (вывод не в терминал — как cat)',
           font=UI, fill=(0x1E, 0x22, 0x28))
    for i, t in enumerate(tiles):
        sheet.paste(t, (10 + (i % 2) * (t.width + 10), 40 + (i // 2) * (t.height + 20)))
    sheet.save(os.path.join(HERE, 'b3-less.png'), optimize=True)
    print('b3-less.png', sheet.size)


if __name__ == '__main__':
    main()
