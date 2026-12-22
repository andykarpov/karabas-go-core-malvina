#!/usr/bin/env python3
"""О37 sketch for approval: «Норка» (Burrow), a Gopher and Gemini browser: a Gopher menu, a Gemini page, a text with the
search question, the start page with bookmarks, the warnings (a server's certificate changed, no connection). The desktop,
the top bar and the window's colours taken from the emulator's frames.
    python3 docs/sketches/o37_burrow.py  ->  docs/sketches/o37-burrow.png"""
import os
from PIL import Image, ImageDraw, ImageFont
import o4_frame as FR

HERE = os.path.dirname(os.path.abspath(__file__))
REF = os.path.join(HERE, '../../sdk/tests')
L = '/usr/share/fonts/truetype/liberation/'
R = ImageFont.truetype(FR.REG, 13)
R12 = ImageFont.truetype(FR.REG, 12)
B = ImageFont.truetype(FR.BOLD, 13)
B16 = ImageFont.truetype(FR.BOLD, 18)
B14 = ImageFont.truetype(FR.BOLD, 15)
M = ImageFont.truetype(L + 'LiberationMono-Regular.ttf', 13)
MB = ImageFont.truetype(L + 'LiberationMono-Bold.ttf', 13)
CAP = ImageFont.truetype(FR.BOLD, 20)
TXT, DIM, WHITE, LINE = (30, 34, 40), (100, 106, 116), (255, 255, 255), (170, 176, 186)
LINK = (40, 80, 160)
BASE = Image.open(os.path.join(REF, 'o24cat/ref/o1.png')).convert('RGB')
BAR = BASE.getpixel((400, 55))
BTN = BASE.getpixel((600, 124))
PAGE = BASE.getpixel((300, 450))
SEL = (214, 226, 244)
X, Y, W, H = 30, 34, 740, 540             # the window


def screen(title):
    im = BASE.copy()
    d = ImageDraw.Draw(im)
    d.rectangle((0, 24, 800, 600), fill=BASE.getpixel((5, 300)))      # the desktop, no Catalogue
    top = BASE.getpixel((300, 5))
    d.rectangle((30, 0, 680, 23), fill=top)
    d.rectangle((733, 0, 800, 23), fill=top)            # the reference's clock is masked: a time of its own
    d.text((762, 4), '10:42', font=R, fill=TXT)
    x = 40
    for k, s in enumerate(['Норка', 'Файл', 'Правка', 'Вид', 'Закладки', 'Справка']):
        f = B if k == 0 else R
        d.text((x, 4), s, font=f, fill=TXT)
        x += d.textlength(s, font=f) + 18
    d.rectangle((X + 4, Y + 4, X + W + 4, Y + H + 4), fill=(0, 0, 0))
    im = Image.blend(BASE.copy(), im, 1.0)
    d = ImageDraw.Draw(im, 'RGBA')
    d.rectangle((X + 3, Y + 3, X + W + 5, Y + H + 5), fill=(0, 0, 0, 70))
    d.rectangle((X, Y, X + W, Y + H), fill=PAGE, outline=(60, 70, 90))
    d.rectangle((X + 1, Y + 1, X + W - 1, Y + 24), fill=BAR)
    d.text((X + 9, Y + 5), title, font=B, fill=WHITE)
    for k, g in enumerate(('min', 'max', 'close')):
        im.paste(FR.icon(g, (255, 255, 255)), (X + W - 72 + 24 * k + 4, Y + 5), FR.icon(g, (255, 255, 255)))
    return im, ImageDraw.Draw(im, 'RGBA')


def button(d, x, y, w, s, main=False, h=25):
    d.rounded_rectangle((x, y, x + w, y + h), 3, fill=BTN if main else (250, 250, 250), outline=(60, 80, 120) if main else LINE)
    f = B if main else R
    d.text((x + (w - d.textlength(s, font=f)) / 2, y + (h - 14) / 2), s, font=f, fill=WHITE if main else TXT)


def tool(d, x, y, kind, off=False):
    d.rounded_rectangle((x, y, x + 28, y + 26), 3, fill=(250, 250, 250), outline=LINE)
    c = (170, 176, 186) if off else (50, 56, 66)
    cx, cy = x + 14, y + 13
    if kind in ('back', 'fwd'):
        s = -1 if kind == 'back' else 1
        d.line((cx - 6 * s, cy, cx + 6 * s, cy), fill=c, width=2)
        d.line((cx + 6 * s, cy, cx + 1 * s, cy - 5), fill=c, width=2)
        d.line((cx + 6 * s, cy, cx + 1 * s, cy + 5), fill=c, width=2)
    elif kind == 'reload':
        d.arc((cx - 7, cy - 7, cx + 7, cy + 7), 300, 240, fill=c, width=2)
        d.polygon([(cx + 3, cy - 10), (cx + 8, cy - 6), (cx + 2, cy - 3)], fill=c)
    elif kind == 'home':
        d.polygon([(cx, cy - 8), (cx - 8, cy), (cx + 8, cy)], outline=c, fill=None, width=2)
        d.rectangle((cx - 5, cy, cx + 5, cy + 7), outline=c, width=2)
    elif kind == 'star':
        import math
        pts = [(cx + (8 if i % 2 == 0 else 3.5) * math.sin(i * math.pi / 5), cy - (8 if i % 2 == 0 else 3.5) * math.cos(i * math.pi / 5)) for i in range(10)]
        d.polygon(pts, fill=(240, 180, 40), outline=(190, 130, 20))


def chrome(d, url, status, proto):
    ty = Y + 32
    for k, kind in enumerate(('back', 'fwd', 'reload', 'home')):
        tool(d, X + 10 + 32 * k, ty, kind, off=kind == 'fwd')
    ax = X + 10 + 32 * 4 + 6
    d.rectangle((ax, ty, X + W - 48, ty + 26), fill=WHITE, outline=LINE)
    bw = d.textlength(proto, font=R12) + 12
    d.rounded_rectangle((ax + 5, ty + 5, ax + 5 + bw, ty + 21), 3, fill=(232, 238, 248), outline=(150, 168, 200))
    d.text((ax + 11, ty + 6), proto, font=R12, fill=(60, 84, 130))
    d.text((ax + bw + 14, ty + 6), url, font=R, fill=TXT)
    tool(d, X + W - 40, ty, 'star')
    d.line((X + 1, ty + 34, X + W - 1, ty + 34), fill=LINE)
    d.rectangle((X + 1, Y + H - 22, X + W - 1, Y + H - 1), fill=(236, 238, 242))
    d.line((X + 1, Y + H - 23, X + W - 1, Y + H - 23), fill=LINE)
    d.text((X + 10, Y + H - 18), status, font=R12, fill=DIM)
    return ty + 35, Y + H - 23              # the page's top and bottom


def page(d, top, bot):
    d.rectangle((X + 1, top, X + W - 1, bot - 1), fill=WHITE)
    d.rectangle((X + W - 14, top + 1, X + W - 3, bot - 2), fill=(236, 238, 242))
    d.rectangle((X + W - 12, top + 3, X + W - 5, top + 120), fill=(190, 196, 206))


def ico(d, x, y, kind):
    """a Gopher item's sign, 16 x 16"""
    if kind == '1':                         # a menu: a folder
        d.rectangle((x + 1, y + 4, x + 15, y + 14), fill=(244, 196, 80), outline=(180, 130, 30))
        d.rectangle((x + 1, y + 2, x + 7, y + 5), fill=(244, 196, 80), outline=(180, 130, 30))
    elif kind == '0':                       # a text
        d.rectangle((x + 3, y + 1, x + 13, y + 15), fill=WHITE, outline=(120, 128, 140))
        for k in range(4):
            d.line((x + 5, y + 4 + 3 * k, x + 11, y + 4 + 3 * k), fill=(150, 156, 166))
    elif kind == '7':                       # a search
        d.ellipse((x + 2, y + 2, x + 11, y + 11), outline=(60, 84, 130), width=2)
        d.line((x + 10, y + 10, x + 14, y + 14), fill=(60, 84, 130), width=3)
    elif kind == 'I':                       # a picture
        d.rectangle((x + 1, y + 3, x + 15, y + 13), fill=(200, 226, 246), outline=(90, 120, 160))
        d.polygon([(x + 2, y + 12), (x + 7, y + 6), (x + 11, y + 12)], fill=(80, 150, 90))
    elif kind == '9':                       # a file to save
        d.rectangle((x + 2, y + 9, x + 14, y + 14), outline=(90, 96, 106), width=2)
        d.line((x + 8, y + 1, x + 8, y + 10), fill=(60, 84, 130), width=2)
        d.polygon([(x + 4, y + 6), (x + 12, y + 6), (x + 8, y + 11)], fill=(60, 84, 130))
    elif kind == 'h':                       # out of Gopher: the web
        d.ellipse((x + 1, y + 1, x + 15, y + 15), outline=(60, 120, 90), width=2)
        d.line((x + 1, y + 8, x + 15, y + 8), fill=(60, 120, 90))
        d.ellipse((x + 5, y + 1, x + 11, y + 15), outline=(60, 120, 90))
    elif kind == '=>':                      # a Gemini link
        d.line((x + 2, y + 8, x + 12, y + 8), fill=LINK, width=2)
        d.polygon([(x + 9, y + 4), (x + 14, y + 8), (x + 9, y + 12)], fill=LINK)


def gopher_menu():
    im, d = screen('Норка — gopher.example.org')
    top, bot = chrome(d, 'gopher.example.org/1/', 'Gopher · меню, 19 строк · 2,4 КБ', 'gopher')
    page(d, top, bot)
    rows = [('i', '  ___________________________________________'), ('i', ' |                                           |'),
            ('i', ' |   Добро пожаловать на gopher.example.org  |'), ('i', ' |___________________________________________|'),
            ('i', ''), ('1', 'О сервере и его владельце'), ('0', 'Новости: что изменилось на этой неделе'),
            ('1', 'Архив файлов для ретрокомпьютеров'), ('7', 'Поиск по всему Gopher (Veronica-2)'),
            ('i', ''), ('i', 'Картинки и файлы:'), ('I', 'Фото: плата Karabas Mini G (JPEG, 84 КБ)'),
            ('9', 'malvina-demo.zip (1,2 МБ)'), ('h', 'Сайт проекта в вебе'), ('i', ''),
            ('1', 'Другие серверы Gopher'), ('0', 'Как устроен Gopher: RFC 1436, коротко')]
    y = top + 10
    for k, (t, s) in enumerate(rows):
        if k == 6:
            d.rectangle((X + 2, y - 3, X + W - 16, y + 17), fill=SEL)
        if t != 'i':
            ico(d, X + 14, y, t)
        d.text((X + 40, y), s, font=M, fill=DIM if t == 'i' else LINK)
        y += 20
    note(d, X + 380, top + 330, ['Меню — моноширинным шрифтом:', 'рисунки из букв (i) не ломаются.',
                                 'Слева — знак типа: папка, текст,', 'поиск, картинка, файл, веб.',
                                 'Enter / щелчок — открыть,', 'Backspace / Alt+← — назад.'])
    return im


def gemini_page():
    im, d = screen('Норка — Project Gemini')
    top, bot = chrome(d, 'geminiprotocol.net/', 'Gemini · TLS, сертификат знаком с 22.12.2026 · 3,1 КБ', 'gemini')
    page(d, top, bot)
    x, y = X + 24, top + 14
    d.text((x, y), 'Project Gemini', font=B16, fill=TXT); y += 34
    for s in ['Gemini — новый протокол сети, проще веба и строже Gopher. Страницы', 'пишутся простой разметкой gemtext: заголовки, абзацы, списки, цитаты',
              'и ссылки — каждая отдельной строкой.']:
        d.text((x, y), s, font=R, fill=TXT); y += 19
    y += 10
    d.text((x, y), 'Что почитать', font=B14, fill=TXT); y += 28
    for s in ['Обзор протокола', 'Частые вопросы', 'Программы для Gemini', 'gemini://другой.сервер/ — чужой сервер']:
        ico(d, x, y + 1, '=>')
        d.text((x + 24, y), s, font=R, fill=LINK); y += 22
    y += 8
    d.text((x, y), 'Список', font=B14, fill=TXT); y += 26
    for s in ['пункт списка с точкой', 'второй пункт']:
        d.text((x + 6, y), '•', font=R, fill=DIM); d.text((x + 20, y), s, font=R, fill=TXT); y += 19
    y += 8
    d.rectangle((x, y, x + 3, y + 36), fill=(190, 196, 206))
    d.text((x + 12, y), 'Цитата: строка, начатая с «>»,', font=R, fill=DIM)
    d.text((x + 12, y + 19), 'видна так.', font=R, fill=DIM); y += 50
    d.rectangle((x, y, X + W - 40, y + 64), fill=(244, 245, 247), outline=(220, 224, 230))
    for k, s in enumerate(['$ ping karabas.uk', '64 bytes: time=21 ms', '(блок ``` — моноширинный, без переноса)']):
        d.text((x + 10, y + 6 + 19 * k), s, font=M, fill=TXT)
    note(d, X + 470, top + 70, ['Текст — пропорциональным', 'шрифтом, с переносом по', 'ширине окна. Ссылки — свои',
                                'строки со стрелкой.'])
    return im


def text_search():
    im, d = screen('Норка — Новости')
    top, bot = chrome(d, 'gopher.example.org/0/news.txt', 'Gopher · текст, 212 строк · 9,8 КБ', 'gopher')
    page(d, top, bot)
    lines = ['НОВОСТИ СЕРВЕРА', '===============', '', '2026-12-20  Добавлен архив файлов для Karabas Mini G:',
             '            ядра, образы дисков, документация.', '', '2026-12-14  Поиск теперь знает и про Gemini.', '',
             '2026-12-02  Сервер переехал. Если закладка не открывается,', '            откройте её заново с главного меню.']
    y = top + 12
    for s in lines:
        d.text((X + 16, y), s, font=M, fill=TXT); y += 19
    # the search question over it (Gopher type 7, Gemini status 10)
    d.rectangle((X + 1, top, X + W - 1, bot), fill=(0, 0, 0, 40))
    w, h = 420, 150
    x, y = (800 - w) // 2, top + 150
    d.rectangle((x + 4, y + 4, x + w + 4, y + h + 4), fill=(0, 0, 0, 60))
    d.rectangle((x, y, x + w, y + h), fill=PAGE, outline=(60, 70, 90))
    d.rectangle((x + 1, y + 1, x + w - 1, y + 24), fill=BAR)
    d.text((x + 9, y + 5), 'Поиск — Veronica-2', font=B, fill=WHITE)
    d.text((x + 14, y + 38), 'Что искать:', font=R, fill=TXT)
    d.rectangle((x + 14, y + 58, x + w - 14, y + 84), fill=WHITE, outline=(60, 90, 140))
    d.text((x + 20, y + 63), 'karabas', font=R, fill=TXT)
    d.line((x + 20 + d.textlength('karabas', font=R) + 1, y + 62, x + 20 + d.textlength('karabas', font=R) + 1, y + 80), fill=TXT)
    button(d, x + w - 14 - 100 - 8 - 90, y + h - 38, 90, 'Отмена')
    button(d, x + w - 14 - 100, y + h - 38, 100, 'Найти', True)
    note(d, X + 40, top + 340, ['Тексты Gopher (тип 0) — моноширинным, как есть.', 'Поиск (Gopher тип 7, вопрос Gemini 10) — окно',
                                'с полем; вопрос-пароль Gemini (11) — точками.'])
    return im


def start():
    im, d = screen('Норка')
    top, bot = chrome(d, '', 'Начало · 7 закладок', 'начало')
    page(d, top, bot)
    x, y = X + 24, top + 16
    d.text((x, y), 'Закладки', font=B16, fill=TXT); y += 36
    marks = [('gopher', 'Floodgap — главный сервер Gopher', 'gopher.floodgap.com'),
             ('gopher', 'Поиск Veronica-2', 'gopher.floodgap.com/7/v2/vs'),
             ('gemini', 'Project Gemini', 'geminiprotocol.net'),
             ('gemini', 'Поиск Kennedy', 'kennedy.gemi.dev'),
             ('gopher', 'SDF — сообщество с 1987 года', 'sdf.org'),
             ('gemini', 'Новости: Antenna', 'warmedal.se/~antenna'),
             ('gopher', 'Karabas (пример своего сервера)', 'gopher.example.org')]
    for k, (p, name, u) in enumerate(marks):
        if k == 2:
            d.rectangle((x - 8, y - 4, X + W - 30, y + 36), fill=SEL)
        bw = d.textlength(p, font=R12) + 10
        d.rounded_rectangle((x, y + 2, x + bw, y + 17), 3, fill=(232, 238, 248) if p == 'gopher' else (236, 246, 236),
                            outline=(150, 168, 200) if p == 'gopher' else (130, 180, 140))
        d.text((x + 5, y + 3), p, font=R12, fill=(60, 84, 130) if p == 'gopher' else (50, 120, 70))
        d.text((x + 70, y), name, font=B, fill=LINK)
        d.text((x + 70, y + 18), u, font=R12, fill=DIM)
        y += 44
    note(d, X + 440, top + 60, ['Начальная страница — закладки.', 'Звезда у адреса — добавить или', 'убрать; «Закладки» в меню —',
                                'список, правка, порядок.', 'Хранятся на SD2:', 'malvina/Settings/burrow.cfg.'])
    return im


def warn():
    im, d = screen('Норка — Project Gemini')
    top, bot = chrome(d, 'geminiprotocol.net/', 'Gemini · сертификат не совпал', 'gemini')
    page(d, top, bot)
    x, y = X + 40, top + 40
    d.ellipse((x, y, x + 40, y + 40), fill=(230, 150, 40))
    d.text((x + 15, y + 6), '!', font=B16, fill=WHITE)
    tx = x + 60
    d.text((tx, y), 'Сертификат сервера изменился', font=B14, fill=TXT); y += 30
    for s in ['geminiprotocol.net раньше показывал другой сертификат', '(знаком с 22.12.2026, до 2027 года). Так бывает, когда сервер',
              'сменил его сам, — но так же выглядит и подмена по дороге.', '',
              'Было:   3F:A2:91:0C:…:7E', 'Стало:  B8:14:5D:E2:…:09']:
        d.text((tx, y), s, font=M if s.startswith(('Было', 'Стало')) else R, fill=TXT); y += 20
    y += 14
    button(d, tx, y, 150, 'Не открывать', True)
    button(d, tx + 160, y, 220, 'Доверять новому сертификату')
    # no connection, below
    y += 70
    d.line((X + 20, y, X + W - 30, y), fill=LINE); y += 24
    d.ellipse((x, y, x + 40, y + 40), fill=(160, 166, 176))
    d.text((x + 13, y + 6), '×', font=B16, fill=WHITE)
    d.text((tx, y), 'Страница не открылась: нет связи', font=B14, fill=TXT); y += 30
    d.text((tx, y), 'Сеть не подключена: проверьте ZiFi32 и сеть в «Настройках».', font=R, fill=TXT); y += 34
    button(d, tx, y, 120, 'Повторить', True)
    note(d, X + 440, top + 380, ['Gemini: сертификат запоминается', 'при первом заходе (TOFU), хранится', 'на SD2; сменился — вопрос.',
                                 'Ошибки — страницей в окне,', 'не окном поверх.'])
    return im


def note(d, x, y, lines):
    w = max(d.textlength(s, font=R12) for s in lines) + 20
    d.rounded_rectangle((x, y, x + w, y + 10 + 17 * len(lines)), 6, fill=(255, 250, 214, 235), outline=(200, 170, 60))
    for k, s in enumerate(lines):
        d.text((x + 10, y + 6 + 17 * k), s, font=R12, fill=(90, 70, 20))


def main():
    panels = [('1. Меню Gopher', gopher_menu()), ('2. Страница Gemini', gemini_page()), ('3. Текст и вопрос поиска', text_search()),
              ('4. Начало: закладки', start()), ('5. Чужой сертификат, нет связи', warn())]
    sheet = Image.new('RGB', (1640, 3 * 650 + 20), (250, 250, 250))
    d = ImageDraw.Draw(sheet)
    for k, (cap, im) in enumerate(panels):
        x, y = 20 + (k % 2) * 810, 20 + (k // 2) * 650
        d.text((x, y), cap, font=CAP, fill=TXT)
        sheet.paste(im, (x, y + 32))
    x, y = 830, 20 + 2 * 650
    d.text((x, y), 'Что под ним', font=CAP, fill=TXT)
    for k, s in enumerate(['«Норка» (Burrow) — Gopher и Gemini в одной программе.', '',
                           'Gopher: mv_net_fetch("gopher://…") уже есть (ZiFi32).', 'Gemini: свои сокеты + tls.lib (BearSSL); сертификат —',
                           'по первому заходу (TOFU), список на SD2.', '', 'Картинки (тип I, g; ссылки на .png/.jpg) — в том же',
                           'окне, по размеру окна; файлы (тип 9) — «Сохранить',
                           'как…» в «Документы» на SD2.', '', 'Ссылка на веб (h, URL:) — пока «откроется в будущем',
                           'браузере HTTP»; адрес можно скопировать.', '', 'История: назад / вперёд, Alt+← / Alt+→; F5 — заново;',
                           'Ctrl+L — к строке адреса; Ctrl+D — закладка.']):
        d.text((x, y + 40 + 22 * k), s, font=ImageFont.truetype(FR.REG, 16), fill=TXT)
    sheet.save(os.path.join(HERE, 'o37-burrow.png'))


if __name__ == '__main__':
    main()
