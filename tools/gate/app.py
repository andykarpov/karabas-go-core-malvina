#!/usr/bin/env python3
"""О60: the gateway as a ready program (app.spec): gate.py with a page of its own on this computer. No window: the page opens
in the browser at the start; a second start only opens it again.

  app.py [--background] [--port N] [--bind 0.0.0.0] [--no-chrome] [--allow-private]

The page (GET /, /page; POST /stop, /auto, /telegram) is for this computer only: a loopback client, a loopback name asked (a site cannot come
by a name of its own), and a word of this run for what changes something."""
import argparse
import hmac
import http.client
import ipaddress
import json
import os
import plistlib
import secrets
import socket
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
import webbrowser

import chrome
import gate
import tg
import tiles                                    # noqa: F401: loaded now, not at the first page

VERSION = '1.1'
PORT, PORTS = 8059, 10                          # the one Burrow adds itself; so many more are tried when it is taken
FROZEN = getattr(sys, 'frozen', False)
DOCS = 'https://github.com/andykarpov/karabas-go-core-malvina/blob/master/tools/gate/README%s.md'
WORD = secrets.token_hex(16)
SEEN = 0                                        # when another computer asked last
MINE = {'127.0.0.1'}

T = {
    'en': {'tg_off': 'Not available: the library Telethon is not here.', 'tg_wait': 'Connecting…', 'tg_key': 'Chats for “Telega” on Malvina. Telegram gives every user a key of their own: take api_id and api_hash at <a href="https://my.telegram.org/apps" target="_blank" rel="noreferrer">my.telegram.org</a>.',
           'tg_phone': 'Your phone number, with the country’s code.', 'tg_code': 'The code came in Telegram on your other device.', 'tg_password': 'Your password of two-step verification.', 'tg_on': 'Signed in', 'l_id': 'api_id', 'l_hash': 'api_hash', 'l_phone': 'Number', 'l_code': 'Code', 'l_password': 'Password',
           'next': 'Next', 'back': 'Back', 'tg_pair': 'The code for Telega:', 'tg_life': 'Good for 5 minutes, for one machine.', 'tg_new': 'A code for Malvina', 'tg_machines': 'Connected machines: %d', 'tg_forget': 'Disconnect Malvina', 'tg_leave': 'Sign out of Telegram',
           'tg_safe': 'The sign-in stays on this computer. Messages go to Malvina unencrypted: only in your home network. This is an unofficial client: it uses the Telegram API.',
           'e_key': 'This key is not right.', 'e_phone': 'Telegram does not know this number.', 'e_code': 'The code is wrong.', 'e_late': 'The code is over: ask for a new one.', 'e_password': 'The password is wrong.', 'e_wait': 'Too many tries. Telegram asks to wait: %s.', 'e_net': 'No connection to Telegram.', 'e_again': 'Once more, please.', 'mins': '%d min', 'hours': '%d h',
           'title': 'The Malvina gateway', 'on': 'The gateway works', 'nob': 'A browser is needed', 'nonet': 'No network', 'type': 'Type it in Burrow (“View → Gateway…”) and in Telega',
           'same': 'Malvina and this computer must be in one home network.', 'more': 'Other addresses of this computer: %s', 'wait': 'Connect this computer to the home network.',
           'br': 'Browser', 'found': '%s found', 'both': 'Pages as text and as a picture.', 'none': 'Not found',
           'get': 'Install <a href="https://www.google.com/chrome/" target="_blank" rel="noreferrer">Google Chrome</a>: the gateway will notice it. Without it pages come as text only.',
           'bu': 'Burrow', 'now': 'Asked just now', 'min': 'Asked %d min ago', 'hour': 'Asked %d h ago', 'never': 'Has not asked yet',
           'wall': 'If Burrow says “The gateway does not answer”, let the gateway through this computer’s firewall.', 'ver': 'Version', 'docs': 'instructions', 'auto': 'Start with the computer',
           'move': 'Move the program to Applications first, then start it from there.', 'fail': 'This did not work.', 'stop': 'Stop the gateway', 'off': 'The gateway is stopped', 'again': 'Start the program again when you need it.'},
    'ru': {'tg_off': 'Недоступно: нет библиотеки Telethon.', 'tg_wait': 'Подключается…', 'tg_key': 'Чаты для «Телеги» на Malvina. Telegram даёт каждому свой ключ: возьмите api_id и api_hash на <a href="https://my.telegram.org/apps" target="_blank" rel="noreferrer">my.telegram.org</a>.',
           'tg_phone': 'Ваш номер телефона с кодом страны.', 'tg_code': 'Код пришёл в Telegram на другом вашем устройстве.', 'tg_password': 'Пароль двухэтапной аутентификации.', 'tg_on': 'Вход выполнен', 'l_id': 'api_id', 'l_hash': 'api_hash', 'l_phone': 'Номер', 'l_code': 'Код', 'l_password': 'Пароль',
           'next': 'Дальше', 'back': 'Назад', 'tg_pair': 'Код для «Телеги»:', 'tg_life': 'Действует 5 минут, на одну машину.', 'tg_new': 'Код для Malvina', 'tg_machines': 'Подключено машин: %d', 'tg_forget': 'Отключить Malvina', 'tg_leave': 'Выйти из Telegram',
           'tg_safe': 'Вход хранится на этом компьютере. Сообщения идут до Malvina без шифрования: только в домашней сети. Это неофициальный клиент, он пользуется API Telegram.',
           'e_key': 'Ключ неверен.', 'e_phone': 'Telegram не знает такого номера.', 'e_code': 'Код неверен.', 'e_late': 'Код устарел: запросите новый.', 'e_password': 'Пароль неверен.', 'e_wait': 'Слишком много попыток. Telegram просит подождать: %s.', 'e_net': 'Нет связи с Telegram.', 'e_again': 'Повторите, пожалуйста.', 'mins': '%d мин', 'hours': '%d ч',
           'title': 'Шлюз Malvina', 'on': 'Шлюз работает', 'nob': 'Нужен браузер', 'nonet': 'Нет сети', 'type': 'Введите в «Норке» («Вид → Шлюз…») и в «Телеге»',
           'same': 'Malvina и этот компьютер должны быть в одной домашней сети.', 'more': 'Другие адреса этого компьютера: %s', 'wait': 'Подключите этот компьютер к домашней сети.',
           'br': 'Браузер', 'found': '%s найден', 'both': 'Страницы — текстом и картинкой.', 'none': 'Не найден',
           'get': 'Установите <a href="https://www.google.com/chrome/" target="_blank" rel="noreferrer">Google Chrome</a>: шлюз заметит его сам. Без него страницы — только текстом.',
           'bu': '«Норка»', 'now': 'Обращалась только что', 'min': 'Обращалась %d мин назад', 'hour': 'Обращалась %d ч назад', 'never': 'Ещё не обращалась',
           'wall': 'Если «Норка» пишет «Шлюз не отвечает», разрешите шлюзу сеть в брандмауэре.', 'ver': 'Версия', 'docs': 'инструкция', 'auto': 'Запускать вместе с компьютером',
           'move': 'Сначала перенесите программу в «Программы» и запустите оттуда.', 'fail': 'Не получилось.', 'stop': 'Остановить шлюз', 'off': 'Шлюз остановлен', 'again': 'Понадобится — запустите программу снова.'},
    'uk': {'tg_off': 'Недоступно: немає бібліотеки Telethon.', 'tg_wait': 'Під’єднується…', 'tg_key': 'Чати для «Телеги» на Malvina. Telegram дає кожному свій ключ: візьміть api_id та api_hash на <a href="https://my.telegram.org/apps" target="_blank" rel="noreferrer">my.telegram.org</a>.',
           'tg_phone': 'Ваш номер телефону з кодом країни.', 'tg_code': 'Код надійшов у Telegram на іншому вашому пристрої.', 'tg_password': 'Пароль двоетапної перевірки.', 'tg_on': 'Вхід виконано', 'l_id': 'api_id', 'l_hash': 'api_hash', 'l_phone': 'Номер', 'l_code': 'Код', 'l_password': 'Пароль',
           'next': 'Далі', 'back': 'Назад', 'tg_pair': 'Код для «Телеги»:', 'tg_life': 'Діє 5 хвилин, на одну машину.', 'tg_new': 'Код для Malvina', 'tg_machines': 'Під’єднано машин: %d', 'tg_forget': 'Від’єднати Malvina', 'tg_leave': 'Вийти з Telegram',
           'tg_safe': 'Вхід зберігається на цьому комп’ютері. Повідомлення йдуть до Malvina без шифрування: лише в домашній мережі. Це неофіційний клієнт, він користується API Telegram.',
           'e_key': 'Ключ неправильний.', 'e_phone': 'Telegram не знає такого номера.', 'e_code': 'Код неправильний.', 'e_late': 'Код застарів: запросіть новий.', 'e_password': 'Пароль неправильний.', 'e_wait': 'Забагато спроб. Telegram просить зачекати: %s.', 'e_net': 'Немає зв’язку з Telegram.', 'e_again': 'Повторіть, будь ласка.', 'mins': '%d хв', 'hours': '%d год',
           'title': 'Шлюз Malvina', 'on': 'Шлюз працює', 'nob': 'Потрібен браузер', 'nonet': 'Немає мережі', 'type': 'Введіть у «Нірці» («Вигляд → Шлюз…») і в «Телезі»',
           'same': 'Malvina і цей комп’ютер мають бути в одній домашній мережі.', 'more': 'Інші адреси цього комп’ютера: %s', 'wait': 'Під’єднайте цей комп’ютер до домашньої мережі.',
           'br': 'Браузер', 'found': '%s знайдено', 'both': 'Сторінки — текстом і картинкою.', 'none': 'Не знайдено',
           'get': 'Установіть <a href="https://www.google.com/chrome/" target="_blank" rel="noreferrer">Google Chrome</a>: шлюз помітить його сам. Без нього сторінки — лише текстом.',
           'bu': '«Нірка»', 'now': 'Зверталася щойно', 'min': 'Зверталася %d хв тому', 'hour': 'Зверталася %d год тому', 'never': 'Ще не зверталася',
           'wall': 'Якщо «Нірка» пише «Шлюз не відповідає», дозвольте шлюзу мережу в брандмауері.', 'ver': 'Версія', 'docs': 'інструкція', 'auto': 'Запускати разом із комп’ютером',
           'move': 'Спершу перенесіть програму до «Програм» і запустіть звідти.', 'fail': 'Не вийшло.', 'stop': 'Зупинити шлюз', 'off': 'Шлюз зупинено', 'again': 'Знадобиться — запустіть програму знову.'}}

PAGE = '''<!DOCTYPE html><html lang="%s"><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>%s</title><style>
*{box-sizing:border-box;margin:0}body{font:15px/1.45 "Liberation Sans",Arial,sans-serif;background:#5b6470;color:#1e2228;padding:26px 16px}
.win{max-width:620px;margin:auto;background:#f2f4f7;border:1px solid #2c4470;box-shadow:5px 5px 0 #0004}.bar{background:#3c5a8c;color:#fff;font-weight:bold;padding:7px 14px}
.in{padding:22px 24px 20px}.st{display:flex;align-items:center;gap:10px;font-size:19px;font-weight:bold}.st i{width:13px;height:13px;border-radius:50%%;background:#4a965a}
.bad .st i{background:#be3c32}.addr{background:#fff;border:1px solid #b8bec8;padding:14px 18px;margin:16px 0 18px}.addr b{font-size:32px;letter-spacing:.5px;display:block;margin:2px 0;overflow-wrap:anywhere}
.dim,.addr{color:#606874}.addr b{color:#1e2228}.row{display:flex;gap:12px;padding:11px 0;border-top:1px solid #d5dae2}.row>b{width:118px;flex:none}.ok{color:#33753f}.no{color:#be3c32}p.no{font-weight:bold}
p+p{margin-top:4px}.foot{display:flex;flex-wrap:wrap;gap:12px;justify-content:space-between;align-items:center;border-top:1px solid #d5dae2;padding-top:16px;margin-top:2px}
input{width:16px;height:16px;vertical-align:-3px;margin:0 8px 0 0;accent-color:#3c5a8c}button{font:inherit;color:inherit;border:1px solid #b8bec8;background:#fff;padding:6px 16px;cursor:pointer}button:disabled{color:#a0a6b0;cursor:default}
.tg p{margin-bottom:8px}.tg label{display:flex;align-items:center;margin:6px 0}.tg label span{width:84px;flex:none}.tg input{flex:1;min-width:0;height:30px;font:inherit;border:1px solid #9aa2ae;padding:2px 8px;margin:0}.tg .main{background:#3c5a8c;color:#fff;border-color:#2c4470}
.tg .code{font-size:26px;letter-spacing:2px;color:#3c5a8c}.bt{display:flex;flex-wrap:wrap;gap:10px;margin:10px 0}a{color:#2c5aa0}
</style><div id="w">%s</div><script nonce="%s">
const w=document.getElementById('w'),off=%s;let busy=0,end=0;
const gone=()=>{end=1;w.innerHTML=off};
const typed=()=>[...w.querySelectorAll('.tg input')].some(i=>i.value||i==document.activeElement);
const get=async()=>{if(busy||end||typed())return;try{const r=await fetch('/page');if(r.ok&&!busy&&!typed())w.innerHTML=await r.text()}catch(e){gone()}};
const say=async(p,b)=>{busy=1;try{const r=await fetch(p,{method:'POST',headers:{'X-Gate':'%s'},body:b});if(p=='/stop')return gone();w.innerHTML=await r.text()}catch(e){gone()}finally{busy=0}};
w.addEventListener('change',e=>{if(e.target.id=='auto')say(e.target.checked?'/auto?on':'/auto?off')});
const tg=b=>{if(busy)return;const v={};for(const i of w.querySelectorAll('.tg input'))v[i.name]=i.value;for(const x of w.querySelectorAll('.tg button'))x.disabled=true;say('/telegram?'+b.dataset.tg,JSON.stringify(v)).then(()=>{const i=w.querySelector('.tg input');if(i)i.focus()})};
w.addEventListener('click',e=>{if(e.target.id=='stop')say('/stop');if(e.target.dataset.tg)tg(e.target)});
w.addEventListener('keydown',e=>{if(e.key=='Enter'&&e.target.closest('.tg')&&e.target.name)tg(w.querySelector('.tg .main'))});setInterval(get,3000)</script></html>'''


# ---------------------------------------------------------------- this computer
NAMED = []                                      # its addresses by its own name


def named():
    """asked aside: a Mac may think of its name for half a minute"""
    while True:
        try:
            NAMED[:] = socket.gethostbyname_ex(socket.gethostname())[2]
        except OSError:
            pass
        time.sleep(60)


def addresses():
    """its private IPv4 addresses, first the one it goes out by (nothing is sent: UDP is only pointed there)"""
    out = []
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(('192.0.2.1', 9))
        out.append(s.getsockname()[0])
    except OSError:
        pass
    finally:
        s.close()
    good = [a for a in dict.fromkeys(out + NAMED) if not a.startswith(('127.', '169.254.', '0.'))]
    MINE.update(good)
    return [a for a in good if ipaddress.ip_address(a).is_private]


def program():
    return [sys.executable] if FROZEN else [sys.executable, os.path.abspath(__file__)]


def moved():
    """macOS runs what came from the Internet at a made-up place: no address to start it by later"""
    return '/AppTranslocation/' in sys.executable


def auto_file():
    """where a system is told to start us, and what is written there (Windows: the registry)"""
    cmd = program() + ['--background']
    if sys.platform == 'darwin':
        return os.path.expanduser('~/Library/LaunchAgents/uk.karabas.malvina-gate.plist'), plistlib.dumps({'Label': 'uk.karabas.malvina-gate', 'ProgramArguments': cmd, 'RunAtLoad': True})
    q = lambda s: '"%s"' % ''.join('\\' + c if c in '"`$\\' else c for c in s).replace('\\', '\\\\').replace('%', '%%')
    d = os.environ.get('XDG_CONFIG_HOME') or os.path.expanduser('~/.config')
    return os.path.join(d, 'autostart', 'malvina-gate.desktop'), ('[Desktop Entry]\nType=Application\nName=Malvina gateway\nExec=%s\nTerminal=false\n' % ' '.join(map(q, cmd))).encode()


RUN = r'Software\Microsoft\Windows\CurrentVersion\Run'


def auto():
    """is this very program started with the computer"""
    try:
        if chrome.WIN:
            import winreg
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, RUN) as k:
                return winreg.QueryValueEx(k, 'MalvinaGate')[0] == subprocess.list2cmdline(program() + ['--background'])
        path, what = auto_file()
        with open(path, 'rb') as f:
            return f.read() == what
    except OSError:
        return False


def set_auto(on):
    if chrome.WIN:
        import winreg
        with winreg.CreateKey(winreg.HKEY_CURRENT_USER, RUN) as k:
            if on:
                winreg.SetValueEx(k, 'MalvinaGate', 0, winreg.REG_SZ, subprocess.list2cmdline(program() + ['--background']))
            else:
                try:
                    winreg.DeleteValue(k, 'MalvinaGate')
                except FileNotFoundError:
                    pass
        return
    path, what = auto_file()
    if on:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'wb') as f:
            f.write(what)
    elif os.path.exists(path):
        os.remove(path)


# ---------------------------------------------------------------- the page
def language(h):
    for p in (h or '').lower().split(','):
        if p.strip()[:2] in T:
            return p.strip()[:2]
    return 'en'


def shell(t, bad, state, rest):
    return '<div class="win%s"><div class="bar">%s</div><div class="in"><div class="st"><i></i>%s</div>%s</div></div>' % (' bad' if bad else '', t['title'], state, rest)


CODE = ['', 0]                                  # the code shown now, till when


def telegram(t, wrong=''):
    """the row of Telegram: one step of the sign-in at a time, then the code for the machine"""
    try:
        g = gate.telega()
        st = g.state()
    except ImportError:
        st = 'off'
    except Exception:
        st, wrong = 'off', 'net'
    s = ''
    if wrong:
        k, _, n = wrong.partition(' ')
        w = t.get('e_' + k, t['e_net'])
        s = '<p class="no">%s</p>' % (w % (t['hours'] % (int(n) // 3600 + 1) if int(n) > 5400 else t['mins'] % (int(n) // 60 + 1)) if k == 'wait' and n.isdigit() else t['e_net'] if k == 'wait' else w)
    if st in tg.STEPS:
        s += '<p>%s</p>' % t['tg_' + st]
        for f in tg.STEPS[st]:
            s += '<label><span>%s</span><input name="%s" type="%s" autocomplete="off" spellcheck="false" maxlength="256"></label>' % (t['l_' + f], f, 'password' if f in ('hash', 'password') else 'text')
        s += '<div class="bt"><button class="main" data-tg="%s">%s</button>%s</div><p class="dim">%s</p>' % (st, t['next'], '' if st == 'key' else '<button data-tg="back">%s</button>' % t['back'], t['tg_safe'])
    elif st == 'ready':
        s += '<p class="ok">%s</p>' % t['tg_on']
        n = len(g.machines.all())
        if CODE[0] and CODE[1] > time.time() and g.machines.waits():
            s += '<p>%s <b class="code">%s %s</b></p><p class="dim">%s</p>' % (t['tg_pair'], CODE[0][:4], CODE[0][4:], t['tg_life'])
        if n:
            s += '<p>%s</p>' % (t['tg_machines'] % n)
        s += '<div class="bt"><button%s data-tg="pair">%s</button>%s<button data-tg="leave">%s</button></div><p class="dim">%s</p>' % (
            '' if n else ' class="main"', t['tg_new'], '<button data-tg="forget">%s</button>' % t['tg_forget'] if n else '', t['tg_leave'], t['tg_safe'])
    else:
        s += '<p class="dim">%s</p>' % t['tg_wait' if st == 'wait' else 'tg_off']
        if st == 'wait':                        # no net, or a session that never answers: a way out
            s += '<div class="bt"><button data-tg="leave">%s</button></div>' % t['tg_leave']
    return '<div class="tg">%s</div>' % s


def pressed(what, v):
    """a button of that row: '' or what is wrong"""
    try:
        g = gate.telega()
        if what in tg.STEPS:
            tg.step(g.wire, what, v)
        elif what == 'back':
            g.wire.back()
        elif what == 'pair':
            CODE[:] = g.machines.code(), time.time() + tg.CODE_LIFE
        elif what == 'forget':
            g.machines.forget()
        elif what == 'leave':                   # whoever signs in next must not be read by the old machines
            g.machines.forget()
            g.wire.leave()
        return ''
    except tg.No as e:
        return str(e)
    except Exception as e:
        print('telegram: %s' % type(e).__name__, flush=True)
        return 'net'


def inside(lang, port, note='', wrong=''):
    t, a = T[lang], addresses()
    if not gate.ARGS.chrome and not NO_CHROME:
        gate.ARGS.chrome = chrome.find()
    c = gate.ARGS.chrome
    name = 'Microsoft Edge' if c and 'edge' in c.lower() else 'Chromium' if c and 'chromium' in c.lower() else 'Google Chrome'
    tail = '' if port == PORT else ':%d' % port
    s = '<div class="addr">%s<b>%s</b><p>%s</p>%s</div>' % ((t['type'], a[0] + tail, t['same'], '<p>%s</p>' % (t['more'] % ', '.join(x + tail for x in a[1:])) if a[1:] else '') if a else (t['nonet'], '—', t['wait'], ''))
    ago = time.time() - SEEN
    rows = [(t['br'], '<p class="ok">%s</p><p class="dim">%s</p>' % (t['found'] % name, t['both']) if c else '<p class="no">%s</p><p>%s</p>' % (t['none'], t['get'])),
            (t['bu'], '<p class="ok">%s</p>' % (t['now'] if ago < 60 else t['min'] % (ago // 60) if ago < 3600 else t['hour'] % (ago // 3600)) if SEEN else '<p>%s</p><p class="dim">%s</p>' % (t['never'], t['wall'])),
            ('Telegram', telegram(t, wrong)),
            (t['ver'], '<p>%s · <a href="%s" target="_blank" rel="noreferrer">%s</a></p>' % (VERSION, DOCS % ('' if lang == 'en' else '.ru'), t['docs']))]
    s += ''.join('<div class="row"><b>%s</b><div>%s</div></div>' % r for r in rows)
    s += '<div class="foot"><label><input type="checkbox" id="auto"%s>%s%s</label><button id="stop">%s</button></div>' % (' checked' if auto() else '', t['auto'], note and '<br><span class="no">%s</span>' % t[note], t['stop'])
    return shell(t, not c or not a, t['nonet'] if not a else t['on'] if c else t['nob'], s)


NO_CHROME = False


class Handler(gate.Handler):
    def here(self):
        """asked from this computer, by its own name"""
        return self.client_address[0].startswith('127.') and (self.headers.get('Host') or '') in ['%s:%d' % (h, self.server.server_address[1]) for h in ('127.0.0.1', 'localhost')]

    def give(self, code, b, nonce=''):
        b = b.encode()
        self.send_response(code)
        for k, v in (('Content-Type', 'text/html; charset=utf-8'), ('Content-Length', str(len(b))), ('Cache-Control', 'no-store'), ('X-Frame-Options', 'DENY'), ('Referrer-Policy', 'no-referrer'),
                     ('Content-Security-Policy', "default-src 'none'; connect-src 'self'; style-src 'unsafe-inline'; script-src 'nonce-%s'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'" % nonce), ('Connection', 'close')):
            self.send_header(k, v)
        self.end_headers()
        self.wfile.write(b)
        self.close_connection = True

    def do_GET(self):
        global SEEN
        path = self.path.split('?')[0]
        if path.startswith('/g/'):
            return super().do_GET()
        if path[:2] in ('/t', '/p', '/i', '/v') and path != '/page':
            if self.client_address[0] not in MINE:
                SEEN = time.time()
            return super().do_GET()
        if path not in ('/', '/page') or not self.here():
            return self.give(403 if path in ('/', '/page') else 404, '')
        lang, port = language(self.headers.get('Accept-Language')), self.server.server_address[1]
        if path == '/page':
            return self.give(200, inside(lang, port))
        t, n = T[lang], secrets.token_hex(8)
        off = shell(t, True, t['off'], '<p style="margin-top:12px">%s</p>' % t['again'])
        self.give(200, PAGE % (lang, t['title'], inside(lang, port), n, json.dumps(off).replace('</', '<\\/'), WORD), n)

    def do_POST(self):
        if self.path.startswith('/g/'):
            return super().do_POST()
        if not self.here() or not hmac.compare_digest((self.headers.get('X-Gate') or '').encode(), WORD.encode()):
            return self.give(403, '')
        if self.path == '/stop':
            self.give(200, '')
            threading.Thread(target=self.server.shutdown, daemon=True).start()
        elif self.path in ('/auto?on', '/auto?off'):
            note = ''
            if self.path == '/auto?on' and moved():
                note = 'move'
            else:
                try:
                    set_auto(self.path == '/auto?on')
                except OSError:
                    note = 'fail'
            self.give(200, inside(language(self.headers.get('Accept-Language')), self.server.server_address[1], note))
        elif self.path.startswith('/telegram?'):
            n = self.headers.get('Content-Length') or '0'
            try:
                v = json.loads(self.rfile.read(int(n))) if n.isdigit() and int(n) < 4096 else {}
            except ValueError:
                v = {}
            wrong = pressed(self.path.split('?')[1], v if isinstance(v, dict) else {})
            self.give(200, inside(language(self.headers.get('Accept-Language')), self.server.server_address[1], wrong=wrong))
        else:
            self.give(404, '')


# ---------------------------------------------------------------- the start
def ours(port):
    """a gateway is there already"""
    try:
        with urllib.request.build_opener(urllib.request.ProxyHandler({})).open('http://127.0.0.1:%d/v' % port, timeout=3) as r:
            return r.read(20).startswith(b'GATE ')
    except (OSError, ValueError, http.client.HTTPException):
        return False


def main():
    global NO_CHROME
    if FROZEN:                                  # what the browser and others are started with: as before PyInstaller
        for v in ('LD_LIBRARY_PATH', 'DYLD_LIBRARY_PATH'):
            os.environ.pop(v, None)
            if v + '_ORIG' in os.environ:
                os.environ[v] = os.environ.pop(v + '_ORIG')
        if chrome.WIN:
            import ctypes
            ctypes.windll.kernel32.SetDllDirectoryW(None)
        if sys.platform == 'darwin' and len(sys.argv) == 1:         # pressed in Finder: while an application lives, a second press starts nothing
            subprocess.Popen([sys.executable, '--detached'], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
            return
    if sys.stdout is None or sys.stderr is None:                    # no console on Windows: a small log, no addresses in it
        sys.stdout = sys.stderr = open(os.path.join(tempfile.gettempdir(), 'malvina-gate.log'), 'w', encoding='utf-8', buffering=1)
    a = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    a.add_argument('--background', action='store_true', help='do not open the page')
    a.add_argument('--detached', action='store_true', help=argparse.SUPPRESS)
    a.add_argument('--port', type=int)
    a.add_argument('--bind', default='0.0.0.0')
    a.add_argument('--no-chrome', action='store_true')
    a.add_argument('--allow-private', action='store_true', help='also addresses of the home network (the tests)')
    a.add_argument('--telegram', help='a Python file whose Wire() stands for Telegram (the tests)')
    v = a.parse_args()
    gate.ARGS.allow_private, gate.ARGS.telegram, NO_CHROME = v.allow_private, v.telegram, v.no_chrome
    gate.ARGS.chrome = None if v.no_chrome else chrome.find()
    s = None
    for port in [v.port] if v.port is not None else range(PORT, PORT + PORTS):
        try:
            s = gate.Server((v.bind, port), Handler)
            break
        except OSError:
            if ours(port):
                print('gate: runs already, port %d' % port, flush=True)
                if not v.background:
                    webbrowser.open('http://127.0.0.1:%d/' % port)
                return
    if not s:
        sys.exit('gate: no free port')
    threading.Thread(target=named, daemon=True).start()
    addresses()
    if not v.background:
        threading.Timer(0.5, webbrowser.open, ('http://127.0.0.1:%d/' % s.server_address[1],)).start()
    gate.run(s)


if __name__ == '__main__':
    main()
