#!/usr/bin/env python3
"""О68: an IMAP and an SMTP server on this PC for the tests (letters.py's box).
  mailsrv.py <mode> <state dir> [plain]     prints "ports IMAP SMTP SMTP-STARTTLS"; plain: no TLS (corehost; STARTTLS then only said)
Modes: ok (MOVE, UIDPLUS, SPECIAL-USE, AUTH=PLAIN), poor (none of them: XLIST, LOGIN; strings as literals), drop (the connection of the first
UID FETCH ends), refuse (SMTP refuses an address nobody@), lost (SMTP ends after the letter's dot).
The name malina (malina@example.org too), the password "secret \"1\\". Into the state dir: smtp.eml and sent.eml, imap.log (no passwords)."""
import base64
import os
import re
import socket
import ssl
import sys
import threading
import time

import letters

MODE, DIR = sys.argv[1:3]
PLAIN = 'plain' in sys.argv
USERS, PASS = ('malina', 'malina@example.org'), 'secret "1\\'
HERE = os.path.dirname(os.path.abspath(__file__))
poor = MODE == 'poor'
lock = threading.RLock()
uid = [100]


class Letter:
    def __init__(self, b, seen):
        uid[0] += 3
        self.b, self.uid, self.flags = b, uid[0], {'\\Seen'} if seen else set()
        self.p = letters.parsed(b)


F = {n: [] for n in ('INBOX', '&BB4EQgQ,BEAEMAQyBDsENQQ9BD0ESwQ1-', '&BCcENQRABD0EPgQyBDgEOgQ4-', '&BCEEPwQwBDw-', '&BBoEPgRABDcEOAQ9BDA-', 'Work/ZX & co', 'Big')}
F['Work/ZX &- co'] = F.pop('Work/ZX & co')
ATTR = {'&BB4EQgQ,BEAEMAQyBDsENQQ9BD0ESwQ1-': '\\Sent', '&BCcENQRABD0EPgQyBDgEOgQ4-': '\\Drafts', '&BCEEPwQwBDw-': '\\Junk', '&BBoEPgRABDcEOAQ9BDA-': '\\Trash'}
F['INBOX'] = [Letter(*x) for x in letters.box()]
F['&BCEEPwQwBDw-'] = [Letter(b'From: spam@example.org\r\nSubject: Win %d\r\n\r\nNo.\r\n' % k, False) for k in range(12)]
log = open(os.path.join(DIR, 'imap.log'), 'w', buffering=1)
dropped = [False]


class Conn:
    def __init__(self, s):
        self.s, self.f = s, s.makefile('rb')

    def out(self, b):
        self.s.sendall(b if isinstance(b, bytes) else b.encode('utf-8', 'surrogateescape'))

    def line(self):
        b = self.f.readline()
        if not b:
            raise EOFError
        assert b.endswith(b'\r\n'), b
        return b[:-2].decode()


def tokens(s):
    out = []
    for m in re.finditer(r'"((?:[^"\\]|\\.)*)"|(BODY(?:\.PEEK)?\[[^\]]*\](?:<[\d.]+>)?)|([()])|([^ ()"]+)', s):
        out.append(re.sub(r'\\(.)', r'\1', m.group(1)) if m.group(1) is not None else m.group(0))
    return out


def lit(b):
    return b'{%d}\r\n%s' % (len(b), b)


def fetch(c, box, seqs, items):
    for n, l in seqs:
        r = []
        for it in items:
            u = it.upper()
            if u == 'UID': r.append(b'UID %d' % l.uid)
            elif u == 'FLAGS': r.append(b'FLAGS (%s)' % ' '.join(sorted(l.flags)).encode())
            elif u == 'INTERNALDATE': r.append(b'INTERNALDATE "27-Dec-2026 18:00:00 +0300"')
            elif u == 'BODYSTRUCTURE': r.append(b'BODYSTRUCTURE ' + letters.structure(l.p).encode())
            elif u.startswith('BODY.PEEK[HEADER.FIELDS'):
                names = re.search(r'\((.*)\)', it).group(1).lower().split()
                h, out, on = l.b.partition(b'\r\n\r\n')[0] + b'\r\n', b'', False
                for x in h.splitlines(True):
                    if x[:1] not in b' \t': on = x.partition(b':')[0].decode().lower() in names
                    if on: out += x
                r.append(b'BODY[HEADER.FIELDS (%s)] ' % ' '.join(names).upper().encode() + lit(out + b'\r\n'))
            else:
                m = re.fullmatch(r'BODY\.PEEK\[([\d.]+)\]<(\d+)\.(\d+)>', it)
                a, k = int(m.group(2)), int(m.group(3))
                r.append(b'BODY[%s]<%d> ' % (m.group(1).encode(), a) + lit(letters.part(l.p, m.group(1))[a:a + k]))
        c.out(b'* %d FETCH (%s)\r\n' % (n, b' '.join(r)))


def imap(s):
    c = Conn(s)
    caps = 'IMAP4rev1 IDLE XLIST ID' if poor else 'IMAP4rev1 MOVE UIDPLUS SPECIAL-USE AUTH=PLAIN SASL-IR'
    c.out('* OK IMAP4 ready\r\n' if poor else '* OK [CAPABILITY %s] Malvina test ready\r\n' % caps)
    user, box, known = False, None, 0

    def gone(l):
        nonlocal known
        n = F[box].index(l) + 1
        F[box].remove(l)
        known -= 1
        c.out('* %d EXPUNGE\r\n' % n)
    while True:
        l = c.line()
        tag, _, rest = l.partition(' ')
        t = tokens(rest)
        cmd = t[0].upper() + (' ' + t[1].upper() if t[0].upper() == 'UID' else '')
        log.write(rest.split(' ')[0] + ' ...\n' if cmd == 'LOGIN' else rest + '\n')
        with lock:
            if cmd == 'CAPABILITY': c.out('* CAPABILITY %s\r\n%s OK done\r\n' % (caps, tag))
            elif cmd in ('LOGIN', 'AUTHENTICATE'):
                if cmd == 'LOGIN': who, pw = t[1], t[2]
                else:
                    c.out('+ \r\n')
                    _, who, pw = base64.b64decode(c.line()).decode().split('\0')
                user = who in USERS and pw == PASS
                c.out('%s %s\r\n' % (tag, 'OK [CAPABILITY %s] in' % caps if user else 'NO [AUTHENTICATIONFAILED] Application-specific password required'))
            elif not user: c.out('%s BAD not in\r\n' % tag)
            elif cmd in ('LIST', 'XLIST'):
                for n in F:
                    a = '\\HasNoChildren' + (' ' + ATTR[n].replace('Junk', 'Spam') if n in ATTR and (cmd == 'XLIST' or not poor) else '')
                    c.out(b'* %s (%s) "/" ' % (cmd.encode(), a.encode()) + (lit(n.encode()) if poor else letters.q(n).encode()) + b'\r\n')
                c.out('* LIST (\\Noselect) "/" Work\r\n%s OK done\r\n' % tag)
            elif cmd == 'STATUS': c.out('* STATUS %s (UNSEEN %d)\r\n%s OK done\r\n' % (letters.q(t[1]), sum('\\Seen' not in x.flags for x in F[t[1]]), tag))
            elif cmd == 'SELECT':
                if t[1] not in F: c.out('%s NO no such box\r\n' % tag); continue
                box, known = t[1], len(F[t[1]])
                c.out('* FLAGS (\\Seen \\Deleted)\r\n* %d EXISTS\r\n* 0 RECENT\r\n* OK [UIDVALIDITY 77] ok\r\n%s OK [READ-WRITE] done\r\n' % (known, tag))
            elif cmd == 'NOOP':
                late = [x for x in ('new', 'new2') if os.path.exists(os.path.join(DIR, x)) and (x == 'new' or os.path.exists(os.path.join(DIR, 'sent.eml')))]     # new2: not before a letter was sent
                if box and late:
                    os.unlink(os.path.join(DIR, late[0]))
                    F['INBOX'].append(Letter(b'Date: Sun, 27 Dec 2026 18:30:00 +0300\r\nFrom: late@example.org\r\nSubject: Just now\r\n\r\nNew.\r\n', False))
                    if box == 'INBOX' and MODE != 'drop': gone(F[box][0])
                if box and len(F[box]) != known: known = len(F[box]); c.out('* %d EXISTS\r\n' % known)
                c.out('%s OK done\r\n' % tag)
            elif cmd in ('FETCH', 'UID FETCH'):
                if MODE == 'drop' and cmd == 'UID FETCH' and not dropped[0]: dropped[0] = True; s.close(); return
                k = 2 if cmd == 'UID FETCH' else 1
                a, _, b = t[k].partition(':')
                a, b = int(a), int(b or a)
                items = t[k + 2:-1] if t[k + 1] == '(' else t[k + 1:]
                v = list(enumerate(F[box], 1))
                fetch(c, box, [(n, x) for n, x in v if a <= (x.uid if k == 2 else n) <= b], items)
                c.out('%s OK done\r\n' % tag)
            elif cmd == 'UID STORE':
                x = [x for x in F[box] if x.uid == int(t[2])]
                for y in x:
                    y.flags = y.flags | set(t[5:-1]) if t[3][0] == '+' else y.flags - set(t[5:-1])
                    fetch(c, box, [(F[box].index(y) + 1, y)], ['UID', 'FLAGS'])
                c.out('%s OK done\r\n' % tag)
            elif cmd in ('UID MOVE', 'UID COPY') and not (poor and cmd == 'UID MOVE'):
                x = [x for x in F[box] if x.uid == int(t[2])][0]
                F[t[3]].append(Letter(x.b, '\\Seen' in x.flags))
                if cmd == 'UID MOVE': gone(x)
                c.out('%s OK done\r\n' % tag)
            elif cmd == 'UID EXPUNGE' and not poor:
                for x in [x for x in F[box] if x.uid == int(t[2]) and '\\Deleted' in x.flags]: gone(x)
                c.out('%s OK done\r\n' % tag)
            elif cmd == 'APPEND':
                n = int(re.search(r'\{(\d+)\}$', rest).group(1))
                c.out('+ go\r\n')
                b = c.f.read(n)
                assert c.f.readline() == b'\r\n'
                open(os.path.join(DIR, 'sent.eml'), 'wb').write(b)
                F[t[1]].append(Letter(b, True))
                c.out('%s OK done\r\n' % tag)
            elif cmd == 'LOGOUT': c.out('* BYE\r\n%s OK\r\n' % tag); return
            else: c.out('%s BAD what is %s\r\n' % (tag, cmd))


def smtp(s, starttls):
    c = Conn(s)
    c.out('220 test ESMTP\r\n')
    user, rcpt, safe = False, [], not starttls
    while True:
        l = c.line()
        u = l.upper()
        if u.startswith('EHLO'): c.out('250-test\r\n' + ('250-AUTH LOGIN%s\r\n' % ('' if poor else ' PLAIN') if safe else '250-STARTTLS\r\n') + '250 SIZE 1000000\r\n')
        elif u == 'STARTTLS':
            c.out('220 go\r\n')
            safe = True
            if not PLAIN: c = Conn(ctx.wrap_socket(s, server_side=True))
        elif u.startswith('AUTH'):
            if u == 'AUTH LOGIN':
                c.out('334 VXNlcm5hbWU6\r\n'); who = base64.b64decode(c.line()).decode()
                c.out('334 UGFzc3dvcmQ6\r\n'); pw = base64.b64decode(c.line()).decode()
            else: _, who, pw = base64.b64decode(l.split()[2]).decode().split('\0')
            user = safe and who in USERS and pw == PASS
            c.out('235 in\r\n' if user else '535 5.7.8 Wrong password\r\n')
        elif not user: c.out('530 log in first\r\n')
        elif u.startswith('MAIL FROM:<'): c.out('250 ok\r\n')
        elif u.startswith('RCPT TO:<'):
            a = l[9:-1]
            if a.startswith('nobody@'): c.out('550 5.1.1 No such user\r\n')
            else: rcpt.append(a); c.out('250 ok\r\n')
        elif u == 'DATA':
            c.out('354 go\r\n')
            b = b''
            while (x := c.f.readline()) != b'.\r\n':
                assert x.endswith(b'\r\n') and len(x) < 1000, x
                b += x[1:] if x.startswith(b'.') else x
            if MODE == 'lost': s.close(); return
            open(os.path.join(DIR, 'smtp.eml'), 'wb').write(('X-Rcpt: %s\r\n' % ' '.join(rcpt)).encode() + b)
            c.out('250 queued\r\n')
        elif u == 'QUIT': c.out('221 bye\r\n'); return
        else: c.out('500 what\r\n')


if not PLAIN:
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.minimum_version = ctx.maximum_version = ssl.TLSVersion.TLSv1_2
    ctx.load_cert_chain(os.path.join(HERE, '../n1tlsc/certs/srv-rsa.pem'), os.path.join(HERE, '../n1tlsc/certs/srv-rsa.key'))


def one(s, h, tls, a):
    try:
        if tls and not PLAIN: s = ctx.wrap_socket(s, server_side=True)
        h(s, *a)
    except (EOFError, OSError): pass
    except Exception as e: log.write('SERVER: %r\n' % e)
    try: s.shutdown(socket.SHUT_RDWR)
    except OSError: pass
    s.close()


def listen(h, tls, *a):
    ls = socket.create_server(('127.0.0.1', 0))

    def loop():
        while True: threading.Thread(target=one, args=(ls.accept()[0], h, tls, a), daemon=True).start()
    threading.Thread(target=loop, daemon=True).start()
    return ls.getsockname()[1]


print('ports', listen(imap, True), listen(smtp, True, False), listen(smtp, False, True), flush=True)
time.sleep(900)
