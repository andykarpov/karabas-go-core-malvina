#!/usr/bin/env python3
"""О72 o72telega: the gateway itself (tools/gate/gate.py, tg.py) with the made-up Telegram of fake.py and some more chats, its clock standing
at 13:40, for Telega.mvx in the emulator; a control port. Never the real Telegram, never the user's own settings.

  telsrv.py DIR [LOG]     prints "ports HTTP CONTROL CODE"; DIR: an empty folder for the gateway's settings

The control port, a line a question: wait RX, count RX (of what is kept: "get PATH WORDS" for each question, the key left out); say CHAT WHO
TEXT; read CHAT (mine are read by the other); mode ok / drop (the connection closed without an answer) / lost (the answer is lost, what was
asked is done) / off (no Telethon there) / hang (no answer to what is new) / slow (a file stops half way) / nophoto / anything else (the state of the sign-in); code; forget (the machines); anew (another epoch); last CHAT (the last message:
its length in characters, whom it answers, the text's beginning); same CHAT (how many are as the last one); up (the file that came last: SIZE whole NAME); sent (how many files came); file CHAT SIZE NAME."""
import os
import re
import struct
import sys
import threading
import time
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
os.environ.update(XDG_CONFIG_HOME=sys.argv[1], APPDATA=sys.argv[1], HOME=sys.argv[1], TZ='UTC', O72_STATE='ready')
time.tzset()
sys.path[:0] = [os.path.join(HERE, '../../../tools/gate'), HERE]
import fake     # noqa: E402
import gate     # noqa: E402
import tg       # noqa: E402

PORT = 18059                                    # always the same: it is on the frames
tg.CODE_LIFE = 36000
tg.now = lambda: fake.T0 + 6000
LOG = open(sys.argv[2], 'w', encoding='utf-8') if len(sys.argv) > 2 else sys.stderr
NAMES = {'alice': fake.ALICE, 'boris': fake.BORIS, 'club': fake.CLUB, 'news': fake.NEWS, 'dacha': '-5550001', 'viktor': '5000000077'}
kept, lock, mode = [], threading.Condition(), ['ok']


def keep(s):
    with lock:
        kept.append(s)
        lock.notify_all()
    print(s, file=LOG, flush=True)


def board(w, h):
    """a made-up photo of a board as a PNG, the same whatever Pillow is here"""
    pal = bytes((120, 96, 74, 28, 96, 66, 30, 32, 38, 212, 180, 90))

    def dot(x, y):
        x, y = x * 320 // w, y * 240 // h
        if not (40 <= x < 280 and 40 <= y < 200):
            return 0
        if any(a <= x < a + c and b <= y < b + d for a, b, c, d in ((60, 60, 70, 70), (150, 60, 50, 26), (150, 104, 50, 26), (222, 60, 34, 70))):
            return 2
        return 3 if 176 <= y < 188 and x // 7 % 2 else 1
    rows = b''.join(b'\0' + bytes(dot(x, y) for x in range(w)) for y in range(h))

    def part(t, b):
        return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
    return b'\x89PNG\r\n\x1a\n' + part(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 3, 0, 0, 0)) + part(b'PLTE', pal) + part(b'IDAT', zlib.compress(rows)) + part(b'IEND', b'')


SMALL, BIG = board(320, 240), board(690, 518)
gate.shrunk = lambda b, big: BIG if big else SMALL
up, ups = [''], [0]


class Wire(fake.Wire):
    def send_file(self, chat, body, name, reply):
        ups[0] += 1
        up[0] = '%d %s %s' % (len(body), 'whole' if body == bytes(i * 7 & 255 for i in range(len(body))) else 'spoilt', name)
        return super().send_file(chat, body, name, reply)

    def photo(self, chat, i, big):
        if mode[0] == 'nophoto':
            raise tg.No('gone')
        return super().photo(chat, i, big)

    def file(self, chat, i):
        n, it = super().file(chat, i)

        def slow():
            for k, b in enumerate(it):
                while k == n // 8192 and mode[0] == 'slow':
                    time.sleep(0.05)
                yield b
        return n, slow()

    def __init__(self):
        super().__init__()
        self.rows[fake.BORIS]['unread'] = 1
        for i, kind, title, who, what, info, text, at, unread in (
                ('-5550001', 'g', 'Дача', 'Вера', 'sticker', '', '', -86400 + 3000, 0), ('5000000077', 'u', 'Виктор', 'Виктор', '', '', 'С наступающим! \U0001F384\U0001F602', -86400 * 2, 0),
                ('5000000078', 'u', 'Мария Константиновна Долгорукова', '', '', '', 'Спасибо!', -86400 * 400, 0)):
            self.talk[i] = []
            self.rows[i] = {'kind': kind, 'title': title, 'unread': unread}
            self.add(i, who, text, at, what=what, info=info, **({'mine': True, 'read': True} if not who else {}))
        self.add('-5550001', 'Вера', '', -86400 + 2000, what='joined', system=True)
        self.talk['-5550001'].sort(key=lambda m: m['time'])
        a = self.talk[fake.ALICE]
        a[0]['time'] -= 86400
        self.add(fake.ALICE, '', 'Показывает, и файл отправить можно', 4500, mine=True, read=True, reply=a[2]['id'])
        self.add(fake.ALICE, 'Алиса', 'Спасибо, вечером посмотрю \U0001F44D', 4600, edited=True)


def answer(self, path, q, body=None, old=tg.Telega.answer):
    if mode[0] == 'drop':
        keep('drop ' + path)
        raise ConnectionAbortedError
    if mode[0] == 'off':
        raise ImportError
    if mode[0] == 'hang' and path == '/g/s':
        keep('hang')
        while mode[0] == 'hang':
            time.sleep(0.1)
        raise ConnectionAbortedError
    r = old(self, path, q, body)
    keep('get %s %s -> %s' % (path, ' '.join('%s=%s' % (k, v[:24]) for k, v in sorted(q.items()) if k not in 'kde'), r[0].split(b'\n')[0][:14].decode() if isinstance(r[0], bytes) else 'file'))
    if mode[0] == 'lost':
        raise ConnectionAbortedError
    return r


def chats(self, path, q, body=None, old=gate.Handler.chats):
    try:
        if mode[0] in ('drop', 'lost') or mode[0] == 'hang' and path == '/g/s':
            gate.telega().answer(path, q, body)
    except ConnectionAbortedError:
        self.close_connection = True
        self.connection.shutdown(2)
        return
    old(self, path, q, body)


def control(ln):
    verb, _, arg = ln.partition(' ')
    t = gate.telega()
    if verb == 'wait':
        rx, end = re.compile(arg), time.time() + 40
        with lock:
            while not any(rx.search(x) for x in kept) and time.time() < end:
                lock.wait(0.2)
            return 'ok' if any(rx.search(x) for x in kept) else 'timeout'
    if verb == 'count':
        with lock:
            return str(sum(1 for x in kept if re.search(arg, x)))
    if verb == 'say':
        chat, who, text = arg.split(' ', 2)
        return str(t.wire.says(NAMES[chat], who, text))
    if verb == 'read':
        t.store.read(NAMES[arg], 1 << 40)
    elif verb == 'mode':
        mode[0] = arg if arg in ('drop', 'lost', 'off', 'hang', 'slow', 'nophoto') else 'ok'
        t.wire.st = arg if arg in ('code', 'wait') else 'ready'
    elif verb == 'up':
        return up[0]
    elif verb == 'sent':
        return str(ups[0])
    elif verb == 'file':                         # file CHAT SIZE NAME: comes from another
        chat, info = arg.split(' ', 1)
        t.wire.says(NAMES[chat], 'Борис', '', what='file', info=info)
    elif verb == 'code':
        return t.machines.code()
    elif verb == 'forget':
        t.machines.forget()
    elif verb == 'anew':
        t.store.reset()
        t.wire.fill()
    elif verb == 'last':
        m = t.wire.talk[NAMES[arg]][-1]
        return '%d %d %s' % (len(m['text']), (m.get('reply') or {}).get('id', 0), m['text'][:20])
    elif verb == 'same':
        ms = t.wire.talk[NAMES[arg]]
        return str(sum(m['text'] == ms[-1]['text'] for m in ms))
    else:
        return '?'
    keep('did ' + ln)
    return 'ok'


def serve(c):
    try:
        for ln in c.makefile('rb'):
            c.sendall((control(ln.decode().rstrip('\r\n')) + '\n').encode())
    except OSError:
        pass


def main():
    import socket
    tg.Telega.answer, gate.Handler.chats = answer, chats
    gate.wire = Wire
    k = socket.socket()
    k.bind(('127.0.0.1', 0))
    k.listen(8)
    s = gate.Server(('127.0.0.1', PORT), gate.Handler)
    threading.Thread(target=s.serve_forever, daemon=True).start()
    print('ports %d %d %s' % (PORT, k.getsockname()[1], gate.telega().machines.code()), flush=True)
    while True:
        threading.Thread(target=serve, args=(k.accept()[0],), daemon=True).start()


if __name__ == '__main__':
    main()
