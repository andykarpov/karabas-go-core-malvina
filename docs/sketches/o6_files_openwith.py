#!/usr/bin/env python3
"""О6.2, OS-API 61 р: «Выбрать по умолчанию…» — which program opens a type (user, 2026-12-07). Writes
o6-files-openwith.png. Uses o6_desk.py's drawing."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import o6_desk as O  # noqa: E402

TK, FR, DS, CU = O.TK, O.FR, O.DS, O.CU


def plist(b, x, y, w, h, rows, sel):
    """MV_UI_LIST with 16-px icons (one column, no header)"""
    TK.rect(b, x, y, w, h, O.WHITE)
    yy = y + 1
    for k, (kind, text, note) in enumerate(rows):
        if k == sel:
            TK.rect(b, x + 1, yy, w - 2, 20, O.ACC)
        tc = O.WHITE if k == sel else O.TXT
        DS.put(b, O.prog_icon(kind, 16), x + 6, yy + 2)
        TK.label(b, x + 28, yy + 15, text, tc)
        if note:
            nw = FR.width(O.R, 13, note)
            TK.label(b, x + w - 10 - nw, yy + 15, note, (220, 226, 236) if k == sel else O.OFF)
        yy += 20
    TK.frame(b, x, y, w, h, O.LINE, cut=False)


def chooser(b, ext, rows, sel, always):
    aw, ah = 400, 262
    cx, cy = O.dialog(b, 'Чем открыть', aw, ah)
    TK.label(b, cx + 16, cy + 24, 'Чем открыть «readme.txt»:' if ext == 'txt' else 'Чем открыть «hello.lua»:')
    plist(b, cx + 16, cy + 34, aw - 34, 104, rows, sel)
    TK.check(b, cx + 16, cy + 150, 'Всегда открывать файлы .%s так' % ext, always)
    TK.button(b, cx - 1 + aw - 14 - 120, cy - 25 + ah - 40, 120, 'Открыть', 'normal', True, default=True)
    TK.button(b, cx - 1 + aw - 14 - 120 - 10 - 100, cy - 25 + ah - 40, 100, 'Отмена', 'normal', True)


def cell(kind):
    b, _ = O.files_a()
    if kind == 'a':
        chooser(b, 'txt', [('docs', 'Блокнот', 'открыть'), ('term', 'Терминал', 'показать')], 0, True)
    elif kind == 'b':
        chooser(b, 'txt', [('term', 'Терминал', 'показать')], 0, False)
    else:
        chooser(b, 'lua', [('term', 'Терминал', 'запустить'), ('docs', 'Блокнот', 'открыть')], 1, True)
    return b


def main():
    O.sheet('О6.2, эскиз: «Выбрать по умолчанию…» — чем открывать тип (800×600, 1:1)',
            [('A: .txt — Блокнот и Терминал, галочка: запомнить', cell('a')),
             ('B: Блокнота ещё нет — только Терминал (так сейчас)', cell('b')),
             ('C: .lua — по умолчанию запуск в Терминале, выбран Блокнот', cell('c'))],
            ['Открывается из «Открыть с помощью ▸ → Выбрать по умолчанию…». Список — программы, что заявили этот тип; справа — как: открыть / показать / запустить.',
             '«Открыть» — открывает файл выбранной программой; с галочкой — ещё и пишет её в /disk/System/Settings/open.cfg («txt = /disk/Programs/Notepad.mvx»).',
             'Без галочки — только этот раз. Двойной щелчок по строке = «Открыть». Отмена, Esc, закрытие — ничего.',
             'Поле в MVX2 — третья строка после имени и версии (заголовок не меняется, старые программы без неё): «txt md cfg:open lua sh:run» и т. п.',
             'Глаголы: open — программа получает путь (mv_app_open, argv[1]); show / run — «--show путь» / «--run путь» (Терминал: cat / lua, sh). mkmvx2 --opens "…".'],
            'o6-files-openwith.png')


if __name__ == '__main__':
    main()
