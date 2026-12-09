#!/usr/bin/env python3
"""О6.3 (proposed): the pages of «Настройки» in the approved layout B (sections on the left, a page on the right), with
the real ui metrics: the side list = MV_UI_SIDE (16-pixel icons, rows of 24), the number field = MV_UI_NUMBER (OS-API 61).
Writes o6-settings-pages.png. Uses o6_desk.py's drawing."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import o6_desk as O  # noqa: E402

TK, FR, DS, CU = O.TK, O.FR, O.DS, O.CU
PAGES = [('term', 'Язык и клавиатура'), ('clock', 'Дата и время'), ('settings', 'О системе')]
GREY = (110, 116, 126)


def base(page):
    b = O.desk(prog='Настройки', menus=('Файл', 'Справка'))
    O.dock(b, ['files', 'term', 'settings'], ['settings'])
    cx, cy, cw, ch = O.win(b, 60, 50, 660, 440, 'Настройки — ' + PAGES[page][1], True, buttons=('min', 'close'))
    TK.rect(b, cx, cy, 170, ch, O.SIDE)
    TK.rect(b, cx + 169, cy, 1, ch, (210, 214, 220))
    for k, (ic, n) in enumerate(PAGES):
        yy = cy + 8 + k * 26
        if k == page:
            TK.rect(b, cx + 4, yy, 161, 24, O.ACC)
        DS.put(b, O.prog_icon(ic, 16), cx + 12, yy + 4)
        TK.label(b, cx + 36, yy + 17, O.clip(n, O.R, 13, 126), O.WHITE if k == page else O.TXT)
    TK.label(b, cx + 190, cy + 30, PAGES[page][1], O.TXT, O.B)
    O.topbar(b, 'Настройки', ('Файл', 'Справка'))
    return b, (cx + 190, cy + 50, cw - 210, ch)


def kbd():
    b, (x, y, w, h) = base(0)
    TK.label(b, x, y + 17, 'Язык системы:')
    O.drop(b, x + 140, y, 200, 'Русский')
    TK.label(b, x, y + 56, 'Раскладки:')
    TK.listbox(b, x + 140, y + 40, 260, 64, [], -1, True)
    TK.rect(b, x + 141, y + 41, 258, 62, O.WHITE)
    for k, (n, on) in enumerate((('EN — английская (US)', True), ('RU — русская (ЙЦУКЕН)', True), ('UA — українська', False))):
        TK.check(b, x + 148, y + 44 + 20 * k, n, on)
    TK.label(b, x, y + 134, 'Переключать:')
    for k, n in enumerate(('Ctrl + Shift', 'Alt + Shift', 'Caps Lock')):
        TK.radio(b, x + 140, y + 121 + 24 * k, n, k == 0)
    TK.label(b, x, y + 214, 'Проверка:')
    TK.field(b, x + 140, y + 200, 260, 'Привет, Malvina', 'focus')
    TK.label(b, x, y + 260, 'Раскладки — файлы /disk/System/Keymaps/*.kmap;', GREY)
    TK.label(b, x, y + 278, 'EN вшита: без диска клавиатура работает.', GREY)
    return b


def time_(open_zone=False, utc=True):
    b, (x, y, w, h) = base(1)
    TK.label(b, x, y + 17, 'Дата:')
    O.spin(b, x + 140, y, 44, '07')
    O.drop(b, x + 190, y, 110, 'декабря')
    O.spin(b, x + 306, y, 60, '2026')
    TK.label(b, x, y + 51, 'Время:')
    O.spin(b, x + 140, y + 34, 44, '15')
    TK.label(b, x + 188, y + 51, ':')
    O.spin(b, x + 196, y + 34, 44, '42')
    TK.button(b, x + 306, y + 34, 110, 'Установить', 'normal', True)
    TK.label(b, x, y + 85, 'Часы платы:')
    TK.radio(b, x + 140, y + 72, 'по местному времени (как у других ядер)', not utc)
    TK.radio(b, x + 140, y + 96, 'по UTC', utc)
    TK.label(b, x, y + 137, 'Часовой пояс:', O.TXT if utc else O.OFF)
    if utc:
        O.drop(b, x + 140, y + 120, 250, 'UTC+3 — Москва, Стамбул', 'focus' if open_zone else 'normal')
    else:
        TK.box(b, x + 140, y + 120, 250, 24, (244, 245, 247), (236, 238, 242), True)
        TK.frame(b, x + 140, y + 120, 250, 24, (214, 218, 224))
        TK.label(b, x + 148, y + 137, 'не нужен: часы и так местные', O.OFF)
    TK.label(b, x, y + 182, 'Дата и время — по кнопке «Установить» (пока поля правят, они не', GREY)
    TK.label(b, x, y + 200, 'идут); остальное — сразу. Часы общие для всех ядер платы (MCU).', GREY)
    if open_zone:
        zones = ['UTC+1 — Белград, Варшава', 'UTC+2 — Киев, Афины', 'UTC+3 — Москва, Стамбул', 'UTC+4 — Самара, Баку',
                 'UTC+5 — Екатеринбург', 'UTC+6 — Омск', 'UTC+7 — Новосибирск', 'UTC+8 — Иркутск, Пекин', 'UTC+9 — Якутск, Токио']
        items = [(z, '', 'hover' if k == 3 else 'checked' if k == 2 else 'normal') for k, z in enumerate(zones)]
        O.menu(b, x + 140, y + 145, items, w=250, top_arrow=True, bottom_arrow=True)
        CU.show(b, O.ARROW, x + 250, y + 145 + 20 + 24 * 3 + 10)
    return b


def about():
    b, (x, y, w, h) = base(2)
    FR.put(b, O.DK.small(O.DK.icon('logo'), 48), x, y + 4)
    FR.text(b, O.B, 18, x + 64, y + 26, 'Malvina 0.6', O.TXT)
    TK.label(b, x + 64, y + 46, 'ядро 2026-12-07, ПЛИС 26120303', O.OFF)
    rows = [('Процессор', 'TG68K (68000), 25 МГц'), ('Плата', 'Karabas Mini G'), ('Память', '4 МБ SRAM: занято 1,3 МБ'),
            ('Видео', '32 МБ SDRAM: занято 2,1 МБ'), ('Диск', '/disk: 16 МБ, свободно 13 МБ')]
    yy = y + 90
    for k, (a, v) in enumerate(rows):
        TK.label(b, x, yy, a + ':', (90, 96, 106))
        TK.label(b, x + 100, yy, v)
        if k == 2:
            O.progress(b, x + 100, yy + 6, 200, 0.33)
            yy += 18
        yy += 24
    return b


def main():
    O.sheet('О6.3, эскиз: страницы «Настроек», вариант B (800×600, 1:1)',
            [('A: язык и клавиатура — галочки раскладок, переключение, поле для проверки', kbd()),
             ('B: дата и время — часы платы по местному времени (по умолчанию): пояс не нужен', time_(utc=False)),
             ('C: часы платы по UTC — пояс выпадающим списком с прокруткой (UTC−12 … UTC+14)', time_(True)),
             ('D: о системе — версии, память, диск (только чтение)', about())],
            ['Слева — боковой список ui (MV_UI_SIDE): значки 16, строки 24 (на эскизе О6.0 были 24 и 36). Кнопок OK / Отмена нет (решение 2026-12-07).',
             'Язык (Русский / English), раскладки, переключение, пояс — сразу, mv_locale_set (пишет locale.cfg). Дата и время — mv_clock_set по «Установить».',
             'Часы платы «по местному» (как у ZX-ядер, esxDOS): Malvina показывает их как есть. «По UTC»: местное = UTC + пояс (без летнего времени).',
             'Поле числа: ▲▼ справа, стрелки клавиатуры и колесо, ввод цифр; за пределами min..max — до края (59 → 00 не переходит).',
             '«Рабочий стол» (фон, секунды и 24 часа в часах сверху) — позже, своей правкой wm.'],
            'o6-settings-pages.png')


def emit_icons(path):
    """the icons of Settings (sdk/apps/settings/sicons.h, committed): 16 of the pages, the logo 48 of «О системе»;
    icon.png beside it: the program's own (MVX2)"""
    import numpy as np

    def words(im):
        a = np.asarray(im.convert('RGBA')).astype(np.int32) >> 4
        return (a[..., 3] << 12) | (a[..., 0] << 8) | (a[..., 1] << 4) | a[..., 2]

    out = ['/* generated by docs/sketches/o6_settings_pages.py --icons (the approved sketch o6-settings-pages.png): do not edit.',
           ' * ARGB4444: the pages\' 16 (' + ', '.join(ic for ic, _ in PAGES) + ', note: «Звук», О7.4), the logo 48. */']
    out.append('static const uint16_t sicon16[%d][16 * 16] = {' % (len(PAGES) + 1))
    import o7_media as M                # О7.4: + «Звук» (sketch o7-media.png F: the player's note), the last
    for im in [O.prog_icon(ic, 16) for ic, _ in PAGES] + [O.DS.to4444(M.note_icon(16, 'wav'))]:
        v = words(im)
        assert v.shape == (16, 16)
        out.append('\t{ ' + ', '.join('0x%04X' % int(x) for x in v.flatten()) + ' },')
    out.append('};')
    v = words(O.DS.to4444(O.DK.small(O.DK.icon('logo'), 48)))
    assert v.shape == (48, 48)
    out.append('static const uint16_t slogo48[48 * 48] = {')
    for r in range(48):
        out.append('\t' + ', '.join('0x%04X' % int(x) for x in v[r]) + ',')
    out.append('};')
    open(path, 'w').write('\n'.join(out) + '\n')
    O.prog_icon('settings', 48).save(os.path.join(os.path.dirname(path), 'icon.png'))


if __name__ == '__main__':
    if len(sys.argv) == 3 and sys.argv[1] == '--icons':
        emit_icons(sys.argv[2])
    else:
        main()
