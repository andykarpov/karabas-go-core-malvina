"""О37 o37burrow: a Gopher and a Gemini server for «Норка» in the emulator, on 127.0.0.1 (until killed). Prints
"ports G M C H" (H: the web, plain HTTP, О59): Gopher, Gemini (TLS 1.2, tests/n1tlsc/certs/srv-rsa.pem; "cert ec" switches to srv-ec.pem: another
certificate, as a server that changed it), the control port.

Every request is kept ("h> PATH", "g> SELECTOR[<TAB>QUERY]", "m> URL"; a TLS handshake done: "tls> rsa" / "tls> ec", "... resumed") and written
to argv[1].
The control port (the test in the emulator): a line each, the answer a line:
  wait REGEX        "ok" when a kept line matches (from the start; 60 s at most: "timeout")
  count REGEX       how many kept lines match
  go                the rest of a held file goes: "ok"
  cert ec           the Gemini server's certificate from now on: srv-ec.pem: "ok" """
import io
import os
import re
import socket
import ssl
import sys
import threading
import time

from PIL import Image, ImageDraw

HOST = '127.0.0.1'
CERTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'n1tlsc', 'certs')
LOG = open(sys.argv[1], 'w', buffering=1) if len(sys.argv) > 1 else None
kept = []
lock = threading.Condition()
ports = {}


def keep(line):
    with lock:
        kept.append(line)
        if LOG:
            LOG.write(line + '\n')
        lock.notify_all()


def picture():
    im = Image.new('RGB', (360, 200), (40, 60, 100))
    d = ImageDraw.Draw(im)
    for y in range(200):
        d.line((0, y, 359, y), fill=(40 + y // 4, 60 + y // 3, 100 + y // 2))
    d.rectangle((40, 50, 320, 150), fill=(30, 110, 60), outline=(220, 200, 80), width=4)
    for k in range(8):
        d.rectangle((60 + k * 32, 70, 80 + k * 32, 90), fill=(20, 20, 20))
    d.ellipse((250, 110, 290, 140), fill=(200, 200, 210))
    b = io.BytesIO()
    im.save(b, 'PNG')
    return b.getvalue()


PNG = picture()


def logo():                                     # a GIF with a clear ground: the system reads none, «Норка» does
    im = Image.new('P', (90, 60), 0)
    im.putpalette([255, 0, 255, 200, 40, 40, 40, 90, 200, 250, 220, 60])
    d = ImageDraw.Draw(im)
    d.ellipse((2, 2, 57, 57), fill=1)
    d.rectangle((30, 20, 87, 40), fill=2)
    d.line((10, 50, 80, 8), fill=3, width=4)
    b = io.BytesIO()
    im.save(b, 'GIF', transparency=0)
    return b.getvalue()


GIF = logo()


def menu(g):
    p = ports['g']
    def it(t, text, sel=''):
        return '%s%s\t%s\tlocalhost\t%d\r\n' % (t, text, sel, p)
    def info(text):
        return 'i%s\tfake\t(NULL)\t0\r\n' % text
    if g == '':
        return ''.join([
            info(' ' + '_' * 40), info('|' + ' ' * 40 + '|'), info('|   Добро пожаловать на gopher.example.org |'),
            info('|' + '_' * 40 + '|'), info(''),
            it('1', 'О сервере и его владельце', '/about'), it('0', 'Новости: что изменилось на этой неделе', '/news.txt'),
            it('1', 'Архив файлов для ретрокомпьютеров', '/files'), it('7', 'Поиск по всему Gopher (Veronica-2)', '/vs'),
            info(''), info('Картинки и файлы:'),
            it('I', 'Фото: плата Karabas Mini G (PNG, %d Б)' % len(PNG), '/board.png'), it('9', 'malvina-demo.zip (3 КБ)', '/demo.zip'),
            'hСайт проекта в вебе\tURL:https://karabas.uk/\tlocalhost\t%d\r\n' % p,
            info(''), it('1', 'Другие серверы Gopher', '/others'), it('0', 'Как устроен Gopher: RFC 1436, коротко', '/rfc.txt'),
            '3Ошибка: так бывает\t\terror.host\t1\r\n', '.\r\n'])
    if g.startswith('/vs\t'):
        q = g[4:]
        return info('Найдено по «%s»: 2' % q) + it('1', '%s — каталог' % q, '/files') + it('0', '%s — заметка' % q, '/news.txt') + '.\r\n'
    if g == '/others':                    # О38: a long menu, its last link answers slowly
        return ''.join(it('1', 'Сервер Gopher номер %d' % k, '/others') for k in range(1, 41)) + it('0', 'Медленная страница', '/slow') + '.\r\n'
    if g == '/files':                     # О48: the downloads; the last ones are Gemini's
        gem = 'gemini://localhost:%d' % ports['m']
        return ''.join([info('Файлы'), it('9', 'held.bin', '/held.bin')] +
                       ['h%s\tURL:%s/%s\tlocalhost\t%d\r\n' % (n, gem, n, p) for n in ('file.tar', 'sized.tar', 'short.tar')] + [it('I', 'big.png', '/big.png')]) + '.\r\n'
    return info('Пусто: %s' % g) + '.\r\n'


def body(n, k=7):
    return bytes((i * k + (i >> 8)) & 255 for i in range(n))


HELD, FIRST = 1200000, 40000                # held.bin: over the 1 MB of a page; this much, then the rest at the control port's "go"
gate = threading.Event()


def held(send, name, whole):
    gate.clear()
    send(whole[:FIRST])
    keep('half ' + name)
    gate.wait(60)
    send(whole[FIRST:])
    keep('whole ' + name)


NEWS = ('НОВОСТИ СЕРВЕРА\r\n===============\r\n\r\n2026-12-20  Добавлен архив файлов для Karabas Mini G:\r\n'
        '            ядра, образы дисков, документация.\r\n\r\n2026-12-14  Поиск теперь знает и про Gemini.\r\n\r\n'
        '2026-12-02  Сервер переехал на новую машину. Если какая-то ссылка не открывается, напишите владельцу; '
        'эта строка нарочно очень длинная, чтобы её перенесло на следующую.\r\n.\r\n')


def gopher(c):
    try:
        f = c.makefile('rb')
        sel = f.readline().decode(errors='replace').rstrip('\r\n')
        keep('g> ' + sel)
        if sel == '/board.png':
            c.sendall(PNG)
        elif sel == '/demo.zip':
            c.sendall(bytes((i * 7) & 255 for i in range(3000)))
        elif sel == '/big.png':              # a picture over the 1 MB of a page
            c.sendall(body(1100000))
        elif sel == '/held.bin':
            held(c.sendall, 'held.bin', body(HELD))
        elif sel == '/slow':              # О38: the loading seen (the strip, the pointer, the page kept)
            time.sleep(4)
            c.sendall(NEWS.encode())
        elif sel in ('/news.txt', '/rfc.txt'):
            c.sendall(NEWS.encode())
        else:
            c.sendall(menu(sel).encode())
    except OSError:
        pass
    finally:
        c.close()


GEM_ROOT = '''# Project Gemini
Gemini — новый протокол сети, проще веба и строже Gopher. Страницы пишутся простой разметкой gemtext: заголовки, абзацы, списки, цитаты и ссылки — каждая отдельной строкой.
## Что почитать
=> docs/ Обзор протокола
=> /faq.gmi Частые вопросы
=> /search Поиск (вопрос сервера)
=> /old Старый адрес (перенаправление)
=> /gone Пропавшая страница
=> gopher://localhost:%d/ Наш Gopher
## Список
* пункт списка с точкой
* второй пункт
> Цитата: строка, начатая с «>», видна так.
```
$ ping karabas.uk
64 bytes: time=21 ms
(блок ``` — моноширинный, без переноса)
```
'''


def gemini_answer(url):
    m = re.match(r'gemini://[^/]+(/[^?]*)?(\?.*)?$', url)
    if not m:
        return '59 bad request\r\n'
    path, q = m.group(1) or '/', (m.group(2) or '')[1:]
    if path == '/':
        return '20 text/gemini; lang=ru\r\n' + GEM_ROOT % ports['g']
    if path == '/docs/':
        return '20 text/gemini\r\n# Обзор протокола\nЗапрос — одна строка с адресом, ответ — строка «код meta», потом тело.\n=> .. Наверх\n'
    if path == '/search':
        if not q:
            return '10 Что искать?\r\n'
        return '20 text/gemini\r\n# Найдено: %s\nНичего, кроме этой страницы.\n' % q
    if path == '/old':
        return '31 /docs/\r\n'
    if path == '/plain.txt':
        return '20 text/plain\r\nпросто текст\n'
    return '51 Нет такой страницы\r\n'


ctx = {}


def make_ctx(name):
    c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    c.minimum_version = c.maximum_version = ssl.TLSVersion.TLSv1_2
    c.load_cert_chain(os.path.join(CERTS, 'srv-%s.pem' % name), os.path.join(CERTS, 'srv-%s.key' % name))
    return c


ctx['now'] = make_ctx('rsa')
ctx['name'] = 'rsa'


def gemini(c):
    try:
        s = ctx['now'].wrap_socket(c, server_side=True)
    except (ssl.SSLError, OSError):
        c.close()
        return
    keep('tls> ' + ctx['name'] + (' resumed' if s.session_reused else ''))
    try:
        b = b''
        while not b.endswith(b'\r\n') and len(b) < 1100:
            k = s.recv(1)
            if not k:
                return
            b += k
        url = b.decode(errors='replace').rstrip('\r\n')
        keep('m> ' + url)
        name = url.rsplit('/', 1)[-1]
        if name == 'file.tar':
            s.sendall(b'20 application/x-tar\r\n' + body(3000, 5))
        elif name == 'sized.tar':
            s.sendall(b'20 application/x-tar; size=%d\r\n' % (2 * FIRST))
            held(s.sendall, name, body(2 * FIRST, 3))
        elif name == 'short.tar':         # fewer than said
            s.sendall(b'20 application/x-tar; size=5000\r\n' + body(3000))
        else:
            s.sendall(gemini_answer(url).encode())
        s.close()                         # no close_notify on purpose: many servers do the same
    except (ssl.SSLError, OSError):
        pass


WEB = '''<!DOCTYPE html>
<html><head><title>Клуб старых машин</title><style>body { color: red }</style><script>document.write("<p>не видно")</script></head><body>
<h1>Клуб старых машин</h1>
<p>Здесь собираются те, кто <b>чинит и собирает</b> компьютеры прошлого века. Начните с <a href="/rules">правил клуба</a>, потом загляните в
<a href="old?x=1&amp;y=2">архив схем</a> или в <a href="/gone">список встреч</a>. Адреса страниц &mdash; <code>http://</code>.</p>
<h2>Что нового</h2>
<ul><li><b>Блок питания:</b> <a href="/koi">как проверить</a> перед первым включением
<li>Дисководы: <a href="/demo.zip">чистка головок</a>
<li>Встреча в субботу<ol><li>адрес<li>время</ol></ul>
<table><tr><th>Плата<th>Год<tr><td>Karabas Mini G<td>2026</table>
<img src="/board.png" width=180 height=60 alt="Плата в сборе"> <img src="logo.gif" alt="Клуб"> <img src="/photo.png" width=400 height=200 alt="Большое фото">
<hr><form action="/find">Поиск по сайту: <input name=q size=24 value="лента"> <select name=s><option>везде<option selected>в архиве</select> <input type=submit value="Найти"></form>
<blockquote>Цитата: старое железо живёт дольше.</blockquote>
<pre>10 PRINT "HELLO"
20 GOTO 10</pre>
</body></html>'''


def web(c):
    try:
        f = c.makefile('rb')
        path = f.readline().decode(errors='replace').split(' ')[1]
        head = {}
        while True:
            ln = f.readline().decode(errors='replace').rstrip('\r\n')
            if not ln:
                break
            k, _, v = ln.partition(':')
            head[k.lower()] = v.strip()
        keep('h> ' + path + ('' if head.get('host') == 'localhost:%d' % ports['h'] else ' (host %s)' % head.get('host')))
        code, typ, more, b = '200 OK', 'text/html; charset=utf-8', '', b''
        if path == '/':
            b = WEB.encode()
        elif path == '/rules':                  # CP1251, told only by <meta>; in chunks
            typ, more = 'text/html', 'Transfer-Encoding: chunked\r\n'
            t = '<meta http-equiv="Content-Type" content="text/html; charset=windows-1251"><title>Правила</title><h1>Правила</h1><p>Паяльник &#8212; <a href="/">на место</a>.'.encode('cp1251')
            b = b''.join(b'%x\r\n%s\r\n' % (len(t[i:i + 50]), t[i:i + 50]) for i in range(0, len(t), 50)) + b'0\r\n\r\n'
        elif path == '/old?x=1&y=2':
            code, more = '302 Found', 'Location: /new/\r\n'
        elif path == '/new/':                   # the connection kept open: Content-Length ends it
            b = '<title>Архив</title><h1>Архив схем</h1><p><a href="..">Наверх</a>'.encode()
            c.sendall(b'HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %d\r\n\r\n' % len(b) + b)
            time.sleep(30)
            return
        elif path == '/koi':                    # nothing tells its charset
            typ, b = 'text/html', ('<title>Блок питания</title><h1>Блок питания</h1><p>' + 'Сначала проверьте напряжение без нагрузки. ' * 3).encode('koi8-r')
        elif path == '/board.png':
            typ, b = 'image/png', PNG
        elif path == '/logo.gif':
            typ, b = 'image/gif', GIF
        elif path.startswith('/find?'):
            b = ('<title>Найдено</title><h1>Найдено</h1><p>' + path[6:].replace('&', '<br>') + '<p><a href="/app">Лента новостей</a>').encode()
        elif path == '/app':                    # nothing but scripts
            b = '<title>Лента новостей</title><div id=root></div><script src="/app.js"></script><p>Загрузка…'.encode()
        elif path == '/demo.zip':
            typ, b, more = 'application/zip', body(3000), 'Content-Length: 3000\r\n'
        else:
            code = '404 Not Found'
        c.sendall(('HTTP/1.1 %s\r\nContent-Type: %s\r\n%s\r\n' % (code, typ, more)).encode() + b)
    except (OSError, IndexError):
        pass
    finally:
        c.close()


def accept(s, fn):
    while True:
        c, _ = s.accept()
        threading.Thread(target=fn, args=(c,), daemon=True).start()


def control(c):
    f = c.makefile('rb')
    try:
        while True:
            ln = f.readline()
            if not ln:
                return
            verb, _, arg = ln.decode().rstrip('\r\n').partition(' ')
            if verb == 'wait':
                rx = re.compile(arg)
                end = time.time() + 60
                with lock:
                    while not any(rx.search(x) for x in kept) and time.time() < end:
                        lock.wait(0.2)
                    ok = any(rx.search(x) for x in kept)
                c.sendall(b'ok\n' if ok else b'timeout\n')
            elif verb == 'count':
                rx = re.compile(arg)
                with lock:
                    n = sum(1 for x in kept if rx.search(x))
                c.sendall(b'%d\n' % n)
            elif verb == 'go':
                gate.set()
                c.sendall(b'ok\n')
            elif verb == 'cert':
                ctx['now'] = make_ctx(arg)
                ctx['name'] = arg
                c.sendall(b'ok\n')
            else:
                c.sendall(b'?\n')
    except OSError:
        pass


def listen():
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind((HOST, 0))
    s.listen(8)
    return s


def main():
    g, m, k, h = listen(), listen(), listen(), listen()
    ports['h'] = h.getsockname()[1]
    threading.Thread(target=accept, args=(h, web), daemon=True).start()
    ports['g'], ports['m'] = g.getsockname()[1], m.getsockname()[1]
    threading.Thread(target=accept, args=(g, gopher), daemon=True).start()
    threading.Thread(target=accept, args=(m, gemini), daemon=True).start()
    threading.Thread(target=accept, args=(k, control), daemon=True).start()
    print('ports %d %d %d %d' % (ports['g'], ports['m'], k.getsockname()[1], ports['h']), flush=True)
    while True:
        time.sleep(3600)


if __name__ == '__main__':
    main()
