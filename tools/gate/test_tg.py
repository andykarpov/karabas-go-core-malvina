#!/usr/bin/env python3
"""О72: tg.py by HTTP with a made-up Telegram (sdk/tests/o72telega/fake.py): pairing, changes, history, sending once. test_tg.py (exit 1: wrong). ~3 s"""
import base64
import os
import re
import sys
import tempfile
import threading
import time
import urllib.parse
import urllib.request

HOME = tempfile.TemporaryDirectory(ignore_cleanup_errors=True)
os.environ.update(XDG_CONFIG_HOME=HOME.name, APPDATA=HOME.name, HOME=HOME.name)
if hasattr(time, 'tzset'):
    os.environ['TZ'] = 'UTC-1'                  # an hour east: the wall clock is told
    time.tzset()
EAST = 3600 if hasattr(time, 'tzset') else time.localtime(1798632000).tm_gmtoff       # Windows: its own zone
import gate     # noqa: E402
import tg       # noqa: E402

gate.ARGS.telegram = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'sdk', 'tests', 'o72telega', 'fake.py')
srv = gate.Server(('127.0.0.1', 0), gate.Handler)
threading.Thread(target=srv.serve_forever, daemon=True).start()
T, W = gate.telega(), gate.telega().wire
sys.stdout, OUT = open(os.path.join(HOME.name, 'log.txt'), 'w', encoding='utf-8'), sys.stdout
bad = n = 0
BS, NL, TAB = chr(92), chr(10), chr(9)
CLUB, NEWS, ALICE, BORIS, ME = '-1001234567890', '-1009876543210', '5000000001', '777000123', '6123456789'


def check(what, got, want=True):
    global bad, n
    n += 1
    if got != want:
        bad += 1
        print('test_tg: %s: %r, not %r  WRONG' % (what, got, want), file=OUT)


def raw(path, body=None, **q):
    u = 'http://127.0.0.1:%d%s?%s' % (srv.server_address[1], path, urllib.parse.urlencode(q))
    with urllib.request.urlopen(urllib.request.Request(u, data=body), timeout=60) as r:
        return r.read()


K = ''


def ask(path, body=None, **q):
    return raw(path, body, k=K, **q).decode()


def head(a):
    """(epoch, seq, unread, more), the lines after it"""
    ln = a.split(NL)
    m = re.fullmatch('TG ok ([0-9a-f]{8}) ([0-9]+) ([0-9]+) ([01]) ([0-9]+)', ln[0])
    if m and abs(int(m[5]) - time.time() - time.localtime().tm_gmtoff) > 5:
        return 'the wall clock: ' + ln[0], []
    return ((m[1], int(m[2]), int(m[3]), int(m[4])) if m else ln[0]), ln[1:-1]


def msgs(lines):
    return [(int(x.split(' ')[1]), x.split(TAB)[-1]) for x in lines if x[0] == 'm']


# ---------------------------------------------------------------- pairing
check('is it there', raw('/g/v'), b'TG 1 ready' + NL.encode())
check('not paired', ask('/g/s', a=0), 'TG token' + NL)
check('no code yet', raw('/g/pair', c='00000000'), b'TG code' + NL.encode())
code = T.machines.code()
wrong = '%08d' % ((int(code) + 1) % 10 ** 8)
for _ in range(5):
    check('a wrong code', raw('/g/pair', c=wrong), b'TG code' + NL.encode())
check('five wrong ones: the right one is over too', raw('/g/pair', c=code), b'TG code' + NL.encode())
code = T.machines.code()
second = T.machines.code()
check('a new code: the old one is over', raw('/g/pair', c=code), b'TG code' + NL.encode())
tg.CODE_LIFE, life = -1, tg.CODE_LIFE
late = T.machines.code()
tg.CODE_LIFE = life
check('too late', raw('/g/pair', c=late), b'TG code' + NL.encode())
code = T.machines.code()
a = raw('/g/pair', c=code[:4] + ' ' + code[4:], w='Malvina').decode()
K = a.split()[-1]
check('paired', bool(re.fullmatch('TG token [0-9a-f]{32}' + NL, a)))
check('a code is good once', raw('/g/pair', c=code), b'TG code' + NL.encode())
kept = ''.join(open(os.path.join(tg.home(), f), encoding='utf-8').read() for f in os.listdir(tg.home()))
check('neither the token nor the code is on the disk', K in kept or code in kept, False)
if os.name != 'nt':
    check('only for its user', [oct(os.stat(p).st_mode & 0o777) for p in (tg.home(), os.path.join(tg.home(), 'machines.json'))], ['0o700', '0o600'])
check('its name', [m['name'] for m in T.machines.all()], ['Malvina'])

# ---------------------------------------------------------------- the chats
h, rows = head(ask('/g/s', a=0))
check('the chats', (len(rows), h[2], h[3]), (5, 2, 0))
club = next(r for r in rows if CLUB in r)
check('a row', club.split(TAB), ['c %s g 1 12 %d' % (CLUB, 1798632000 + 4470 + EAST), 'Клуб ретромашин', 'Борис', 'file', '421888 gerbers.zip', ''])
check('a channel: closed, muted', next(r for r in rows if NEWS in r).split(' ')[2:4], ['c', '6'])
asked = W.asked
E, S = h[0], h[1]
for _ in range(20):
    h, rows = head(ask('/g/s', e=E, a=S))
check('nothing new: nothing', (h, rows), ((E, S, 2, 0), []))
check('and Telegram is not asked', W.asked, asked)

# ---------------------------------------------------------------- a chat opened
h, rows = head(ask('/g/h', c=CLUB, n=20))
m = msgs(rows)
check('the last twenty, the old ones first', (len(m), m == sorted(m)), (20, True))
r = next(x for x in rows if 'Я, вот она' in x).split(TAB)
check('a reply', r[1:], ['Борис', '', '', 'Вера', '', 'Кто собирал новую ревизию?', 'Я, вот она'])
check('a photo', next(x for x in rows if 'photo' in x).split(TAB)[2:4], ['photo', '1280 960'])
check('an escaped line', next(x for x in head(ask('/g/h', c=ALICE))[1] if 'Ничего' in x).split(TAB)[-1], 'Ничего себе.' + BS + 'nА картинки она показывает?')
asked = W.asked
check('opened again: from here', (msgs(head(ask('/g/h', c=CLUB, n=20))[1]) == m, W.asked), (True, asked))
old = msgs(head(ask('/g/h', c=CLUB, b=m[0][0], n=30))[1])
check('the ones before', (len(old), old[-1][0] < m[0][0]), (30, True))
older = msgs(head(ask('/g/h', c=CLUB, b=old[0][0], n=50))[1])
check('to the first', (len(older), older[0][1], msgs(head(ask('/g/h', c=CLUB, b=older[0][0]))[1])), (24, 'Сообщение 0', []))
check('all of them once', sorted({x[0] for x in m + old + older}), [x['id'] for x in W.talk[CLUB]])

# ---------------------------------------------------------------- what happens
E, S = head(ask('/g/s', a=0))[0][:2]
ask('/g/h', c=NEWS)
check('what was opened is not told again', head(ask('/g/s', e=E, a=S, c=NEWS))[1], [])
new = W.says(CLUB, 'Вера', 'Красота')
h, rows = head(ask('/g/s', e=E, a=S, c=CLUB))
check('a new one', (msgs(rows), [x.split(' ')[4] for x in rows if x[0] == 'c']), ([(new, 'Красота')], ['13']))
S = h[1]
check('of another chat: its row only', (W.says(BORIS, 'Борис', 'Ау') and [x[0] for x in head(ask('/g/s', e=E, a=S, c=CLUB))[1]]), ['c'])
S = head(ask('/g/s', e=E, a=S))[0][1]
T.store.message(CLUB, {**W.talk[CLUB][-1], 'text': 'Красота!', 'edited': True}, new=False)
h, rows = head(ask('/g/s', e=E, a=S, c=CLUB))
check('edited', (msgs(rows), rows[0].split(' ')[2]), ([(new, 'Красота!')], '4'))
T.store.message(CLUB, {'id': 1, 'text': 'before what is kept'}, new=False)
check('edited, but not kept: nothing', head(ask('/g/s', e=E, a=h[1], c=CLUB))[1], [])
a1 = W.says(ALICE, 'Алиса', 'раз')
S = head(ask('/g/s', e=E, a=0))[0][1]
T.store.deleted(None, [a1, new])
check('deleted in a talk of two', head(ask('/g/s', e=E, a=S, c=ALICE))[1], ['d %d' % a1])
check('a channel has numbers of its own', head(ask('/g/s', e=E, a=S, c=CLUB))[1], [])
T.store.deleted(CLUB, [new])
check('deleted there', head(ask('/g/s', e=E, a=S, c=CLUB))[1], ['d %d' % new])
check('and gone from the talk', new in [x[0] for x in msgs(head(ask('/g/h', c=CLUB))[1])], False)
ask('/g/r', c=CLUB, m=new)
check('read', next(x for x in head(ask('/g/s', e=E, a=S))[1] if CLUB in x).split(' ')[4], '0')
check('who is there', [ask('/g/i', c=c).split(NL)[1] for c in (ALICE, BORIS, CLUB, ME)], ['i u %d' % (1798632000 + 4400 + EAST), 'i u -1', 'i g 148', 'i s 0'])

# ---------------------------------------------------------------- sending
N = 0


def send(chat, text, nonce=None, part=600, e=None, **q):
    global N
    N += 1
    b = text.encode()
    ps = [b[i:i + part] for i in range(0, len(b), part)] or [b'']
    nonce = nonce or '%016x' % N
    for i, p in enumerate(ps):
        a = ask('/g/m', e=e or E, c=chat, q=nonce, i=i + 1, n=len(ps), d=base64.urlsafe_b64encode(p).decode().rstrip('='), **q)
    return a.strip()


S = head(ask('/g/s', e=E, a=0))[0][1]
a = send(ALICE, 'Да, показывает', 'aa' * 8)
i = int(a.split()[-1])
check('sent', a, 'TG sent %d' % W.talk[ALICE][-1]['id'])
check('the same question again: the same answer, sent once', (send(ALICE, 'Да, показывает', 'aa' * 8), sum(x['text'] == 'Да, показывает' for x in W.talk[ALICE])), (a, 1))
rows = head(ask('/g/s', e=E, a=S, c=ALICE))[1]
check('told as mine, not read yet', next(x for x in rows if x[0] == 'm').split(' ')[:3], ['m', str(i), '1'])
S = head(ask('/g/s', e=E, a=0))[0][1]
T.store.read(ALICE, i)
check('read by the other', [x.split(' ')[:3] for x in head(ask('/g/s', e=E, a=S, c=ALICE))[1]], [['m', str(i), '3']])
gather = T.gather
T.gather = lambda *a: (gather(*a), time.sleep(0.2))[0]              # all four past the first look
got = []
ts = [threading.Thread(target=lambda: got.append(send(ALICE, 'дважды сразу', 'bb' * 8))) for _ in range(4)]
[x.start() for x in ts]
[x.join() for x in ts]
T.gather = gather
check('four at once: sent once', (len(set(got)), got[0][:8], sum(x['text'] == 'дважды сразу' for x in W.talk[ALICE])), (1, 'TG sent ', 1))
long = 'Ж' * 4096
check('the longest: in fourteen parts', (send(ALICE, long)[:8], W.talk[ALICE][-1]['text'] == long), ('TG sent ', True))
u = '/g/m?k=%s&e=%s&c=%s&q=%s&i=14&n=14&r=%d&d=%s' % ('f' * 32, E, CLUB, 'f' * 32, 2 ** 31, base64.urlsafe_b64encode(bytes(600)).decode())
check('a part and the ZiFi32: 1023 bytes', len('http://192.168.100.100:80590' + u) <= 1023)
check('longer', send(ALICE, long + 'Ж'), 'TG big')
check('a letter cut between two parts', (send(ALICE, 'абв', part=1)[:8], W.talk[ALICE][-1]['text']), ('TG sent ', 'абв'))
one = base64.urlsafe_b64encode(b'x').decode().rstrip('=')
ask('/g/m', e=E, c=ALICE, q='cc' * 8, i=1, n=3, d=one)
k = len(W.talk[ALICE])
check('a part lost: not sent', (ask('/g/m', e=E, c=ALICE, q='cc' * 8, i=3, n=3, d=one).strip(), len(W.talk[ALICE])), ('TG part', k))
ask('/g/m', e=E, c=ALICE, q='cc' * 8, i=2, n=3, d=one)
check('  it comes: sent', ask('/g/m', e=E, c=ALICE, q='cc' * 8, i=3, n=3, d=one)[:8], 'TG sent ')
check('junk', [ask('/g/m', e=E, c=ALICE, q=q, i=i, n=x, d=d).strip() for q, i, x, d in (('zz', 1, 1, 'eA'), ('dd' * 8, 2, 1, 'eA'), ('dd' * 8, 1, 99, 'eA'), ('dd' * 8, 1, 1, '!!'), ('dd' * 8, 1, 1, '_w'), ('de' * 8, 1, 1, ''))],
      ['TG bad', 'TG part', 'TG part', 'TG part', 'TG part', 'TG bad'])
r = send(CLUB, 'Да', r=W.talk[CLUB][-1]['id'])
check('a reply goes with it', W.talk[CLUB][-1]['reply']['id'], W.talk[CLUB][-2]['id'])
check('a channel: no', send(NEWS, 'я'), 'TG no')
check('too many', send(ALICE, 'flood'), 'TG wait 30')
check('the connection went: not known, and not sent again', (send(ALICE, 'break', 'ee' * 8), send(ALICE, 'other', 'ee' * 8), W.talk[ALICE][-1]['text']), ('TG net', 'TG net', 'xxx'))
check('another run of the gateway: not sent', (send(ALICE, 'x', e='00000000'), W.talk[ALICE][-1]['text']), ('TG again', 'xxx'))
check('not a chat', (send('12345', 'x'), send('../x', 'x')), ('TG gone', 'TG bad'))

# ---------------------------------------------------------------- pictures, files
p = next(x['id'] for x in W.talk[CLUB] if x.get('what') == 'photo')
from PIL import Image   # noqa: E402
import io               # noqa: E402


def data(b):
    ln, b = b.split(NL.encode(), 1)
    return b if ln == b'TG data %d' % len(b) else ln


check('a picture', [Image.open(io.BytesIO(data(raw('/g/p', k=K, c=CLUB, m=p, b=b)))).size for b in (0, 1)], [(320, 240), (690, 518)])
check('none there', ask('/g/p', c=CLUB, m=1).strip(), 'TG gone')
b = data(raw('/g/f', k=K, c=CLUB, m=p + 1))
check('a file', (len(b), b[4095:4098]), (421888, bytes((255, 0, 1))))
up = bytes(range(256)) * 1000
a = ask('/g/u', up, e=E, c=ALICE, q='ab' * 8, w='a/b' + BS + 'c.zip')
check('a file sent', (a[:8], W.talk[ALICE][-1]['info']), ('TG sent ', '256000 a_b_c.zip'))
k = len(W.talk[ALICE])
check('the same again: once', (ask('/g/u', up, e=E, c=ALICE, q='ab' * 8, w='a'), len(W.talk[ALICE])), (a, k))
check('did it go: asked without it', (ask('/g/u', e=E, c=ALICE, q='ab' * 8, w='a'), len(W.talk[ALICE])), (a, k))
check('  one that did not', ask('/g/u', e=E, c=ALICE, q='af' * 8, w='a').strip(), 'TG part')
check('an empty one', ask('/g/u', b'', e=E, c=ALICE, q='ac' * 8, w='a').strip(), 'TG bad')
tg.FILE, most = 1000, tg.FILE
check('too big', ask('/g/u', up, e=E, c=ALICE, q='ad' * 8, w='a').strip(), 'TG big')
tg.FILE = most
check('a file from a stranger', (raw('/g/u', up, k='0' * 32, e=E, c=ALICE, q='ae' * 8, w='a'), len(W.talk[ALICE])), (b'TG token' + NL.encode(), k))

# ---------------------------------------------------------------- much, and the start of anew
for i in range(400):
    W.says(ALICE, 'Алиса', 'длинное сообщение номер %d ' % i * 6)
S, times, seen = head(ask('/g/s', e=E, a=0))[0][1] * 0 + 1, 0, {}
while True:
    a = ask('/g/s', e=E, a=S, c=ALICE)
    h, rows = head(a)
    check('not too much at once', len(a.encode()) < tg.MOST + 200)
    seen.update({x[0]: x[1] for x in msgs(rows)})
    S, times = h[1], times + 1
    if not h[3]:
        break
check('in parts, all that are kept', (times > 3, len(seen), max(seen)), (True, tg.KEEP, W.talk[ALICE][-1]['id']))
W.st = 'code'
check('signed out', ask('/g/s', e=E, a=S).strip(), 'TG login')
W.st = 'ready'
T.store.reset()
W.fill()
check('anew: the old place is no place', ask('/g/s', e=E, a=S).strip(), 'TG again')
h, rows = head(ask('/g/s', a=0))
check('from the start', (h[0] != E, len(rows)), (True, 5))
check('sending with the old one: no', send(ALICE, 'y'), 'TG again')
T.machines.forget()
check('the machines forgotten', ask('/g/s', a=0).strip(), 'TG token')
check('nonsense', [ask(p, a='x', c="1'", b='-').split()[0] for p in ('/g/s', '/g/h', '/g/', '/g/zz')], ['TG'] * 4)

sys.stdout.flush()
log = open(sys.stdout.name, encoding='utf-8').read()
check('the log: neither who nor what', [w for w in (K, ALICE, CLUB, 'c=', 'k=', 'Алиса') if w in log], [])
print('test_tg: %d checks, %d WRONG' % (n, bad), file=OUT)
sys.exit(bad != 0)
