#!/usr/bin/env python3
"""О18 sketch for approval: Malvina Code (command code / mcode), a joke AI assistant in the terminal, in the
manner of Claude Code. Offline: canned answers (some by key words), a spinner with changing verbs and a counter;
later the answers from karabas.uk (a bigger, smarter set on the server). The terminal's real grid and palette
(o9_mc.py): 80 x 25, Malvina Mono 13, ANSI 0-15 only; only characters the Malvina Mono font has (no quadrants,
no rounded corners: the spinner is  · • * +  and the bow is drawn with ▀ ▄ █).

    python3 docs/sketches/o18_mcode.py  ->  docs/sketches/o18-mcode.png
"""
import os
from PIL import Image, ImageDraw
from o9_mc import Scr, label, UI, HERE

ACC = 12        # accent: Malvina's blue hair (bright blue)
BOW = 13        # the bow: bright magenta
DIM = 8         # dark grey: hints, rules
TXT = 7
USR = 15

# the bow (Malvina's big bow), 7 x 3 cells
BOWART = ['██▄   ▄██',
          '█████████',
          '██▀   ▀██']
KNOT = 5        # the knot in the middle: magenta


def shell(s, y, cmd):
    s.put(0, y, '/disk> ', ACC, 0, True)
    s.put(7, y, cmd, TXT, 0)


def banner(s, y):
    w = 60
    s.box(0, y, w, 7, DIM, 0, double=False)
    for i, t in enumerate(BOWART):
        s.put(1, y + 2 + i, t, BOW, 0)
    s.put(5, y + 3, '█', KNOT, 0)
    s.put(11, y + 1, 'Malvina Code', USR, 0, True)
    s.put(24, y + 1, 'v0.1 · ИИ на 68000', DIM, 0)
    s.put(11, y + 2, 'Модель: Буратино-68k (контекст 64 КБ, мозгов 0)', TXT, 0)
    s.put(11, y + 3, 'Папка:  /disk', TXT, 0)
    s.put(11, y + 4, 'Работает без интернета. И без смысла.', TXT, 0)
    s.put(11, y + 5, '/help — справка, /exit или Ctrl+C — выход', DIM, 0)
    return y + 7


def tips(s, y):
    s.put(1, y, 'Совет: спросите что угодно. Ответ будет. Правильный — не обещаю.', DIM, 0)
    return y + 2


def prompt_box(s, y, text='', cursor=True, hint='? — справка   Esc — стереть   Ctrl+C — выход'):
    s.put(0, y, '─' * 80, DIM, 0)
    s.put(0, y + 1, '> ', USR, 0, True)
    s.put(2, y + 1, text, USR, 0)
    s.put(0, y + 2, '─' * 80, DIM, 0)
    s.put(1, y + 3, hint, DIM, 0)
    if cursor:
        s.cur = (2 + len(text), y + 1)


def asked(s, y, text):
    s.put(0, y, '> ', DIM, 0, True)
    s.put(2, y, text, DIM, 0)
    return y + 2


def answer(s, y, lines, fg=TXT):
    s.put(0, y, '•', ACC, 0, True)
    for i, t in enumerate(lines):
        s.put(2, y + i, t, fg, 0)
    return y + len(lines)


def start():
    s = Scr(80, 25)
    shell(s, 0, 'code')
    y = banner(s, 2)
    y = tips(s, y + 1)
    prompt_box(s, 21)
    return s


def think():
    s = Scr(80, 25)
    shell(s, 0, 'code')
    y = banner(s, 2)
    y = asked(s, y + 1, 'напиши мне операционную систему')
    s.put(0, y, '*', BOW, 0, True)
    s.put(2, y, 'Считаю на DIVU…', BOW, 0)
    s.put(18, y, '(4 с · ↓ 312 токенов · Esc — прервать)', DIM, 0)
    s.put(2, y + 2, 'кадры спиннера:  ·  •  *  +  *  •   (смена 5 раз в секунду)', DIM, 0)
    s.put(2, y + 3, 'глаголы: «Обдумываю», «Жду SDRAM», «Советуюсь с Карабасом», «Полирую', DIM, 0)
    s.put(2, y + 4, 'золотой ключик», «Считаю на DIVU», «Ищу смысл в ПЗУ»… меняются раз в 2 с', DIM, 0)
    prompt_box(s, 21, cursor=False, hint='думаю… Esc — прервать')
    return s


def reply():
    s = Scr(80, 25)
    shell(s, 0, 'code')
    y = banner(s, 2)
    y = asked(s, y + 1, 'напиши мне операционную систему')
    y = answer(s, y, ['Готово! Она уже запущена: вы в ней сидите. Malvina OS, 68000, 16 окон,',
                      'Бейсик и Lua. Пожалуйста, не благодарите — у меня нет на это токенов.'])
    s.put(2, y + 1, '(придумано за 4,2 с · 312 токенов · $0.00)', DIM, 0)
    prompt_box(s, 21)
    return s


def tool():
    s = Scr(80, 25)
    shell(s, 0, 'code')
    y = 2
    y = asked(s, y, 'почини баг в ядре')
    s.put(0, y, '•', 2, 0, True)
    s.put(2, y, 'Read', USR, 0, True)
    s.put(6, y, '(/System/kernel.mvx)', TXT, 0)
    s.put(2, y + 1, '└ Прочитано 41 220 байт. Всё понятно. Ничего не понятно.', DIM, 0)
    y += 3
    s.put(0, y, '•', 2, 0, True)
    s.put(2, y, 'Update', USR, 0, True)
    s.put(8, y, '(task.c)', TXT, 0)
    s.put(2, y + 1, '└ +1 −1 строка', DIM, 0)
    s.put(4, y + 2, '  41 ', DIM, 0)
    s.put(9, y + 2, '-   if (bug) crash();', 1, 0)
    s.put(4, y + 3, '  41 ', DIM, 0)
    s.put(9, y + 3, '+   if (bug) crash(); /* TODO: не падать */', 2, 0)
    y += 5
    y = answer(s, y, ['Баг исправлен: теперь он задокументирован. Это почти одно и то же.',
                      '(файлы не тронуты — я только делаю вид)'])
    prompt_box(s, 21)
    return s


def help_scr():
    s = Scr(80, 25)
    shell(s, 0, 'code')
    y = asked(s, 2, '/help')
    H = [('/help', 'эта справка'),
         ('/clear', 'забыть разговор (я и так всё забываю)'),
         ('/cost', 'сколько стоил разговор'),
         ('/model', 'выбрать модель: Буратино-68k, Мальвина-Pro, Артемон-Turbo'),
         ('/online', 'спрашивать у karabas.uk (заготовки посвежее), /offline — обратно'),
         ('/about', 'кто я такой'),
         ('/exit', 'выход (и Ctrl+C, и Ctrl+D)')]
    for i, (k, t) in enumerate(H):
        s.put(2, y + i, k, ACC, 0, True)
        s.put(11, y + i, t, TXT, 0)
    y += len(H) + 1
    y = asked(s, y, '/cost')
    y = answer(s, y, ['Всего: $0.00. Токенов: 1 047. Золотых: 5 (закопаны на Поле Чудес).'])
    prompt_box(s, 21)
    return s


def online():
    s = Scr(80, 25)
    shell(s, 0, 'code --online')
    y = asked(s, 2, 'какая сегодня погода?')
    y = answer(s, y, ['В Стране Дураков — солнечно, +23. За окном не видно: у меня нет окон,',
                      'только 16 аппаратных.'])
    s.put(2, y + 1, '(karabas.uk · 1,8 с)', DIM, 0)
    y += 3
    y = asked(s, y, 'а ты кто?')
    y = answer(s, y, ['Я Malvina Code. Мой папа — 68000, мама — Spartan-6.'])
    s.put(2, y + 1, '(сеть молчит — ответил сам)', DIM, 0)
    prompt_box(s, 21, hint='онлайн: karabas.uk   /offline — без сети   Ctrl+C — выход')
    return s


def main():
    tiles = [
        label(start().image(), 'C1 · запуск: code (или mcode)', 'рамка с бантом, модель, папка; внизу строка ввода между линиями'),
        label(think().image(), 'C2 · «думает»', 'спиннер · • * +, глагол меняется, счётчик секунд и «токенов»; 2–5 с'),
        label(reply().image(), 'C3 · ответ', 'заготовка (часть — по ключевым словам), под ней время и «стоимость»'),
        label(tool().image(), 'C4 · «работа с файлами» (шутка)', 'иногда вместо ответа — показной Read / Update с diff; файлы не трогает'),
        label(help_scr().image(), 'C5 · /help и /cost', 'команды со слешем; ru / en по языку системы'),
        label(online().image(), 'C6 · --online (позже, О18.2)', 'спиннер «Спрашиваю karabas.uk…»; ответ с сервера, сеть молчит — своя заготовка'),
    ]
    W = 2 * tiles[0].width + 30
    H = 3 * (tiles[0].height + 20) + 50
    sheet = Image.new('RGB', (W, H), (0xFF, 0xFF, 0xFF))
    d = ImageDraw.Draw(sheet)
    d.text((10, 8), 'О18 · Malvina Code — шуточный ИИ-помощник в терминале (команда code / mcode)',
           font=UI, fill=(0x1E, 0x22, 0x28))
    for i, t in enumerate(tiles):
        sheet.paste(t, (10 + (i % 2) * (t.width + 10), 40 + (i // 2) * (t.height + 20)))
    sheet.save(os.path.join(HERE, 'o18-mcode.png'), optimize=True)
    print('o18-mcode.png', sheet.size)


if __name__ == '__main__':
    main()
