#!/usr/bin/env python3
"""О9.5 · Malvina Commander: the operations' dialogs (o95-ops.png), on o9_mc.py's grid and theme A: F5 without the
dead "keep times" box (copy.c always keeps them), a folder among the selected, the taken name, F6 move / rename, F7,
F8 several / for good, an error."""
import os
from PIL import Image, ImageDraw
from o9_mc import base, dialog, button, label, UI, HERE

SEL = ('notes.txt', 'readme.md', 'Programs')


def input_(s, x, y, w, t):
    s.put(x, y, t.ljust(w), 0, 6)
    s.put(x + len(t), y, ' ', 0, 7)              # the cursor (a light block)


def c_copy(var):
    s, C = base(var, sel=SEL)
    x, y = dialog(s, 56, 8, 'Копирование', C)
    s.put(x + 3, y + 2, 'Копировать 2 файла (4 640 байт) и 1 папку в:', 0, 7)
    input_(s, x + 3, y + 3, 50, '/disk/Documents/')
    s.hline(x, y + 5, 56, 0, 7)
    button(s, x + 14, y + 6, 'Копировать', True)
    button(s, x + 33, y + 6, 'Отмена')
    return s


def c_taken(var):
    s, C = base(var, sel=SEL)
    x, y = dialog(s, 56, 11, 'Копирование', C)
    s.put(x + 3, y + 2, 'В /disk/Documents уже есть', 0, 7)
    s.put(x + 3, y + 3, 'readme.md', 0, 7, True)
    s.put(x + 3, y + 4, 'там:   3 108 байт, 06.12.26 18:42', 8, 7)
    s.put(x + 3, y + 5, 'новый: 3 108 байт, 09.12.26 10:00', 8, 7)
    s.put(x + 3, y + 6, '[ ] так же для остальных (ещё 1)', 0, 7)
    s.hline(x, y + 8, 56, 0, 7)
    button(s, x + 5, y + 9, 'Заменить', True)
    button(s, x + 21, y + 9, 'Пропустить')
    button(s, x + 39, y + 9, 'Стоп')
    return s


def c_move(var):
    s, C = base(var)
    x, y = dialog(s, 56, 9, 'Перенос', C)
    s.put(x + 3, y + 2, 'Перенести «hello.lua» в папку или новое имя:', 0, 7)
    input_(s, x + 3, y + 3, 50, '/disk/Documents/')
    s.put(x + 3, y + 4, 'имя без «/» — переименовать здесь', 8, 7)
    s.hline(x, y + 6, 56, 0, 7)
    button(s, x + 14, y + 7, 'Перенести', True)
    button(s, x + 32, y + 7, 'Отмена')
    return s


def c_mkdir(var):
    s, C = base(var)
    x, y = dialog(s, 46, 8, 'Новая папка', C)
    s.put(x + 3, y + 2, 'Имя папки в /disk:', 0, 7)
    input_(s, x + 3, y + 3, 40, 'Новая папка')
    s.hline(x, y + 5, 46, 0, 7)
    button(s, x + 9, y + 6, 'Создать', True)
    button(s, x + 25, y + 6, 'Отмена')
    return s


def c_delete(var):
    s, C = base(var, sel=SEL)
    x, y = dialog(s, 46, 8, 'Удаление', C)
    s.put(x + 3, y + 2, 'Удалить насовсем 3 объекта', 0, 7)
    s.put(x + 3, y + 3, '(2 файла, 1 папку со всем в ней)?', 0, 7, True)
    s.put(x + 3, y + 4, 'вернуть их будет нельзя', 1, 7)
    s.hline(x, y + 5, 46, 0, 7)
    button(s, x + 6, y + 6, 'Удалить насовсем')
    button(s, x + 29, y + 6, 'Отмена', True)
    return s


def c_error(var):
    s, C = base(var, sel=SEL)
    x, y = dialog(s, 46, 7, 'Ошибка', C)
    s.put(x + 3, y + 2, 'Не скопирован «big.bin»:', 0, 7)
    s.put(x + 3, y + 3, 'нет места на томе /ram', 1, 7, True)
    s.hline(x, y + 4, 46, 0, 7)
    button(s, x + 19, y + 5, 'OK', True)
    return s


def main():
    tiles = [
        label(c_copy('A').image(), 'C1 · F5 — копирование (без флажка «время»)', 'время файлов сохраняется всегда (copy.c); папка среди выбранных — отдельно'),
        label(c_taken('A').image(), 'C2 · имя занято', 'Заменить / Пропустить / Стоп; флажок — пробелом, «ещё N» — сколько ещё занятых'),
        label(c_move('A').image(), 'C3 · F6 — перенос / новое имя', 'путь — другая панель; имя без «/» — переименовать на месте'),
        label(c_mkdir('A').image(), 'C4 · F7 — новая папка', 'курсор потом на ней'),
        label(c_delete('A').image(), 'C5 · Shift+F8 (и F8 там, где нет корзины: /ram)', 'фокус на «Отмена»: Enter ничего не удаляет'),
        label(c_error('A').image(), 'C6 · ошибка', 'что не сделано и почему; остальное идёт дальше'),
    ]
    W = 2 * tiles[0].width + 30
    rows = (len(tiles) + 1) // 2
    H = rows * (tiles[0].height + 20) + 50
    sheet = Image.new('RGB', (W, H), (0xFF, 0xFF, 0xFF))
    d = ImageDraw.Draw(sheet)
    d.text((10, 8), 'О9.5 · Malvina Commander — диалоги операций (к A4–A6 эскиза o9-mc.png)', font=UI, fill=(0x1E, 0x22, 0x28))
    for i, t in enumerate(tiles):
        sheet.paste(t, (10 + (i % 2) * (t.width + 10), 40 + (i // 2) * (t.height + 20)))
    sheet.save(os.path.join(HERE, 'o95-ops.png'), optimize=True)
    print('o95-ops.png', sheet.size)


if __name__ == '__main__':
    main()
