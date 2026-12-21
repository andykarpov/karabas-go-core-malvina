#!/usr/bin/env python3
"""О32 sketches for approval: where the catalogue is fetched from (File > Mirror…), in the approved look of o24_store.py:
    python3 docs/sketches/o32_mirror.py  ->  docs/sketches/o32-mirror.png"""
import o24_store as ST

OD, FR, TK = ST.OD, ST.FR, ST.TK
R, B, TXT, DIM, ACC, WHITE = ST.R, ST.B, ST.TXT, ST.DIM, ST.ACC, ST.WHITE
RED = (190, 40, 40)
MW, MH = 460, 306
MX, MY = (800 - MW) // 2, 140
OWN = 'http://192.168.1.5:8080/malvina'
ROOM = 'на SD2 свободно 5,3 ГБ'
FIRST = 'Программ в каталоге: 29 · проверен сегодня в 17:40 · ' + ROOM


def fit(s, w, f=R, px=13):
    if FR.width(f, px, s) > w:
        raise SystemExit('o32: does not fit: ' + s)
    return s


def store(status=FIRST, open_menu=None):
    """the catalogue's window as it is, only the line at the bottom is another"""
    b, (x, y, w, h) = ST.base(0)
    TK.field(b, x + 10, y + 4, 250, 'Найти', 'normal', True)
    OD.drop(b, x + w - 160, y + 4, 150, 'Все разделы')
    ST.rows(b, x + 10, y + 38, w - 20, 224, ST.ITEMS, 0)
    py = y + 272
    ST.DS.put(b, ST.app_icon('workshop', 48), x + 12, py + 4)
    TK.label(b, x + 72, py + 16, 'Мастерская Мальвины 1.1', TXT, B)
    FR.text(b, R, 12, x + 72, py + 34, 'Головоломка: расставьте детали так, чтобы цепочка дошла до конца.', TXT)
    FR.text(b, R, 12, x + 72, py + 58, 'Займёт 410 КБ на SD2', DIM)
    TK.button(b, x + w - 130, py + 92, 120, 'Установить', 'normal', False, default=True)
    OD.status(b, x, y + h - 24, w, fit(status, w - 16, R, 12))
    OD.topbar(b, ST.NAME, ST.MENUS, open_menu=open_menu)
    ST.badge(b)
    return b


def mirror(b, pick, own='', focus=False, sel=None, msg=None, bad=False, busy=False):
    """the window «Зеркало каталога»: pick 0 Cloudflare, 1 direct, 2 one's own"""
    cx, cy, cw, ch = OD.win(b, MX, MY, MW, MH, 'Зеркало каталога', True, ('close',))
    TK.label(b, cx + 18, cy + 26, 'Откуда загружать программы и обновления', TXT, B)
    for k, (t, d) in enumerate((('karabas.uk через Cloudflare', 'обычно быстрее всего'), ('karabas.uk напрямую', 'медленнее, если сервер далеко'), ('Свой адрес', ''))):
        yy = cy + 44 + 28 * k
        TK.radio(b, cx + 18, yy, t, pick == k)
        ST.rtext(b, R, 12, cx + cw - 18, yy + 13, d, DIM)
    TK.field(b, cx + 42, cy + 126, cw - 60, own or 'http://адрес/папка', 'disabled' if pick != 2 or busy else 'focus' if focus else 'normal', not own, sel)
    FR.text(b, R, 12, cx + 42, cy + 170, fit('Подпись каталога проверяется с любого адреса.', cw - 60, R, 12), DIM)
    if busy:
        FR.text(b, R, 12, cx + 18, cy + 206, msg, TXT)
        OD.progress(b, cx + 18, cy + 214, cw - 36, 0.4)
    elif msg:
        for k, s in enumerate(msg):
            FR.text(b, R, 12, cx + 18, cy + 200 + 17 * k, fit(s, cw - 36, R, 12), RED if bad and not k else TXT)
    TK.button(b, cx + cw - 14 - 110, cy + ch - 38, 110, 'Применить', 'disabled' if busy else 'normal', True, default=True)
    TK.button(b, cx + cw - 14 - 110 - 100, cy + ch - 38, 90, 'Отмена', 'normal', True)
    return b


def alert(b, l1, lines, buttons, w=430):
    h = 24 + 34 + 18 * (1 + len(lines)) + 46
    cx, cy, cw, ch = OD.win(b, (800 - w) // 2, 210, w, h, ST.NAME, True, ('close',))
    TK.label(b, cx + 18, cy + 28, fit(l1, cw - 36, B), TXT, B)
    for k, s in enumerate(lines):
        TK.label(b, cx + 18, cy + 48 + 18 * k, fit(s, cw - 36))
    x = cx + cw - 14
    for k, t in enumerate(buttons):         # from the right, the first the default
        bw = max(90, FR.width(R, 13, t) + 28)
        x -= bw
        TK.button(b, x, cy + ch - 38, bw, t, 'normal', True, default=k == 0)
        x -= 10
    return b


def c_menu():
    b = store(open_menu='Файл')
    x = 32 + FR.width(B, 13, ST.NAME) + 10
    OD.menu(b, x, 23, [('Проверить сейчас', 'Ctrl+R', ''), ('Зеркало…', '', 'hover'), None, ('Закрыть', 'Ctrl+W', '')], w=220)
    return b


def main():
    OD.sheet('О32: зеркало «Каталога программ» (800×600, 1:1; программы и адреса — для примера)',
             [('A: «Файл → Зеркало…»; пока ставится программа, пункт серый', c_menu()),
              ('B: окно выбора, как у всех сейчас', mirror(store(), 0)),
              ('C: свой адрес — поле включается вместе с пунктом', mirror(store(), 2, OWN, True)),
              ('D: «Применить» — сначала проверка, прежний адрес ещё действует', mirror(store(), 2, OWN, busy=True, msg='Загружаю каталог с 192.168.1.5…')),
              ('E: не вышло — причина в окне, адрес можно поправить', mirror(store(), 2, OWN, True, msg=('Адрес не отвечает.', 'Действует прежний: karabas.uk через Cloudflare.'), bad=True)),
              ('F: вышло — окно закрылось, зеркало названо в нижней строке',
               store('Программ в каталоге: 29 · проверен сегодня в 18:01 · с 192.168.1.5 · ' + ROOM)),
              ('G: нет связи — из сообщения сразу к выбору зеркала',
               alert(store(), 'Каталог не открылся: нет связи.', ['Показан тот, что загружен раньше.'], ['OK', 'Зеркало…'])),
              ('H: зеркало отстало — это не обрыв связи',
               alert(store('Программ в каталоге: 29 · проверен сегодня в 18:01 · с 192.168.1.5 · ' + ROOM), '«Рисовалка» не установлена.',
                     ['На зеркале 192.168.1.5 этого файла пока нет.'], ['OK', 'Зеркало…']))],
             ['Другие причины в окне E: «Нужен адрес http://: https здесь не работает», «По этому адресу нет каталога», «Подпись каталога неверна».',
              'Опрашивается только выбранный адрес, сам на другой «Каталог» не переходит. Он же — для ежедневной проверки и обновления системы.',
              'Для основного адреса нижняя строка прежняя. Для karabas.uk напрямую в ней «karabas.uk напрямую». Свой адрес помнится при переключении.'],
             'o32-mirror.png')


if __name__ == '__main__':
    main()
