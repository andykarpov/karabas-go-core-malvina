"""О72: «Телега» (Telega, Malvina OS): the chats of Telegram for the machine, in lines of text over plain GET. What Telegram says is kept here
in memory; the machine asks for what changed since it asked last, so its questions are no questions to Telegram. The one that talks to
Telegram is tgnet.py (Telethon), in the tests fake.py: "the wire" below. Nothing of Telegram is imported here.

  GET /g/v                                   "TG 1 STATE": off (no Telethon), key, phone, code, password (what the sign-in waits for), wait, ready
  GET /g/pair?c=CODE[&w=NAME]                "TG token HEX": the code of the gateway's page, once
  with k=TOKEN:
  GET /g/s?e=EPOCH&a=SEQ[&c=CHAT]            what changed after SEQ: the chats, the messages of CHAT
  GET /g/h?c=CHAT[&b=MESSAGE][&n=20]         the last messages, or the ones before MESSAGE
  GET /g/i?c=CHAT                            "i KIND NUMBER": user seen at (0: "recently"), online -1; group, channel: members
  GET /g/m?e=EPOCH&c=CHAT&q=NONCE&i=PART&n=PARTS&d=BASE64URL[&r=MESSAGE]   a text to send, in parts (the ZiFi32's address: 1023 bytes)
  POST /g/u?e=EPOCH&c=CHAT&q=NONCE&w=NAME[&r=MESSAGE]   a file to send
  GET /g/r?c=CHAT&m=MESSAGE                  read up to it
  GET /g/u?e=EPOCH&c=CHAT&q=NONCE            did it go? as the POST answers; "TG part": the file is not here, send it (again)
  GET /g/p?c=CHAT&m=MESSAGE[&b=1]            the picture: "TG data BYTES", a line's end, a PNG as /i makes it
  GET /g/f?c=CHAT&m=MESSAGE                  the file, after the same line

An answer begins with "TG ok EPOCH SEQ UNREAD MORE NOW" (MORE 1: ask again at once; NOW: this computer's wall clock), else one line says why: "TG token" (not paired), "TG code"
(wrong, or over), "TG again" (the gateway started anew: begin from SEQ 0; nothing was sent), "TG login", "TG off" (no Telethon there), "TG net", "TG wait SECONDS", "TG no"
(not allowed), "TG gone", "TG big", "TG part" (the parts are not whole), "TG busy" (still being done: ask the same again), "TG bad".
  c ID KIND FLAGS UNREAD TIME TAB title TAB who TAB what TAB info TAB text     a chat: KIND u g c s (saved), - (no more); FLAGS 1 pinned, 2 muted,
                                                                4 one may not write there; then its last message
  m ID FLAGS TIME REPLY TAB who TAB what TAB info TAB rwho TAB rwhat TAB rtext TAB text    FLAGS 1 mine, 2 read, 4 edited, 8 a word of the system
  d ID                                                        a message deleted
WHO: "" is the account's own, "…" a name not known. WHAT: "" text, photo W H, file SIZE NAME, sticker SIGN, voice S, audio S, video S, round S, gif, poll, place, contact NAME, call S, other; of the system: pin, joined,
left, added NAMES, removed NAME, title NEW, created TITLE, newphoto, call S, other; none of these: its words are in the text.
IDs are to be kept as text (chats: up to 16 digits and a sign). TIME: seconds since 1970 by this computer's wall clock. A line's end, a tab and
a backslash in a field are escaped by a backslash."""
import base64
import binascii
import collections
import hashlib
import hmac
import json
import os
import re
import secrets
import sys
import threading
import time
import unicodedata

CODE_LIFE, CODE_TRIES = 300, 5
MOST, KEEP, NONCES = 14000, 300, 200            # bytes of an answer (at least a row), messages kept of a chat, sendings remembered
TEXT, PARTS, FILE = 4096, 64, 50 << 20          # a text: UTF-16 units, as Telegram counts
ID = re.compile(r'-?[0-9]{1,19}')
HEX = re.compile(r'[0-9a-f]{8,32}')
VARIANT = range(0xFE00, 0xFE10)                 # the signs that only choose the look of the one before


class File:
    """the line before the file, the file's pieces; closed as they are"""
    def __init__(self, ln, it):
        self.ln, self.it = ln, it

    def __iter__(self):
        yield self.ln
        yield from self.it

    def close(self):
        if hasattr(self.it, 'close'):
            self.it.close()


class No(Exception):
    '''what comes instead: "TG code detail"'''


# ---------------------------------------------------------------- what is kept on the disk: only for this user of the computer
def home():
    if sys.platform == 'win32':
        d = os.path.join(os.environ.get('APPDATA') or os.path.expanduser('~'), 'Malvina Gate')
    elif sys.platform == 'darwin':
        d = os.path.expanduser('~/Library/Application Support/Malvina Gate')
    else:
        d = os.path.join(os.environ.get('XDG_CONFIG_HOME') or os.path.expanduser('~/.config'), 'malvina-gate')
    os.makedirs(d, mode=0o700, exist_ok=True)
    if os.name != 'nt':
        os.chmod(d, 0o700)
    return d


def load(name):
    try:
        with open(os.path.join(home(), name), encoding='utf-8') as f:
            r = json.load(f)
        return r if isinstance(r, dict) else {}
    except (OSError, ValueError):
        return {}


def save(name, what):
    p = os.path.join(home(), name)
    t = '%s.%s' % (p, secrets.token_hex(4))
    fd = os.open(t, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
    with os.fdopen(fd, 'w', encoding='utf-8') as f:
        json.dump(what, f)
    os.replace(t, p)


def sha(s):
    return hashlib.sha256(s.encode()).hexdigest()


class Machines:
    """who may ask: the codes of the page and the tokens given for them (only their sums are kept)"""
    lock = threading.Lock()

    def code(self):
        """a new code: the old one is over"""
        c = '%08d' % secrets.randbelow(10 ** 8)
        with self.lock:
            save('pair.json', {'sum': sha(c), 'till': time.time() + CODE_LIFE, 'left': CODE_TRIES})
        return c

    def waits(self):
        p = load('pair.json')
        return p.get('left', 0) > 0 and p.get('till', 0) > time.time()

    def pair(self, c, name):
        with self.lock:
            p = load('pair.json')
            if p.get('left', 0) <= 0 or p.get('till', 0) < time.time():
                raise No('code')
            if not hmac.compare_digest(p['sum'], sha(re.sub('[^0-9]', '', c))):
                p['left'] -= 1
                save('pair.json', p)
                raise No('code')
            save('pair.json', {})
            t = secrets.token_hex(16)
            m = load('machines.json')
            m[sha(t)] = {'name': clean(name)[:40], 'since': int(time.time())}
            save('machines.json', m)
        return t

    def known(self, t):
        return bool(HEX.fullmatch(t or '')) and sha(t) in load('machines.json')

    def all(self):
        return list(load('machines.json').values())

    def forget(self):
        with self.lock:
            save('machines.json', {})
            save('pair.json', {})


# ---------------------------------------------------------------- the lines
def clean(s):
    """no controls, nothing that turns the direction of a line or has no shape of its own"""
    return ''.join(c for c in s if c in '\n\t' or not (unicodedata.category(c) in ('Cc', 'Cf', 'Cs') or ord(c) in VARIANT))


def field(s):
    return clean(str(s or '')).replace('\\', '\\\\').replace('\n', '\\n').replace('\t', '\\t')


def now():
    return wall(time.time())


def wall(t):
    """seconds by this computer's wall clock: Malvina's may know no zone"""
    try:
        return int(t) + int(time.localtime(t).tm_gmtoff) if t else 0
    except (OSError, OverflowError, ValueError):
        return 0


def told(m):
    return '%s\t%s\t%s' % (field(m.get('who')), field(m.get('what')), field(m.get('info')))


def message_line(m):
    if m.get('gone'):
        return 'd %d' % m['id']
    r = m.get('reply') or {}
    return 'm %d %d %d %d\t%s\t%s\t%s\t%s\t%s' % (m['id'], (1 if m.get('mine') else 0) | (2 if m.get('read') else 0) | (4 if m.get('edited') else 0) | (8 if m.get('system') else 0),
                                                 wall(m.get('time')), r.get('id') or 0, told(m), field(r.get('who')), field(r.get('what')), field((r.get('text') or '')[:120]), field(m.get('text')))


def chat_line(c):
    m = c.get('last') or {}
    return 'c %s %s %d %d %d\t%s\t%s\t%s' % (c['id'], c.get('kind') or 'u', (1 if c.get('pinned') else 0) | (2 if c.get('muted') else 0) | (4 if c.get('closed') else 0),
                                             c.get('unread') or 0, wall(m.get('time')), field(c.get('title')), told(m), field((m.get('text') or '')[:120].replace('\n', ' ')))


# ---------------------------------------------------------------- what is known of the chats
class Store:
    """the wire calls chat, message, read, deleted, reset; every change has the next number, the machine asks from the last it saw"""

    def __init__(self):
        self.lock = threading.RLock()
        self.reset()

    def reset(self):
        """something may have been missed: the machine begins anew"""
        with self.lock:
            self.epoch, self.seq = secrets.token_hex(4), 0
            self.chats = {}                     # id -> row
            self.ver = {}                       # id -> the number of its last change
            self.talk = {}                      # id -> {message id: message}: the chats that were opened, whole from the oldest kept to the newest

    def touch(self):
        self.seq += 1
        return self.seq

    def chat(self, c):
        """a chat as it is now (all of it, or what changed)"""
        with self.lock:
            i = str(c['id'])
            self.chats[i] = {**self.chats.get(i, {}), **c, 'id': i}
            self.ver[i] = self.touch()

    def message(self, chat, m, new=True):
        """a message come or changed; its chat's row is told apart (chat())"""
        with self.lock:
            t = self.talk.get(str(chat))
            if t is None or not new and m['id'] not in t:
                return
            old = t.get(m['id']) or {}
            t[m['id']] = {**m, 'read': m.get('read') or old.get('read'), 'ver': self.touch()}
            for i in sorted(t)[:-KEEP]:
                del t[i]

    def read(self, chat, upto):
        """my messages up to this one were read"""
        with self.lock:
            for i, m in self.talk.get(str(chat), {}).items():
                if i <= upto and m.get('mine') and not m.get('read'):
                    m['read'], m['ver'] = True, self.touch()

    def deleted(self, chat, ids):
        """chat None: Telegram does not say where; the numbers are common to all but the channels (-10**12 - ID)"""
        with self.lock:
            for c, t in self.talk.items():
                if c == str(chat) or chat is None and int(c) > -10 ** 12:
                    for i in ids:
                        if i in t:
                            t[i] = {'id': i, 'gone': True, 'ver': self.touch()}

    def head(self, seq=None, more=0):
        return 'TG ok %s %d %d %d %d' % (self.epoch, self.seq if seq is None else seq, sum(1 for c in self.chats.values() if c.get('unread') and not c.get('muted')), more, now())

    def since(self, epoch, seq, chat):
        with self.lock:
            if seq and epoch != self.epoch or seq > self.seq:
                raise No('again')
            rows = [(self.ver[i], chat_line(c)) for i, c in self.chats.items() if self.ver[i] > seq]
            rows += [(m['ver'], message_line(m)) for m in self.talk.get(chat, {}).values() if m['ver'] > seq]
            rows.sort()
            out, size = [], 0
            for v, ln in rows:
                n = len(ln.encode()) + 1
                if out and size + n > MOST:
                    return '\n'.join([self.head(seq, 1)] + out) + '\n'
                out.append(ln)
                size += n
                seq = v
            return '\n'.join([self.head()] + out) + '\n'

    def page(self, ms):
        """messages, the newest kept when they are too many for an answer"""
        out, size = [], 0
        for m in sorted(ms, key=lambda m: -m['id']):
            if m.get('gone'):
                continue
            ln = message_line(m)
            size += len(ln.encode()) + 1
            if out and size > MOST:
                break
            out.append(ln)
        return '\n'.join([self.head()] + out[::-1]) + '\n'


class Telega:
    def __init__(self, wire):
        self.wire, self.store, self.machines = wire, Store(), Machines()
        self.sent = collections.OrderedDict()   # (token, nonce) -> [event, the answer]
        self.parts = collections.OrderedDict()  # (token, nonce) -> {part: bytes}
        self.lock = threading.Lock()
        self.opening = threading.Lock()
        wire.start(self.store)

    def state(self):
        return self.wire.state()

    def answer(self, path, q, body=None):
        """(bytes, the type); a file: (iterator, the type, its size)"""
        try:
            return self.asked(path, q, body)
        except No as e:
            return ('TG %s\n' % e).encode(), 'text/plain; charset=utf-8'

    def asked(self, path, q, body):
        def text(s):
            return s.encode(), 'text/plain; charset=utf-8'

        def num(k):
            return int(q[k]) if re.fullmatch('[0-9]{1,18}', q.get(k) or '') else 0

        if path == '/g/v':
            return text('TG 1 %s\n' % self.state())
        if path == '/g/pair':
            return text('TG token %s\n' % self.machines.pair(q.get('c', ''), q.get('w', '')))
        if not self.machines.known(q.get('k')):
            raise No('token')
        if self.state() != 'ready':
            raise No('net' if self.state() == 'wait' else 'login')
        chat = q.get('c', '')
        if chat and not ID.fullmatch(chat):
            raise No('bad')
        if path == '/g/s':
            return text(self.store.since(q.get('e'), num('a'), chat))
        if not chat:
            raise No('bad')
        if path == '/g/h':
            return text(self.history(chat, num('b'), min(max(num('n') or 20, 1), 50)))
        if path == '/g/i':
            kind, n = self.wire.about(chat)
            return text(self.store.head() + '\ni %s %d\n' % (kind, wall(n) if kind == 'u' and n > 0 else n))
        if path == '/g/r':
            self.wire.seen(chat, num('m'))
            return text(self.store.head() + '\n')
        if path in ('/g/m', '/g/u'):
            return text(self.send(path, q, chat, num, body))
        if path == '/g/p':
            import gate
            big = q.get('b') == '1'
            b = self.wire.photo(chat, num('m'), big)
            try:
                b = gate.shrunk(b, big)
            except gate.Gone:                   # not a picture Pillow can read
                raise No('gone')
            return b'TG data %d\n' % len(b) + b, 'application/octet-stream'
        if path == '/g/f':
            size, it = self.wire.file(chat, num('m'))
            ln = b'TG data %d\n' % size         # a file may begin with "TG gone" itself
            return File(ln, it), 'application/octet-stream', len(ln) + size
        raise No('bad')

    def history(self, chat, before, n):
        s = self.store
        if before:
            with s.lock:
                t = s.talk.get(chat, {})
                old = sorted(i for i in t if i < before)
                if len(old) >= n:
                    return s.page([t[i] for i in old[-n:]])
            ms = self.wire.history(chat, before, n)
            with s.lock:
                t = s.talk.get(chat)
                if t and before == min(t) and len(t) + len(ms) <= KEEP:         # joins on to what is kept: its changes will be told
                    for m in ms:
                        t[m['id']] = {**m, 'ver': 0}
                return s.page(ms)
        with self.opening:                      # one at a time: two openings would undo each other
            with s.lock:
                t = s.talk.get(chat)
                if t is not None:
                    return s.page([t[i] for i in sorted(t)[-n:]])
                epoch, s.talk[chat] = s.epoch, {}       # what comes while Telegram is asked is kept already
            try:
                ms = self.wire.history(chat, 0, n)
            except BaseException:
                with s.lock:
                    if s.epoch == epoch:
                        s.talk.pop(chat, None)
                raise
            with s.lock:
                if s.epoch != epoch:
                    raise No('again')
                t = s.talk[chat]
                for m in ms:
                    t.setdefault(m['id'], {**m, 'ver': 0})
                return s.page(t.values())

    # ---------------------------------------------------------------- sending: a question asked twice sends once
    def send(self, path, q, chat, num, body):
        nonce, reply = q.get('q') or '', num('r')
        if not HEX.fullmatch(nonce):
            raise No('bad')
        key = (sha(q['k']), nonce)
        with self.lock:
            done = self.sent.get(key)
        if done:
            return self.wait(done)
        if q.get('e') != self.store.epoch:      # a new gateway does not remember what the old one sent
            raise No('again')
        if path == '/g/u':
            name = ''.join('_' if c in '/:*?"<>|' or c == chr(92) else c for c in clean(q.get('w') or '') if c not in '\n\t')[-100:].strip(' .') or 'file'
            if body is None:                    # only asked
                raise No('part')
            if body is False:
                raise No('big')
            if not body:                        # Telegram takes no empty file
                raise No('bad')

            def work():
                return self.wire.send_file(chat, body, name, reply)
        else:
            whole = self.gather(key, num('i'), num('n'), q.get('d') or '')
            if whole is None:
                return self.store.head() + '\n'
            if not whole.strip():
                raise No('bad')
            if len(whole.encode('utf-16-le')) // 2 > TEXT:
                raise No('big')

            def work():
                return self.wire.send(chat, whole, reply)
        with self.lock:
            done = self.sent.get(key)           # the same question may have come twice at once
            if not done:
                done = self.sent[key] = [threading.Event(), None]
                self.parts.pop(key, None)
                for k in list(self.sent)[:-NONCES]:
                    if self.sent[k][0].is_set():
                        del self.sent[k]
                threading.Thread(target=self.do, args=(done, work), daemon=True).start()
        return self.wait(done)

    def do(self, done, work):
        try:
            done[1] = 'sent %d' % work()
        except No as e:
            done[1] = str(e)
        except Exception:                       # it may have gone out: the machine must not send it again by itself
            done[1] = 'net'
        done[0].set()

    def wait(self, done):
        if not done[0].wait(20):
            raise No('busy')
        if not done[1].startswith('sent '):
            raise No(done[1])
        return 'TG %s\n' % done[1]

    def gather(self, key, i, n, d):
        """a part of a text: the whole one when all have come"""
        try:
            b = base64.b64decode(d + '=' * (-len(d) % 4), b'-_', validate=True)
        except (binascii.Error, ValueError):
            raise No('part')
        if not 1 <= i <= n <= PARTS:
            raise No('part')
        with self.lock:
            p = self.parts.setdefault(key, {})
            p[i] = b
            for k in list(self.parts)[:-16]:    # texts given up half way
                del self.parts[k]
            if i < n:
                return None
            if sorted(p) != list(range(1, n + 1)):
                raise No('part')
            try:
                return clean(b''.join(p[k] for k in range(1, n + 1)).decode())
            except UnicodeDecodeError:
                raise No('part')


# ---------------------------------------------------------------- signing in: a word of the page (app.py) or of the terminal
STEPS = {'key': ('id', 'hash'), 'phone': ('phone',), 'code': ('code',), 'password': ('password',)}


def step(wire, what, v):
    """one step of the sign-in; No says what is wrong"""
    v = {k: str(v.get(k) or '').strip() for k in STEPS[what]} if what != 'password' else v      # a password as it is
    if what != wire.state():
        raise No('again')
    if what == 'key':
        if not re.fullmatch('[0-9]{3,12}', v['id']) or not re.fullmatch('[0-9a-fA-F]{32}', v['hash']):
            raise No('key')
        wire.key(int(v['id']), v['hash'].lower())
    elif what == 'phone':
        p = re.sub('[^0-9]', '', v['phone'])
        if not p:
            raise No('phone')
        wire.phone('+' + p)
    elif what == 'code':
        wire.code(re.sub('[^0-9A-Za-z]', '', v['code']))
    else:
        wire.password(str(v.get('password') or ''))


def terminal(wire):
    """the sign-in without a page: gate.py --telegram-login"""
    import getpass
    ask = {'id': 'api_id (https://my.telegram.org): ', 'hash': 'api_hash: ', 'phone': 'Phone number, +...: ', 'code': 'The code that came in Telegram: ', 'password': 'Password (two-step verification): '}
    wire.start(Store())
    while True:
        s = wire.state()
        if s == 'wait':
            time.sleep(0.2)
        elif s not in STEPS:
            print('Telegram: signed in' if s == 'ready' else 'Telegram: not possible here (is Telethon installed?)')
            return s == 'ready'
        else:
            try:
                step(wire, s, {k: (getpass.getpass if k in ('hash', 'password') else input)(ask[k]) for k in STEPS[s]})
            except No as e:
                print('Telegram: no (%s)' % e)
                if str(e).startswith('wait'):
                    return False
