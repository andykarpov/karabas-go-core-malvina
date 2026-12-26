#!/usr/bin/env python3
"""О60: the gateway as a ready program (app.spec): gate.py with a page of its own on this computer. No window: the page opens
in the browser at the start; a second start only opens it again.

  app.py [--background] [--port N] [--bind 0.0.0.0] [--no-chrome] [--allow-private]

The page (GET /, /page; POST /stop, /auto) is for this computer only: a loopback client, a loopback name asked (a site cannot come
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
import tiles                                    # noqa: F401: loaded now, not at the first page

VERSION = '1.0'
PORT, PORTS = 8059, 10                          # the one Burrow adds itself; so many more are tried when it is taken
FROZEN = getattr(sys, 'frozen', False)
DOCS = 'https://github.com/andykarpov/karabas-go-core-malvina/blob/master/tools/gate/README%s.md'
WORD = secrets.token_hex(16)
SEEN = 0                                        # when another computer asked last
MINE = {'127.0.0.1'}

T = {
    'en': {'title': 'The gateway of Burrow', 'on': 'The gateway works', 'nob': 'A browser is needed', 'nonet': 'No network', 'type': 'Type it in Burrow: “View → Gateway…”',
           'same': 'Malvina and this computer must be in one home network.', 'more': 'Other addresses of this computer: %s', 'wait': 'Connect this computer to the home network.',
           'br': 'Browser', 'found': '%s found', 'both': 'Pages as text and as a picture.', 'none': 'Not found',
           'get': 'Install <a href="https://www.google.com/chrome/" target="_blank" rel="noreferrer">Google Chrome</a>: the gateway will notice it. Without it pages come as text only.',
           'bu': 'Burrow', 'now': 'Asked just now', 'min': 'Asked %d min ago', 'hour': 'Asked %d h ago', 'never': 'Has not asked yet',
           'wall': 'If Burrow says “The gateway does not answer”, let the gateway through this computer’s firewall.', 'ver': 'Version', 'docs': 'instructions', 'auto': 'Start with the computer',
           'move': 'Move the program to Applications first, then start it from there.', 'fail': 'This did not work.', 'stop': 'Stop the gateway', 'off': 'The gateway is stopped', 'again': 'Start the program again when you need it.'},
    'ru': {'title': 'Шлюз «Норки»', 'on': 'Шлюз работает', 'nob': 'Нужен браузер', 'nonet': 'Нет сети', 'type': 'Введите в «Норке»: «Вид → Шлюз…»',
           'same': 'Malvina и этот компьютер должны быть в одной домашней сети.', 'more': 'Другие адреса этого компьютера: %s', 'wait': 'Подключите этот компьютер к домашней сети.',
           'br': 'Браузер', 'found': '%s найден', 'both': 'Страницы — текстом и картинкой.', 'none': 'Не найден',
           'get': 'Установите <a href="https://www.google.com/chrome/" target="_blank" rel="noreferrer">Google Chrome</a>: шлюз заметит его сам. Без него страницы — только текстом.',
           'bu': '«Норка»', 'now': 'Обращалась только что', 'min': 'Обращалась %d мин назад', 'hour': 'Обращалась %d ч назад', 'never': 'Ещё не обращалась',
           'wall': 'Если «Норка» пишет «Шлюз не отвечает», разрешите шлюзу сеть в брандмауэре.', 'ver': 'Версия', 'docs': 'инструкция', 'auto': 'Запускать вместе с компьютером',
           'move': 'Сначала перенесите программу в «Программы» и запустите оттуда.', 'fail': 'Не получилось.', 'stop': 'Остановить шлюз', 'off': 'Шлюз остановлен', 'again': 'Понадобится — запустите программу снова.'},
    'uk': {'title': 'Шлюз «Нірки»', 'on': 'Шлюз працює', 'nob': 'Потрібен браузер', 'nonet': 'Немає мережі', 'type': 'Введіть у «Нірці»: «Вигляд → Шлюз…»',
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
input{width:16px;height:16px;vertical-align:-3px;margin:0 8px 0 0;accent-color:#3c5a8c}button{font:inherit;color:inherit;border:1px solid #b8bec8;background:#fff;padding:6px 16px;cursor:pointer}a{color:#2c5aa0}
</style><div id="w">%s</div><script nonce="%s">
const w=document.getElementById('w'),off=%s;let busy=0,end=0;
const gone=()=>{end=1;w.innerHTML=off};
const get=async()=>{if(busy||end)return;try{const r=await fetch('/page');if(r.ok&&!busy)w.innerHTML=await r.text()}catch(e){gone()}};
const say=async(p)=>{busy=1;try{const r=await fetch(p,{method:'POST',headers:{'X-Gate':'%s'}});if(p=='/stop')return gone();w.innerHTML=await r.text()}catch(e){gone()}finally{busy=0}};
w.addEventListener('change',e=>{if(e.target.id=='auto')say(e.target.checked?'/auto?on':'/auto?off')});
w.addEventListener('click',e=>{if(e.target.id=='stop')say('/stop')});setInterval(get,3000)</script></html>'''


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


def inside(lang, port, note=''):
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
    v = a.parse_args()
    gate.ARGS.allow_private, NO_CHROME = v.allow_private, v.no_chrome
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
