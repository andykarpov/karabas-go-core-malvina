#!/usr/bin/env python3
"""О70.3 (proposed): an FTP server in a panel of mc: the volumes' list with FTP, the connection, the panel, a copy.
Writes o70-mcftp.png."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import o9_mc as M   # noqa: E402
from PIL import Image, ImageDraw   # noqa: E402

FTP = [('..', 'ВВЕРХ', '', True), ('gnu', 'ПАПКА', '14.11.26', True), ('old-gnu', 'ПАПКА', '02.03.21', True), ('pub', 'ПАПКА', '05.05.20', True),
       ('CRYPTO.README', '2 925', '20.07.05', False), ('MISSING-FILES', '17 864', '23.10.03', False), ('README', '2 925', '20.07.05', False),
       ('welcome.msg', '954', '10.08.21', False)]


def base(k=6):
    C = M.look('A')
    s = M.Scr(80, 25)
    M.panel(s, 0, 0, 40, 23, '/sd2/malvina', M.RIGHT[:1] + M.RIGHT[4:], 0, False, C, free='1,7 ГБ свободно из 7,4 ГБ')
    M.panel(s, 40, 0, 40, 23, 'ftp://ftp.gnu.org/', FTP, k, True, C, free='anonymous · связь не шифруется')
    s.put(0, 23, '/sd2/malvina> ', 12, 0, True)
    s.cur = (14, 23)
    M.keybar(s, 24, C)
    return s, C


def vols():
    s, C = M.base('A')
    x, y = 43, 4
    s.fill(x - 1, y, 38, 10, 7)
    s.box(x, y, 36, 10, 0, 7, True, 'Правая панель', 0, 7)
    rows = ['1  /disk  Диск    12,3 МБ из 16', '2  /sd2   SD2      1,7 ГБ из 7,4', '3  /ram   Память   3,9 МБ из 4', None, '4  ftp.gnu.org', '5  192.168.1.10  (user)', '6  Другой сервер FTP…']
    for i, r in enumerate(rows):
        if r is None:
            s.hline(x, y + 1 + i, 36, 0, 7)
            continue
        fg, bg = (15, 4) if i == 4 else (0, 7)
        s.put(x + 1, y + 1 + i, (' ' + r).ljust(34)[:34], fg, bg, i == 4)
    return s


def conn():
    s, C = M.base('A')
    x, y = M.dialog(s, 52, 12, 'Сервер FTP', C)
    for i, (l, v) in enumerate((('Адрес:', '192.168.1.10'), ('Порт:', '21'), ('Имя:', 'user'), ('Пароль:', '••••••••'), ('Папка:', '/'))):
        s.put(x + 3, y + 2 + i, l, 0, 7)
        s.put(x + 13, y + 2 + i, v.ljust(35), 0, 6)
    s.put(x + 3, y + 8, '[ ] запомнить пароль (открытым текстом)', 0, 7)
    s.hline(x, y + 9, 52, 0, 7)
    M.button(s, x + 11, y + 10, 'Подключить', True)
    M.button(s, x + 30, y + 10, 'Отмена')
    return s


def copy():
    s, C = base(5)
    x, y = M.dialog(s, 56, 9, 'Копирование', C)
    s.put(x + 3, y + 2, 'MISSING-FILES', 0, 7)
    s.put(x + 3, y + 3, '→ /sd2/malvina/MISSING-FILES', 0, 7)
    s.put(x + 3, y + 4, '█' * 31 + '░' * 19, 4, 7)
    s.put(x + 3, y + 5, 'Файл 1 из 1 · 11 264 из 17 864 байт · 63 %', 0, 7)
    M.button(s, x + 23, y + 7, 'Стоп')
    return s


if __name__ == '__main__':
    t = [M.label(vols().image(), 'A · Alt+F2 — тома и серверы FTP', 'два последних сервера запоминаются'),
         M.label(conn().image(), 'B · «Другой сервер FTP…»', 'пустое имя — anonymous'),
         M.label(base()[0].image(), 'C · сервер в правой панели', 'F5 копирует в обе стороны, F6 — имя, F7 — папка, F8 — удалить насовсем (корзины там нет)'),
         M.label(copy().image(), 'D · копирование с сервера', 'тот же диалог, что и между папками; можно остановить')]
    w, h = t[0].size
    im = Image.new('RGB', (2 * w + 30, 40 + 2 * (h + 16) + 60), (255, 255, 255))
    d = ImageDraw.Draw(im)
    d.text((10, 10), 'О70.3, эскиз: сервер FTP в панели mc', font=M.UI, fill=(0, 0, 0))
    for k, c in enumerate(t):
        im.paste(c, (10 + (k % 2) * (w + 10), 40 + (k // 2) * (h + 16)))
    y = 40 + 2 * (h + 16)
    d.text((10, y), 'F3 — просмотр (файл сначала скачивается в /ram). F4 (правка) и запуск программ с сервера — нет: сначала скопировать.', font=M.UIR, fill=(40, 40, 40))
    d.text((10, y + 22), 'Между двумя серверами копировать нельзя. Только пассивный режим; ftps и sftp — нет.', font=M.UIR, fill=(40, 40, 40))
    im.save(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'o70-mcftp.png'), optimize=True)
