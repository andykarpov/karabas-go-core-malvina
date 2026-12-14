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


def emit_c(path):
    """the ui's colours (RGB888) and marks (A4, the left pixel in the high nibble): o4-toolkit.png B, o4-ui.png"""
    cols = [('PAGE', TK.PAGE), ('TEXT', TK.TXT), ('OFF', TK.TXT_OFF), ('LINE', TK.LINE), ('FIELD', TK.FIELD),
            ('ACC', TK.ACC), ('ACC_L', TK.ACC_L), ('HALO', HALO), ('SEL', (170, 196, 236)), ('WHITE', (255, 255, 255)),
            ('OFF_BG', (240, 241, 243)), ('OFF_LINE', (200, 204, 210)), ('OFF_BOT', (236, 237, 239)),
            ('BT_TOP', (255, 255, 255)), ('BT_BOT', (228, 231, 236)),
            ('HV_TOP', (252, 253, 255)), ('HV_BOT', (226, 233, 244)),
            ('PR_TOP', (196, 204, 216)), ('PR_BOT', (212, 218, 228)), ('PR_LINE', (110, 120, 136)),
            ('DF_LINE', (36, 56, 92)), ('DF_HV_TOP', (104, 136, 190)), ('DF_HV_BOT', (70, 102, 156)),
            ('DF_PR_TOP', (44, 70, 112)), ('DF_PR_BOT', (56, 84, 130)), ('CHECK_OFF', (176, 184, 196)),
            ('TRACK', (236, 238, 242)), ('TRACK_EDGE', (210, 214, 220)), ('THUMB_TOP', (200, 206, 216)), ('THUMB_BOT', (176, 184, 196)),
            ('LIST_GREY', (210, 216, 226)), ('TAB_TOP', (240, 242, 245)), ('TAB_BOT', (224, 228, 234)),
            ('TAB_LINE', (190, 196, 206)), ('TAB_TEXT', (70, 76, 86)), ('ALERT', (230, 160, 40)), ('ARROW', (90, 98, 110)),
            ('GRID_SEL', (206, 218, 238)),   # О6 (o6-launch.png B, o6-files.png): a grid's selected icon
            ('HEAD_TOP', (250, 251, 252)), ('HEAD_TEXT', (60, 66, 74)), ('CELL', (90, 96, 106)),   # a table's header, its other columns
            ('SIDE', (232, 235, 240)), ('SIDE_HEAD', (110, 116, 126)), ('SIDE_SUB_SEL', (210, 220, 236)),   # the side list (o6-files.png A)
            ('TIP', (250, 250, 220)), ('TIP_TEXT', (30, 34, 40)), ('TIP_LINE', (120, 128, 140)),   # a cut name's tooltip (as the Dock's)
            ('GROOVE', (200, 205, 212)), ('KNOB_LINE', (120, 128, 140))]   # О7 (o7-media.png): the slider's groove, its knob's ring
    out = ['/* generated by docs/sketches/o4_ui.py --c sdk/os/ui/look.h (the approved sketches o4-toolkit.png B, o4-ui.png): do not edit.',
           ' * Marks A4, a row (n + 1) / 2 bytes, the left pixel in the high nibble. */']
    for k, c in cols:
        out.append('#define UI_%s 0xFF%02X%02X%02Xu' % ((k,) + tuple(c)))

    def a4(name, im):
        a = np.asarray(im)[..., 3].astype(np.int32)
        a = (a * 15 + 127) // 255
        n = a.shape[0]
        a = np.pad(a, ((0, 0), (0, n & 1)))
        b = [int(a[j, i]) << 4 | int(a[j, i + 1]) for j in range(n) for i in range(0, a.shape[1], 2)]
        rb = a.shape[1] // 2
        out.append('#define UI_%s_N %d' % (name.upper(), n))
        out.append('static const uint8_t ui_%s[%d * %d] = {' % (name, n, rb))
        for j in range(n):
            out.append('\t' + ', '.join('0x%02X' % v for v in b[j * rb:(j + 1) * rb]) + ',')
        out.append('};')
    W = (255, 255, 255)
    for k in ('check', 'dot', 'ring', 'disc', 'down'):
        a4(k, TK.mark(k, W))
    a4('alert', TK.mark('disc', W, 16).resize((28, 28), Image.LANCZOS))
    import o4_scroll as SC   # the scroll bars' arrows (o4-scroll.png B)
    for k in ('up', 'down', 'left', 'right'):
        a4('ar_' + k, SC.tri(k, W))
    for k in ('up', 'down'):                 # a table's sorted column (o6-files.png A): the mark at 12
        a4('sort_' + k, TK.mark(k, W).resize((12, 12), Image.LANCZOS))
    import o7_media as OM    # О7 (o7-media.png, OS-API 63): the buttons' transport signs, the slider's knob
    for k in ('play', 'pause', 'stop', 'prev', 'next', 'spk', 'spk0'):
        a4('tr_' + k, OM.glyph(k, (255, 255, 255)))
    for k, fill, ring in (('knob', 255, 0), ('knob_ring', 0, 255)):
        im = Image.new('RGBA', (112, 112), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        if fill:
            d.ellipse((4, 4, 108, 108), fill=(255, 255, 255, 255))
        else:
            d.ellipse((4, 4, 108, 108), outline=(255, 255, 255, 255), width=8)
        a4(k, im.resize((14, 14), Image.LANCZOS))
    for k in ('rew', 'ff'):                  # OS-API 81 (Н3.3): 10 s back / forward, after the knob's
        a4('tr_' + k, OM.glyph(k, (255, 255, 255)))
    open(path, 'w').write('\n'.join(out) + '\n')


def main():
    if len(sys.argv) == 3 and sys.argv[1] == '--c':
        emit_c(sys.argv[2])
        return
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
