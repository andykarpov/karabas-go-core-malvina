#!/usr/bin/env python3
"""О9.6а · more on the terminal (o96a-more.png): o9_mc.py's grid and theme A. The text a page at a time, the last row
the prompt: black on light grey (the terminal's 7), the file's name, the percent; '/' asks for a pattern there; found
words shown as they are (no highlighting: more, not less); the end of the last file: "(КОНЕЦ)"."""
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

Строки длиннее экрана переносятся (F2) или режутся.

Шестнадцатеричный вид — F4.

# Командная строка

Команды идут в sh на том же терминале, панели
убираются на время их работы.
  ls, cat, head, tail, more, grep, find, wc
  cp, mv, rm, mkdir, rmdir, touch, df, du
  sort, uniq, cut, tr, tee, diff, cmp, od
""".split('\n')


def scr(prompt, cur):
    s = Scr(80, 25)
    s.put(0, 0, '/disk> more readme.md', 12, 0, True)
    s.put(len('/disk> '), 0, 'more readme.md', 7, 0)
    for i, t in enumerate(TEXT[:23]):
        s.put(0, 1 + i, t, 7, 0)   # plain: more does not format
    s.put(0, 24, prompt, 0, 7)
    s.cur = (cur, 24)
    return s


def main():
    tiles = [
        label(scr('--Далее-- readme.md (41 %)', 26).image(), 'E1 · страница и подсказка',
              'пробел — страница, Enter — строка, b — назад, / — поиск, n — дальше, q — выход'),
        label(scr('/строка', 7).image(), 'E2 · / — что искать', 'Enter — к первой строке с ним (страница начинается с неё), Esc — отмена'),
        label(scr('--Далее-- (КОНЕЦ) readme.md   (следующий: notes.txt)', 52).image(), 'E3 · конец файла',
              'несколько файлов: пробел — следующий, «:: notes.txt ::» над ним'),
        label(scr('Не найдено: «Lua»  --Далее-- readme.md (41 %)', 46).image(), 'E4 · не найдено', 'строка та же; текст не прокручен'),
    ]
    W = 2 * tiles[0].width + 30
    H = 2 * (tiles[0].height + 20) + 50
    sheet = Image.new('RGB', (W, H), (0xFF, 0xFF, 0xFF))
    d = ImageDraw.Draw(sheet)
    d.text((10, 8), 'О9.6а · more — постраничный просмотр на терминале (вывод не в терминал — как cat)', font=UI, fill=(0x1E, 0x22, 0x28))
    for i, t in enumerate(tiles):
        sheet.paste(t, (10 + (i % 2) * (t.width + 10), 40 + (i // 2) * (t.height + 20)))
    sheet.save(os.path.join(HERE, 'o96a-more.png'), optimize=True)
    print('o96a-more.png', sheet.size)


if __name__ == '__main__':
    main()
