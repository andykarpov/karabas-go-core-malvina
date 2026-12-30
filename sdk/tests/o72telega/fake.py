"""О72: a made-up Telegram for tools/gate/tg.py (gate.py --telegram fake.py): made-up people. As the real one it refuses: a channel one may
not write to, a wrong code, too many questions; it answers late, and what it does not know it says. The rows are as tgnet.py makes them."""
import io
import os
import threading
import time

import tg

T0 = 1798632000                                 # 2026-12-30 12:00 UTC
CLUB, NEWS, ALICE, BORIS, ME = '-1001234567890', '-1009876543210', '5000000001', '777000123', '6123456789'


class Wire:
    late = 0.0                                  # seconds an answer takes
    asked = 0                                   # questions "to Telegram"

    def __init__(self):
        self.st, self.lock, self.store = os.environ.get('O72_STATE', 'ready'), threading.Lock(), None
        self.talk = {ALICE: [], BORIS: [], CLUB: [], NEWS: [], ME: []}
        self.rows = {ALICE: {'kind': 'u', 'title': 'Алиса', 'unread': 0}, BORIS: {'kind': 'u', 'title': 'Борис', 'unread': 1},
                     CLUB: {'kind': 'g', 'title': 'Клуб ретромашин', 'unread': 12, 'pinned': True}, NEWS: {'kind': 'c', 'title': 'Новости железа', 'unread': 3, 'muted': True, 'closed': True},
                     ME: {'kind': 's', 'title': '', 'unread': 0}}
        self.next = 100
        for i in range(70):
            self.add(CLUB, 'Вера' if i % 2 else 'Борис', 'Сообщение %d' % i, i * 60)
        self.add(CLUB, 'Вера', 'Кто собирал новую ревизию?', 4300)
        self.add(CLUB, 'Борис', 'Я, вот она', 4400, reply=self.next - 1)
        self.add(CLUB, 'Борис', '', 4460, what='photo', info='1280 960')
        self.add(CLUB, 'Борис', '', 4470, what='file', info='421888 gerbers.zip')
        self.add(ALICE, 'Алиса', 'Привет! Ты пишешь с той самой машины?', 4000)
        self.add(ALICE, '', 'Да, 68000 и своя система', 4120, mine=True, read=True)
        self.add(ALICE, 'Алиса', 'Ничего себе.\nА картинки она показывает?', 4300)
        self.add(BORIS, 'Борис', '', 3000, what='voice', info='14')
        self.add(NEWS, 'Новости железа', 'Вышла новая ревизия', 2000)
        self.add(ME, '', 'список покупок', 1000, mine=True, read=True)

    def add(self, chat, who, text, at, **k):
        r = k.pop('reply', 0)
        m = {'id': self.next, 'who': who, 'text': text, 'time': T0 + at, **k}
        if r:
            o = next((x for x in self.talk[chat] if x['id'] == r), None)
            m['reply'] = {'id': r, 'who': o['who'], 'what': o.get('what'), 'text': o['text']} if o else {'id': r, 'who': '…'}
        self.next += 1
        self.talk[chat].append(m)
        return m

    # ------------------------------------------------ what tg.py asks for
    def start(self, store):
        self.store = store
        self.fill()

    def fill(self):
        for i, c in self.rows.items():
            self.store.chat({'id': i, **c, 'last': self.talk[i][-1] if self.talk[i] else None})

    def state(self):
        return self.st

    def key(self, i, h):
        if len(h) != 32:
            raise tg.No('key')
        self.st = 'phone'

    def phone(self, n):
        if n == '+000':
            raise tg.No('wait 86000')
        if len(n) < 8:
            raise tg.No('phone')
        self.st = 'code'

    def code(self, c):
        if c == '00000':
            self.st = 'phone'                   # as Telegram: the old code is over, a new one is to be asked
            raise tg.No('late')
        if c != '12345':
            raise tg.No('code')
        self.st = 'password'

    def password(self, p):
        if p != 'one two':
            raise tg.No('password')
        self.st = 'ready'

    def back(self):
        self.st = 'phone' if self.st in ('code', 'password') else 'key'

    def leave(self):
        self.st = 'phone'
        self.store.reset()

    def think(self, chat):
        with self.lock:
            Wire.asked += 1
        time.sleep(self.late)
        if chat not in self.talk:
            raise tg.No('gone')

    def history(self, chat, before, n):
        self.think(chat)
        return [dict(m) for m in self.talk[chat] if not before or m['id'] < before][-n:]

    def about(self, chat):
        self.think(chat)
        k = self.rows[chat]['kind']
        return k, {ALICE: T0 + 4400, BORIS: -1, CLUB: 148, NEWS: 20500}.get(chat, 0)

    def seen(self, chat, upto):
        self.think(chat)
        self.rows[chat]['unread'] = 0
        self.store.chat({'id': chat, 'unread': 0})

    def send(self, chat, text, reply, **k):
        self.think(chat)
        if self.rows[chat].get('closed'):
            raise tg.No('no')
        if text == 'flood':
            raise tg.No('wait 30')
        if text == 'break':
            raise RuntimeError('the connection went')
        with self.lock:
            m = self.add(chat, '', text, 5000 + self.next, mine=True, reply=reply, **k)
        self.told(chat, m)
        return m['id']

    def send_file(self, chat, body, name, reply):
        return self.send(chat, '', reply, what='file', info='%d %s' % (len(body), name))

    def photo(self, chat, i, big):
        self.think(chat)
        self.find(chat, i, 'photo')
        from PIL import Image, ImageDraw
        im = Image.new('RGB', (1280, 960), (120, 96, 74))
        ImageDraw.Draw(im).rectangle((160, 160, 1120, 800), fill=(28, 96, 66))
        o = io.BytesIO()
        im.save(o, 'JPEG')
        return o.getvalue()

    def file(self, chat, i):
        self.think(chat)
        n = int(self.find(chat, i, 'file')['info'].split()[0])
        return n, (bytes((k + j) & 255 for j in range(min(4096, n - k))) for k in range(0, n, 4096))

    def find(self, chat, i, what):
        for m in self.talk[chat]:
            if m['id'] == i and m.get('what') == what:
                return m
        raise tg.No('gone')

    # ------------------------------------------------ what happens by itself
    def told(self, chat, m):
        self.store.message(chat, dict(m))
        self.store.chat({'id': chat, 'last': m, 'unread': self.rows[chat]['unread']})

    def says(self, chat, who, text, **k):
        with self.lock:
            m = self.add(chat, who, text, 5000 + self.next, **k)
            self.rows[chat]['unread'] += 1
        self.told(chat, m)
        return m['id']
