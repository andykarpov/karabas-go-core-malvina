#!/usr/bin/env python3
"""О31 sketch for approval: the system updated over the network (the new one on SD2, a starter picks it):
    python3 docs/sketches/o31_system.py  ->  docs/sketches/o31-system.png
The catalogue as approved in o24_store.py, the boxes and the boot screen as in o28_power.py."""
import o24_store as ST
import o27_look as L
import o28_power as P

OD, FR, DK, TK, DS = ST.OD, ST.FR, ST.DK, ST.TK, ST.DS
R, B, TXT, DIM, WHITE = ST.R, ST.B, ST.TXT, ST.DIM, ST.WHITE
_icon = ST.app_icon


def app_icon(kind, n):
    return DS.to4444(DK.small(DK.icon('logo'), n).convert('RGBA')) if kind == 'system' else _icon(kind, n)


ST.app_icon = app_icon
SYSTEM = ('system', 'Malvina', 'Система: рабочий стол, диски, библиотеки', '0.11', 1434, 'upd')
OLD, NEW = '0.10.1', '0.11'


def list_(b, x, y, w, items, sel, right):
    X, Y, WD = x + 10, y + 38, w - 20
    ST.rows(b, X, Y, WD, 224, items, sel)
    for k, (t, d) in enumerate(right):
        yy = Y + 1 + k * 44
        TK.rect(b, X + WD - 230, yy + 4, 210, 36, ST.SEL_D if k == sel else WHITE)
        ST.rtext(b, B, 12, X + WD - 26, yy + 18, t, TXT)
        ST.rtext(b, R, 12, X + WD - 26, yy + 35, d, DIM)
    return y + 272


def updates(low):
    b, (x, y, w, h) = ST.base(1, 2)
    TK.label(b, x + 12, y + 22, 'Обновлений: 2, всего 1,5 МБ', TXT, B)
    TK.button(b, x + w - 10 - 130, y + 4, 130, 'Обновить всё', 'normal', False, default=low is None)
    busy = low is not None
    py = list_(b, x, y, w, [SYSTEM, ST.ITEMS[1]], 0, [('ставится…' if busy else OLD + ' → ' + NEW, '1,4 МБ'), ('1.3 → 1.4', '64 КБ')])
    if busy:
        low(b, x, py, w)
    else:
        TK.label(b, x + 12, py + 16, 'Что нового в Malvina 0.11', TXT, B)
        for k, s in enumerate(('• окна «О программе» одного вида', '• Рисовалка открывает большие картинки, когда памяти мало')):
            FR.text(b, R, 12, x + 12, py + 36 + 17 * k, s, TXT)
        FR.text(b, R, 12, x + 12, py + 76, 'Прежняя версия остаётся: если новая не запустится, система вернётся к ней сама.', DIM)
        TK.button(b, x + w - 10 - 120, py + 92, 120, 'Обновить', 'normal', False)
        TK.check(b, x + 12, py + 98, 'Проверять раз в сутки', True)
    OD.status(b, x, y + h - 24, w, 'Ставится 1 программа · в очереди 0' if busy else 'Проверено сегодня в 17:40 · само ничего не ставится')
    ST.finish(b)
    return b


def c_list():
    return updates(None)


def c_load():
    def low(b, x, py, w):
        DS.put(b, app_icon('system', 48), x + 12, py + 4)
        TK.label(b, x + 72, py + 16, 'Malvina 0.11', TXT, B)
        FR.text(b, R, 12, x + 72, py + 36, 'Скачано 0,6 из 1,4 МБ · система', TXT)
        OD.progress(b, x + 72, py + 46, w - 92, 0.43)
        FR.text(b, R, 12, x + 72, py + 80, 'Работать можно дальше: новая версия включится после перезагрузки.', DIM)
        TK.button(b, x + w - 10 - 120, py + 92, 120, 'Отмена', 'normal', False)
    return updates(low)


def c_ready():
    b = P.back()
    P.box(b, 220, 470, 'Каталог программ', ['Malvina 0.11 готова', 'Она заработает после перезагрузки.', 'Система закроет программы и допишет файлы на диски.'],
          ['Позже', 'Перезагрузить'], 'i', P.BLUE)
    return P.finish(b, 'Каталог программ', ('files', 'notepad'), ST.MENUS)


def c_boot():
    b = P.boot()
    P.mid(b, B, 16, 482, 'Malvina 0.11 не запустилась', WHITE)
    P.mid(b, R, 14, 508, 'Включаю прежнюю, 0.10.1', (150, 164, 196))
    return b


def c_back():
    b = L.desk()
    P.box(b, 220, 530, 'Malvina', ['Работает прежняя Malvina, 0.10.1', 'Новая, 0.11, не запустилась. Файлы и настройки на месте.', 'Её можно убрать с SD2 или попробовать ещё раз.'],
          ['Попробовать ещё раз', 'Продолжить'], '!', left='Убрать 0.11')
    return P.finish(b, 'Malvina', (), ())


def c_have():
    b, (x, y, w, h) = ST.base(2, 0)
    it = [SYSTEM[:5] + ('have',), ST.ITEMS[1][:5] + ('have',), ST.ITEMS[2], ST.ITEMS[4]]
    X, Y, WD = x + 10, y + 8, w - 20
    ST.rows(b, X, Y, WD, 254, it, 0)
    for k, s in enumerate(('на SD2, поверх встроенной 0.10.1', 'на SD2, поверх встроенной 1.3', 'встроенная', 'встроенная')):
        yy = Y + 1 + k * 44
        TK.rect(b, X + WD - 230, yy + 4, 210, 18, ST.SEL_D if k == 0 else WHITE)
        ST.rtext(b, R, 12, X + WD - 26, yy + 18, s, TXT if k < 2 else DIM)
    py = y + 272
    DS.put(b, app_icon('system', 48), x + 12, py + 4)
    TK.label(b, x + 72, py + 16, 'Malvina 0.11', TXT, B)
    FR.text(b, R, 12, x + 72, py + 34, 'Система лежит на SD2. Если её убрать, после перезагрузки заработает 0.10.1 из образа.', TXT)
    TK.button(b, x + w - 10 - 150, py + 92, 150, 'Убрать обновление', 'normal', False)
    OD.status(b, x, y + h - 24, w, 'На SD2: система и 1 программа (1,5 МБ) · встроенные удалить нельзя')
    ST.finish(b, False)
    return b


if __name__ == '__main__':
    OD.sheet('О31: обновление системы по сети (800×600, 1:1; версии и размеры — для примера)',
             [('1: «Обновления» — система первой строкой, над программами', c_list()), ('2: идёт загрузка', c_load()),
              ('3: готово: сейчас или потом', c_ready()), ('4: новая не запустилась — на заставке при следующем старте', c_boot()),
              ('5: и окно на столе после этого', c_back()), ('6: «Установлено» — вернуться к встроенной', c_have())],
             ['Новая система ложится на SD2, образ на SD1 не меняется. Без карты SD2 работает система из образа.',
              'Новый образ с более новой системой сам берёт верх, как у программ. Само ничего не ставится и не перезагружается.',
              'Файл malvina.kg (железо и загрузчик) обновляется, как и раньше, через меню платы; если новой системе нужен новый, строка об этом скажет.'],
             'o31-system.png')
