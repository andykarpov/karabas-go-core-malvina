#!/usr/bin/env python3
"""О60, the gateway as a ready program: its page on the computer (a sketch before the code). Writes o60-app.png by headless Chrome."""
import os
import shutil
import subprocess
import tempfile

from PIL import Image

H = os.path.dirname(os.path.abspath(__file__))
CSS = '''*{box-sizing:border-box;margin:0}body{font:15px/1.45 "Liberation Sans",Arial,sans-serif;background:#5b6470;color:#1e2228;padding:26px;width:1320px}
.two{display:flex;gap:28px;align-items:flex-start}.col{flex:1}.cap{color:#fff;font-weight:bold;margin:0 0 10px}
.win{background:#f2f4f7;border:1px solid #2c4470;box-shadow:5px 5px 0 #0004}.bar{background:#3c5a8c;color:#fff;font-weight:bold;padding:7px 14px}
.in{padding:22px 24px 20px}.st{display:flex;align-items:center;gap:10px;font-size:19px;font-weight:bold}.dot{width:13px;height:13px;border-radius:50%;background:#4a965a}
.bad .dot{background:#be3c32}.addr{background:#fff;border:1px solid #b8bec8;padding:14px 18px;margin:16px 0 18px}.addr b{font-size:32px;letter-spacing:.5px;display:block;margin:2px 0}
.addr span,.dim{color:#606874}.row{display:flex;gap:12px;padding:11px 0;border-top:1px solid #d5dae2}.row>b{width:118px;flex:none}.ok{color:#33753f}.no{color:#be3c32;font-weight:bold}
.row p+p{margin-top:4px}.foot{display:flex;justify-content:space-between;align-items:center;border-top:1px solid #d5dae2;padding-top:16px;margin-top:2px}
.box{display:inline-block;width:16px;height:16px;border:1px solid #2c4470;background:#fff;vertical-align:-3px;margin-right:8px;text-align:center;line-height:14px;font-size:13px;font-weight:bold;color:#2c4470}
.btn{border:1px solid #b8bec8;background:#fff;padding:6px 16px}a{color:#2c5aa0}'''


def win(state, bad, addr, rows, auto):
    r = ''.join('<div class=row><b>%s</b><div>%s</div></div>' % x for x in rows)
    return ('<div class="win%s"><div class=bar>Шлюз «Норки»</div><div class=in><div class=st><i class=dot></i>%s</div>'
            '<div class=addr><span>Введите в «Норке»: «Вид → Шлюз…»</span><b>%s</b><span>Malvina и этот компьютер должны быть в одной домашней сети.</span></div>%s'
            '<div class=foot><span><i class=box style="font-style:normal">%s</i>Запускать вместе с компьютером</span><span class=btn>Остановить шлюз</span></div></div></div>'
            % (' bad' if bad else '', state, addr, r, '✓' if auto else ''))


A = win('Шлюз работает', 0, '192.168.1.5', [
    ('Браузер', '<p class=ok>Google Chrome найден</p><p class=dim>Страницы — текстом и картинкой.</p>'),
    ('«Норка»', '<p class=ok>Обращалась 2 минуты назад</p>'),
    ('Версия', '<p>1.0 · <a>инструкция</a></p>')], 1)
B = win('Нужен браузер', 1, '192.168.1.5', [
    ('Браузер', '<p class=no>Не найден</p><p>Установите <a>Google Chrome</a> и запустите шлюз снова. Без него страницы — только текстом.</p>'),
    ('«Норка»', '<p>Ещё не обращалась</p><p class=dim>Если «Норка» пишет «Шлюз не отвечает», разрешите шлюзу сеть в брандмауэре.</p>'),
    ('Версия', '<p>1.0 · <a>инструкция</a></p>')], 0)
page = ('<!DOCTYPE html><meta charset=utf-8><style>%s</style><div class=two><div class=col><p class=cap>1. Всё хорошо</p>%s</div><div class=col><p class=cap>2. Чего-то не хватает</p>%s</div></div>' % (CSS, A, B))
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
    with open(d + '/p.html', 'w', encoding='utf-8') as f:
        f.write(page)
    out = os.path.join(H, 'o60-app.png')
    subprocess.run([shutil.which('google-chrome') or 'chromium', '--headless=new', '--disable-gpu', '--hide-scrollbars', '--user-data-dir=' + d + '/u', '--window-size=1320,800', '--screenshot=' + out, 'file://' + d + '/p.html'],
                   check=True, stderr=subprocess.DEVNULL, stdout=subprocess.DEVNULL, timeout=60)
im = Image.open(out).convert('RGB')
bg = im.getpixel((2, im.height - 3))
y = im.height - 1
while y and all(im.getpixel((x, y)) == bg for x in range(0, im.width, 7)):
    y -= 1
im.crop((0, 0, im.width, min(im.height, y + 26))).save(out)
