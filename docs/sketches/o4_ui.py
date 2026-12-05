#!/usr/bin/env python3
"""О4.7 sketch for approval: what the ui library draws that o4-toolkit.png (B) does not show: the keyboard
focus on a button, a check box, a radio button, a tab and a list; a closed drop-down list (normal, focused,
open - its rows are a context menu of correction 50); scroll bars alone (vertical, horizontal). Finish B.

    python3 docs/sketches/o4_ui.py  ->  docs/sketches/o4-ui.png
"""
import os
import sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o4_toolkit as TK  # noqa: E402
import o4_desk as DK     # noqa: E402

HALO = (150, 176, 220)   # the field's focus halo (approved), the same on the others
RAISED = True


def halo(b, x, y, w, h):
    TK.frame(b, x - 2, y - 2, w + 4, h + 4, HALO)


def button_focus(b, x, y, w, text, default=False):
    TK.button(b, x, y, w, text, 'normal', RAISED, default)
    halo(b, x, y, w, 26)


def check_focus(b, x, y, text, on):
    TK.check(b, x, y, text, on)
    halo(b, x, y, 16, 16)


def radio_focus(b, x, y, text, on):
    TK.radio(b, x, y, text, on)
    halo(b, x, y, 16, 16)


def tabs_focus(b, x, y, names, active, w):
    TK.tabs(b, x, y, names, active, RAISED, w=w)
    xx = x
    for k, n in enumerate(names):
        tw = TK.FR.width(TK.R if k != active else TK.B, 13, n) + 24
        if k == active:
            TK.rect(b, xx + 6, y + 22, tw - 12, 2, HALO)   # under the active tab's name
        xx += tw + 2


def dropdown(b, x, y, w, text, state):
    """closed: a button's box (B), the text on the left, the down mark on the right"""
    top, bot, line = (255, 255, 255), (228, 231, 236), TK.LINE
    if state == 'open':
        top, bot, line = (196, 204, 216), (212, 218, 228), (110, 120, 136)
    TK.box(b, x, y, w, 26, top, bot, RAISED)
    TK.frame(b, x, y, w, 26, line)
    TK.label(b, x + 8, y + 18, text)
    TK.FR.put(b, TK.mark('down', TK.TXT), x + w - 22, y + 5)
    if state == 'focus':
        halo(b, x, y, w, 26)


def hscroll(b, x, y, w, pos, size):
    TK.rect(b, x, y, w, 14, (236, 238, 242))
    TK.rect(b, x, y, w, 1, (210, 214, 220))
    DK.gradv(b, x + 2 + pos, y + 3, size, 9, (200, 206, 216), (176, 184, 196))


def shot():
    W, H = 760, 300
    b = np.zeros((H, W, 3), np.int32)
    b[:, :] = TK.PAGE
    TK.label(b, 16, 22, 'Фокус клавиатуры (Tab): голубой ореол, как у поля в фокусе', TK.TXT, TK.B)
    button_focus(b, 16, 40, 110, 'Применить')
    button_focus(b, 140, 40, 110, 'OK', default=True)
    check_focus(b, 280, 45, 'Тени окон', True)
    radio_focus(b, 420, 45, '800 × 600', True)
    tabs_focus(b, 16, 86, ['Общие', 'Экран', 'Звук'], 1, 330)
    TK.listbox(b, 380, 86, 182, 102, ['Диск', 'Терминал', 'Документы', 'Калькулятор'], 1, RAISED, focus=True)
    TK.label(b, 16, 150, 'Список в фокусе — выделение синее, без фокуса — серое.', TK.TXT_OFF)
    TK.label(b, 16, 214, 'Выпадающий список: обычный · в фокусе · открыт (строки — контекстное меню)', TK.TXT, TK.B)
    dropdown(b, 16, 228, 170, '800 × 600', 'normal')
    dropdown(b, 206, 228, 170, '800 × 600', 'focus')
    dropdown(b, 396, 228, 170, '800 × 600', 'open')
    TK.label(b, 600, 22, 'Полосы прокрутки', TK.TXT, TK.B)
    TK.scrollbar(b, 620, 40, 180, 30, 50, RAISED)
    hscroll(b, 600, 240, 150, 40, 60)
    return b


def main():
    s = shot()
    ui = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 14)
    bold = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 17)
    big = Image.fromarray(s.astype(np.uint8)).resize((s.shape[1] * 2, s.shape[0] * 2), Image.NEAREST)
    canvas = Image.new('RGB', (big.width + 20, big.height + 90), (255, 255, 255))
    d = ImageDraw.Draw(canvas)
    d.text((10, 8), 'О4.7, эскиз: библиотека ui — то, чего нет на o4-toolkit.png (отделка B), ×2', font=bold, fill=(0, 0, 0))
    canvas.paste(big, (10, 40))
    d.text((10, big.height + 52), 'Значок «!» диалога-сообщения, кнопки, поля, флажки, список, вкладки — как на утверждённом o4-toolkit.png.', font=ui, fill=(40, 40, 40))
    canvas.save(os.path.join(HERE, 'o4-ui.png'))


if __name__ == '__main__':
    main()
