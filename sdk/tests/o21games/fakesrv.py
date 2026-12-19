#!/usr/bin/env python3
"""О21 o21games: a stand-in for karabas.uk /api/malvina/game/ (karabas-go-api internal/games, protocol MG1) for the
Malvina tests. The same rules as the Go server; both replay the transcripts mg1/*.txt (copies of karabas-go-api
internal/games/testdata/mg1, checked by sync.sh when that repo is beside this one).
  fakesrv.py --replay DIR       replay the transcripts, exit 1 on a difference
  fakesrv.py LOG [PORT]         serve (prints its port); every request's path + query goes to LOG, one JSON line each;
                                GET /ctl?drop=N: the next N game replies are lost (the request is done, the client
                                gets no reply); /ctl?limit=N: the next N get "MG1 limit" (not done);
                                /ctl?refuse=WHY: the next move or draw gets "MG1 err WHY" (not done);
                                /ctl?dice=3.5.6.6: the next dice; /ctl?clock=T sets the clock (0: real); /ctl?mkgame=GAME&r=RULES: a game made by
                                another player, its code; /ctl?waiting=GAME: the
                                codes of the waiting games of GAME, a line each; /ctl?go=V sets a
                                flag, /ctl?flag=go reads it; /ctl?note=CODE&side=S: that seat's note; FAKESRV_SEED: the codes by it"""
import hashlib
import json
import os
import random
import re
import secrets
import sys
import time
import urllib.parse

CODE_LEN = 6
ABC = '23456789ABCDEFGHJKLMNPQRSTUVWXYZ'
MAX_WAITING = 5
MAX_GAMES, MAX_LIVE, MAX_PLAYERS, MAX_EVENTS, MAX_MOVE, MAX_NOTE, MAX_DECK = 20000, 50, 100000, 2000, 200, 400, 128
POLL_EVENTS, POLL_BYTES = 64, 3000
WAIT_TTL, IDLE_TTL, PLAYER_TTL, MOVE_TTL = 7 * 86400, 30 * 86400, 365 * 86400, 7 * 86400
TOKEN = re.compile(r'^[0-9a-f]{32}$')
GAME = re.compile(r'^[a-z]{2,12}$')
RULES = re.compile(r'^[a-z0-9.,=+-]{0,40}$')
MOVE = re.compile(r'^[A-Za-z0-9 .,:;=+*/#!?()-]{1,200}$')
NOTE = re.compile(r'^[A-Za-z0-9 .,:;=+*/#!?()-]{0,400}$')


def clean_nick(n):
    out = []
    for ch in n:
        o = ord(ch)
        ok = (o < 128 and ch.isalnum()) or (0x400 <= o <= 0x52F or 0x2DE0 <= o <= 0x2DFF or 0xA640 <= o <= 0xA69F or 0x1C80 <= o <= 0x1C8F) \
            or ch in ' ._-'
        if ok and len(out) < 16:
            out.append(ch)
    n = ' '.join(''.join(out).split())
    return n or 'player'


def norm_code(c):
    c = c.replace('-', '').replace(' ', '').upper()
    return c if len(c) == CODE_LEN and all(x in ABC for x in c) else ''


def fmt_code(c):
    return c[:3] + '-' + c[3:]


def opp_id(tok):
    return hashlib.sha256(tok.encode()).hexdigest()[:8]


def atoi(s):
    return int(s) if re.fullmatch(r'[+-]?[0-9]+', s or '') else None


class Service:
    def __init__(self, dir_=None, now=None):
        self.dir, self.now = dir_, now or (lambda: int(time.time()))
        self.games, self.players = {}, {}
        self.dice = []                                # /ctl?dice=: the next dice
        seed = os.environ.get('FAKESRV_SEED')         # the tests' frames: the same codes every run
        self.rnd = random.Random(int(seed)) if seed else secrets.SystemRandom()
        if dir_:
            os.makedirs(dir_, exist_ok=True)
            p = os.path.join(dir_, 'players.json')
            if os.path.exists(p):
                self.players = json.load(open(p))
            for f in os.listdir(dir_):
                if f.endswith('.json') and f != 'players.json':
                    g = json.load(open(os.path.join(dir_, f)))
                    self.games[g['code']] = g

    def save_game(self, g):
        if self.dir:
            json.dump(g, open(os.path.join(self.dir, g['code'] + '.json'), 'w'))

    def save_players(self):
        if self.dir:
            json.dump(self.players, open(os.path.join(self.dir, 'players.json'), 'w'))

    def drop(self, code):
        self.games.pop(code, None)
        if self.dir and os.path.exists(os.path.join(self.dir, code + '.json')):
            os.remove(os.path.join(self.dir, code + '.json'))

    def expire(self, g):
        """a game in play without moves for MOVE_TTL: the side to move loses (turn -: the side that moved earlier;
        the same: a draw); a 'timeout' event of the loser (side 0 for a draw); 'last' kept (IDLE_TTL from the last move)"""
        if g['state'] != 'play' or self.now() - g['last'] < MOVE_TTL:
            return
        loser = g['turn']
        if loser < 0:
            t = [-1, -1]
            for e in g['ev']:
                t[e['s']] = e['t']
            loser = 0 if t[0] < t[1] else 1 if t[1] < t[0] else -1
        res, side = ('d', 0) if loser < 0 else (str(1 - loser), loser)
        g['ev'].append({'s': side, 't': g['last'] + MOVE_TTL, 'x': 'timeout', 'p': ''})  # last kept
        g['state'], g['res'], g['turn'] = 'end', res, -1
        self.save_game(g)

    def cleanup(self):
        now = self.now()
        for code, g in list(self.games.items()):
            if (g['state'] == 'wait' and now - g['last'] > WAIT_TTL) or now - g['last'] > IDLE_TTL:
                self.drop(code)
            else:
                self.expire(g)
        for t, p in list(self.players.items()):
            if now - p['seen'] > PLAYER_TTL:
                del self.players[t]

    def start(self, status):
        return ['MG1 ' + status, 'time %d' % self.now()]

    def fail(self, why):
        return self.start('err ' + why)

    def limited(self):
        return self.start('limit')

    @staticmethod
    def side(g, tok):
        for i in range(g['joined']):
            if g['seats'][i]['token'] == tok:
                return i
        return -1

    def live(self, tok):
        return sum(1 for g in self.games.values() if self.side(g, tok) >= 0 and not g['seats'][self.side(g, tok)].get('left'))

    def handle(self, op, q):
        r = self._handle(op, q)
        return '\n'.join(r) + '\n'

    def _handle(self, op, q):
        g1 = lambda k: q.get(k, '')
        if g1('v') not in ('', '1'):
            return self.fail('version')
        if op == 'hello':
            tok = g1('t')
            if not TOKEN.match(tok) or tok not in self.players:
                if len(self.players) >= MAX_PLAYERS:
                    return self.fail('full')
                tok = secrets.token_hex(16)
                self.players[tok] = {}
            nick = clean_nick(g1('n'))
            self.players[tok].update(nick=nick, seen=self.now())
            self.save_players()
            return self.start('ok') + ['token ' + tok, 'nick ' + nick]
        tok = g1('t')
        if not TOKEN.match(tok) or tok not in self.players:
            return self.fail('token')
        p = self.players[tok]
        if self.now() - p['seen'] > 3600:
            p['seen'] = self.now()
            self.save_players()
        if op == 'new':
            return self.new(tok, p, q)
        if op == 'list':
            return self.list(tok)
        g = self.games.get(norm_code(g1('c')))
        if g is None:
            return self.fail('nogame')
        self.expire(g)
        if op == 'peek':
            return self.start('ok') + ['code ' + fmt_code(g['code']), 'game ' + g['game'], 'rules ' + (g['rules'] or '-'),
                                       'state ' + g['state'], 'by ' + g['seats'][0]['nick']]
        if op == 'join':
            return self.join(tok, p, g)
        side = self.side(g, tok)
        if side < 0:
            return self.fail('notyours')
        if op == 'poll':
            return self.poll(g, side, atoi(g1('k')) or 0, 'ok')
        if op in ('move', 'draw', 'roll'):
            return self.append(op, g, side, q)
        if op == 'note':
            n = g1('b')
            if len(n.encode()) > MAX_NOTE or not NOTE.match(n):
                return self.fail('bad')
            g['seats'][side]['note'] = n
            self.save_game(g)
            return self.poll(g, side, len(g['ev']), 'ok')
        if op == 'bye':
            g['seats'][side]['left'] = True
            if g['state'] == 'wait' or g['seats'][1 - side].get('left') or g['joined'] < 2:
                self.drop(g['code'])
            else:
                self.save_game(g)
            return self.start('ok')
        return self.fail('op')

    def new(self, tok, p, q):
        game, rules = q.get('g', ''), q.get('r', '')
        if not GAME.match(game) or not RULES.match(rules):
            return self.fail('bad')
        d = 0
        if q.get('d', '') != '':
            d = atoi(q['d'])
            if d is None or d < 2 or d > MAX_DECK:
                return self.fail('bad')
        if len(self.games) >= MAX_GAMES:
            return self.fail('full')
        if self.live(tok) >= MAX_LIVE or sum(1 for g in self.games.values() if g['state'] == 'wait' and g['seats'][0]['token'] == tok) >= MAX_WAITING:
            return self.fail('many')
        prev = None
        if q.get('prev', ''):
            prev = self.games.get(norm_code(q['prev']))
            if prev is None or self.side(prev, tok) < 0 or prev['joined'] < 2:
                return self.fail('prev')
            ng = self.games.get(prev.get('next') or '')
            if ng is not None:               # the other player asked first: theirs; a rematch over: a new one
                self.expire(ng)
                if ng['state'] != 'end':
                    return self.join(tok, p, ng)
        while True:
            code = ''.join(self.rnd.choice(ABC) for _ in range(CODE_LEN))
            if code not in self.games:
                break
        now = self.now()
        g = {'code': code, 'game': game, 'rules': rules, 'created': now, 'last': now, 'state': 'wait',
             'seats': [{'token': tok, 'nick': p['nick']}, {'token': '', 'nick': ''}], 'joined': 1, 'turn': -1,
             'res': '', 'next': '', 'deck': [], 'deckn': 0, 'ev': []}
        if d:
            g['deck'] = list(range(d))
            self.rnd.shuffle(g['deck'])          # FAKESRV_SEED: the same deck every run (the frames)
            g['deckn'] = d
        self.games[code] = g
        self.save_game(g)
        if prev is not None:
            prev['next'] = code
            self.save_game(prev)
        return self.poll(g, 0, 0, 'ok')

    def join(self, tok, p, g):
        i = self.side(g, tok)
        if i >= 0:
            g['seats'][i]['left'] = False
            return self.poll(g, i, 0, 'ok')
        if g['joined'] >= 2:
            return self.fail('taken')
        if self.live(tok) >= MAX_LIVE:
            return self.fail('many')
        g['seats'][1] = {'token': tok, 'nick': p['nick']}
        g['joined'], g['state'], g['last'] = 2, 'play', self.now()
        self.save_game(g)
        return self.poll(g, 1, 0, 'ok')

    def poll(self, g, side, k, status):
        r = self.start(status)
        r += ['code ' + fmt_code(g['code']), 'game ' + g['game'], 'rules ' + (g['rules'] or '-'), 'state ' + g['state'],
              'side %d' % side]
        if g['joined'] == 2:
            o = g['seats'][1 - side]
            r.append('opp %s %s' % (opp_id(o['token']), o['nick']))
        r.append('turn ' + ('-' if g['turn'] < 0 else str(g['turn'])))
        if g['res']:
            r.append('res ' + g['res'])
        ng = self.games.get(g['next'])
        if ng is not None and ng['state'] == 'wait' and ng['seats'][0]['token'] != g['seats'][side]['token']:   # an offer
            r.append('next ' + fmt_code(g['next']))
        if g['deckn']:
            r.append('deck %d %d' % (len(g['deck']), g['deckn']))
        if g['seats'][side].get('note'):
            r.append('note ' + g['seats'][side]['note'])
        r += ['last %d' % g['last'], 'n %d' % len(g['ev'])]
        k = max(k, 0)
        size = 0
        for i in range(k, len(g['ev'])):
            if i - k >= POLL_EVENTS or size >= POLL_BYTES:
                r.append('more 1')
                break
            e = g['ev'][i]
            x = e['p'] if (e['s'] == side or g['state'] == 'end') and e.get('p') else e['x']
            l = '%d %d %d %s' % (i, e['s'], e['t'], x)
            size += len(l)
            r.append('ev ' + l)
        return r

    def append(self, op, g, side, q):
        k = atoi(q.get('k', ''))
        if k is None or k < 0:
            return self.fail('bad')
        text = priv = ''
        if op == 'move':
            text = q.get('m', '')
            if len(text.encode()) > MAX_MOVE or not MOVE.match(text) or text.startswith(('roll ', 'draw ')):   # the server's own events
                return self.fail('bad')
        else:
            cnt = atoi(q.get('cnt', ''))
            if cnt is None or cnt < 1 or cnt > 36:
                return self.fail('bad')
            if op == 'draw':
                text = 'draw %d' % cnt
            else:
                f = atoi(q.get('f', ''))
                if f is None or f < 2 or f > 100:
                    return self.fail('bad')
                text = 'roll %d %d' % (cnt, f)
        ev = g['ev']
        if k < len(ev):
            e = ev[k]
            same = e['s'] == side and (e['x'] == text or (op != 'move' and e['x'].startswith(op + ' ')))
            return self.poll(g, side, k, 'ok' if same else 'err stale')
        if k > len(ev):
            return self.poll(g, side, len(ev), 'err stale')
        w, e = q.get('w', ''), q.get('e', '')
        if g['state'] != 'play':
            return self.poll(g, side, k, 'err state')
        concede = e == str(1 - side)
        if g['turn'] >= 0 and g['turn'] != side and not concede:
            return self.poll(g, side, k, 'err turn')
        if len(ev) >= MAX_EVENTS:
            return self.fail('long')
        if w not in ('', '0', '1', '-') or e not in ('', '0', '1', 'd'):
            return self.fail('bad')
        if op == 'draw' and not g['deck']:
            return self.poll(g, side, k, 'err empty')
        if op == 'draw':
            cnt = min(atoi(q['cnt']), len(g['deck']))
            cards, g['deck'] = g['deck'][:cnt], g['deck'][cnt:]
            text = 'draw %d' % cnt
            priv = text + ' ' + '.'.join(map(str, cards))
            if q.get('pub') == '1':
                text, priv = priv, ''
        elif op == 'roll':
            cnt, f = atoi(q['cnt']), atoi(q['f'])
            text = 'roll %d ' % f + '.'.join(str(self.dice.pop(0) if self.dice else 1 + secrets.randbelow(f)) for _ in range(cnt))
        now = self.now()
        ev.append({'s': side, 't': now, 'x': text, 'p': priv})
        g['last'] = now
        if w in ('0', '1'):
            g['turn'] = int(w)
        elif w == '-':
            g['turn'] = -1
        if e:
            g['state'], g['res'], g['turn'] = 'end', e, -1
        self.save_game(g)
        return self.poll(g, side, k, 'ok')

    def list(self, tok):
        mine = [g for g in self.games.values() if self.side(g, tok) >= 0 and not g['seats'][self.side(g, tok)].get('left')]
        for g in mine:
            self.expire(g)
        mine.sort(key=lambda g: (-g['last'], g['code']))
        r = self.start('ok')
        for g in mine:
            side = self.side(g, tok)
            my = '1' if g['state'] == 'play' and (g['turn'] == side or g['turn'] < 0) else '0'
            oid = on = '-'
            if g['joined'] == 2:
                oid, on = opp_id(g['seats'][1 - side]['token']), g['seats'][1 - side]['nick']
            st = 'end:' + g['res'] if g['state'] == 'end' else g['state']
            r.append('g %s %s %s %s %d %d %s %s' % (fmt_code(g['code']), g['game'], st, my, g['last'], side, oid, on))
        return r


# ------------------------------------------------------------------ the transcripts
VAR = re.compile(r'\{[A-Za-z0-9_]+\}')


def match(want, got, vars_):
    ww, gw = want.split(' '), got.split(' ')
    if len(ww) != len(gw):
        return False
    bind = {}
    for w, g in zip(ww, gw):
        if w and VAR.fullmatch(w):
            n = w[1:-1]
            v = vars_.get(n, bind.get(n))
            if v is not None and v != g:
                return False
            bind[n] = g
        elif w != g:
            return False
    vars_.update(bind)
    return True


def replay(path):
    import tempfile
    lines = open(path, encoding='utf-8').read().rstrip('\n').split('\n')
    clock = [1765000000]
    d = tempfile.mkdtemp()
    s = Service(d, lambda: clock[0])
    vars_ = {}
    i = 0
    while i < len(lines):
        l = lines[i]
        if l.startswith('@time '):
            clock[0] = int(l[6:])
        elif l == '@restart':
            s = Service(d, lambda: clock[0])
        elif l == '@cleanup':
            s.cleanup()
        elif l.startswith('> '):
            req = VAR.sub(lambda m: vars_.get(m.group(0)[1:-1], ''), l[2:])
            op, _, query = req.partition('?')
            q = {k: v[0] for k, v in urllib.parse.parse_qs(query, keep_blank_values=True).items()}
            got = s.handle(op, q).rstrip('\n').split('\n')
            want = []
            while i + 1 < len(lines) and lines[i + 1].startswith('< '):
                i += 1
                want.append(lines[i][2:])
            if len(got) != len(want) or not all(match(w, g, vars_) for w, g in zip(want, got)):
                print('%s:%d: %s\n got %r\nwant %r' % (path, i + 1, l, got, want))
                return False
        i += 1
    return True


def serve(log, port):
    import threading
    from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
    clock = [0]
    s = Service(None, lambda: clock[0] or int(time.time()))
    lock = threading.Lock()
    drop = [0]
    limit = [0]
    refuse = ['']
    hold, lose, deny, held = [''], [''], [''], [0]
    flags = {}

    class H(BaseHTTPRequestHandler):
        protocol_version = 'HTTP/1.0'

        def log_message(self, *a):
            pass

        def do_GET(self):
            u = urllib.parse.urlsplit(self.path)
            q = {k: v[0] for k, v in urllib.parse.parse_qs(u.query, keep_blank_values=True).items()}
            with open(log, 'a', encoding='utf-8') as f:
                f.write(json.dumps({'path': u.path, 'q': q}, ensure_ascii=False) + '\n')
            lost = False
            with lock:
                if u.path == '/ctl':
                    if 'drop' in q:
                        drop[0] = int(q['drop'])
                    if 'limit' in q:
                        limit[0] = int(q['limit'])
                    if 'refuse' in q:
                        refuse[0] = q['refuse']
                    if 'hold' in q:          # hold=new: every reply of that call waits (the call is done) till hold= ; held: how many wait
                        hold[0] = q['hold']
                    if 'lose' in q:          # lose=new: every reply of that call is lost till lose=
                        lose[0] = q['lose']
                    if 'deny' in q:          # deny=new.many: that call refused till deny=
                        deny[0] = q['deny']
                    if 'dice' in q:          # dice=3.5.6.6: the next dice thrown
                        s.dice = [int(x) for x in q['dice'].split('.') if x]
                    if 'clock' in q:
                        clock[0] = int(q['clock'])
                    body = 'ok\n'
                    if 'go' in q:            # a flag for a test's other player (shipbot waits for it)
                        flags['go'] = q['go']
                    if 'flag' in q:
                        body = flags.get(q['flag'], '0') + '\n'
                    if 'held' in q:
                        body = '%d\n' % held[0]
                    if 'note' in q:          # the seat's note (a test's player that aims: shipbot aim)
                        g = s.games.get(norm_code(q['note']))
                        sd = atoi(q.get('side', '')) or 0
                        body = (g['seats'][sd].get('note', '') if g and sd in (0, 1) else '') + '\n'
                    if 'mkgame' in q:        # a game of that kind (rules r) made by another player: its code
                        tk = re.search(r'^token (\S+)$', s.handle('hello', {'n': 'Тест'}), re.M).group(1)
                        m = re.search(r'^code (\S+)$', s.handle('new', {'t': tk, 'g': q['mkgame'], 'r': q.get('r', '-')}), re.M)
                        body = (m.group(1) if m else '') + '\n'
                    if 'waiting' in q:       # the codes of the games of that kind waiting for a second player
                        body = ''.join(c + '\n' for c, g in s.games.items() if g['state'] == 'wait' and g['game'] == q['waiting'])
                elif u.path.startswith('/api/malvina/game/') and limit[0] > 0:
                    limit[0] -= 1
                    body = '\n'.join(s.limited()) + '\n'
                elif u.path in ('/api/malvina/game/move', '/api/malvina/game/draw') and refuse[0]:
                    body = '\n'.join(s.fail(refuse[0])) + '\n'
                    refuse[0] = ''
                elif u.path.startswith('/api/malvina/game/') and deny[0].split('.')[0] == u.path.rsplit('/', 1)[1]:
                    body = '\n'.join(s.fail(deny[0].split('.')[1])) + '\n'
                elif u.path.startswith('/api/malvina/game/'):
                    body = s.handle(u.path.rsplit('/', 1)[1], q)
                    lost = lose[0] == u.path.rsplit('/', 1)[1]
                    if drop[0] > 0:
                        drop[0] -= 1
                        lost = True
                else:
                    body = 'not here\n'
            op = u.path.rsplit('/', 1)[1]
            if u.path != '/ctl' and hold[0] == op:      # (not under the lock: /ctl lets it go)
                held[0] += 1
                end = time.time() + 30
                while hold[0] == op and time.time() < end:
                    time.sleep(0.01)
                held[0] -= 1
            if lost:
                self.close_connection = True
                return
            b = body.encode()
            self.send_response(200)
            self.send_header('Content-Type', 'text/plain; charset=utf-8')
            self.send_header('Content-Length', str(len(b)))
            try:
                self.end_headers()
                self.wfile.write(b)
            except OSError:
                pass

    try:
        srv = ThreadingHTTPServer(('127.0.0.1', port), H)
    except OSError:
        srv = ThreadingHTTPServer(('127.0.0.1', 0), H)
    print(srv.server_address[1], flush=True)
    srv.serve_forever()


if __name__ == '__main__':
    if sys.argv[1:2] == ['--replay']:
        d = sys.argv[2]
        files = sorted(f for f in os.listdir(d) if f.endswith('.txt'))
        bad = [f for f in files if not replay(os.path.join(d, f))]
        print('mg1 transcripts: %d of %d replayed' % (len(files) - len(bad), len(files)))
        sys.exit(1 if bad or not files else 0)
    serve(sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 0)
