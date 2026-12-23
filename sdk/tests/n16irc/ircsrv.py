"""Н1.6 n16irc: an IRC server for «Чат IRC» in the emulator, on 127.0.0.1 (until killed). Prints "ports I T C": IRC
plain, IRC over TLS (tests/n1tlsc/certs/srv-rsa.pem: names test.malvina, localhost; CA ca-rsa), the control port.

IRC: the n-th connection is "c<n>"; every line it sends is kept ("c<n>> LINE") and written to argv[1]. NICK busy_nick:
433 (taken). NICK guest43: let in only with PASS guest43:right1, else as Ergo: FAIL ACCOUNT_REQUIRED, ERROR, closed.
NICK + USER: 001 (the nick), 002, the MOTD, PING :tok<n>. JOIN a,b: for each its JOIN, 332 (the topic),
353 (the nicks), 366. QUIT: ERROR, closed. A PRIVMSG "drop": closed (no ERROR: the connection lost).
The control port (the test in the emulator): a line each, the answer a line:
  wait REGEX        "ok" when a kept line matches (from the start; 60 s at most: "timeout")
  count REGEX       how many kept lines match
  send LINE         LINE (+ CR LF) to the latest IRC connection: "ok"
  close             the latest IRC connection closed: "ok" """
import os
import re
import socket
import ssl
import sys
import threading
import time

HOST = '127.0.0.1'
CERTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'n1tlsc', 'certs')
LOG = open(sys.argv[1], 'w', buffering=1) if len(sys.argv) > 1 else None
kept = []
lock = threading.Condition()
conns = []
TOPIC = {'#karabas': 'Karabas Go, Mini, Mini G — ядра, прошивки, Malvina', '#zx': 'ZX Spectrum'}
NAMES = {'#karabas': '@andyk +zxbit retro_vlad speccy48 tsconf', '#zx': 'zxbit speccy48'}


def keep(line):
    with lock:
        kept.append(line)
        if LOG:
            LOG.write(line + '\n')
        lock.notify_all()


def irc(c, n):
    name = 'c%d' % n
    nick = user = pw = None
    reg = False
    f = c.makefile('rb')

    def say(s):
        c.sendall(s.encode() + b'\r\n')
    try:
        while True:
            ln = f.readline()
            if not ln:
                return
            ln = ln.decode(errors='replace').rstrip('\r\n')
            keep('%s> %s' % (name, ln))
            verb, _, arg = ln.partition(' ')
            verb = verb.upper()
            if verb == 'NICK':
                if arg == 'busy_nick':
                    say(':irc.test 433 * busy_nick :Nickname is already in use')
                    continue
                if reg:
                    say(':%s!u@h NICK :%s' % (nick, arg))
                nick = arg
            elif verb == 'PASS':
                pw = arg
            elif verb == 'USER':
                user = arg
                if nick == 'guest43' and pw != 'guest43:right1':
                    say(':irc.test FAIL * ACCOUNT_REQUIRED :You must log in with SASL to join this server')
                    say('ERROR :You must log in with SASL to join this server')
                    return
            elif verb == 'JOIN':
                for ch in arg.split()[0].split(','):
                    say(':%s!u@malvina JOIN :%s' % (nick, ch))
                    if ch in TOPIC:
                        say(':irc.test 332 %s %s :%s' % (nick, ch, TOPIC[ch]))
                    say(':irc.test 353 %s = %s :%s %s' % (nick, ch, nick, NAMES.get(ch, '')))
                    say(':irc.test 366 %s %s :End of /NAMES list.' % (nick, ch))
            elif verb == 'PRIVMSG' and arg.endswith(' :drop'):
                return
            elif verb == 'QUIT':
                say('ERROR :Closing link (%s)' % arg.lstrip(':'))
                return
            if not reg and nick and user:
                reg = True
                say(':irc.test 001 %s :Добро пожаловать в тестовую сеть, %s' % (nick, nick))
                say(':irc.test 002 %s :Your host is irc.test' % nick)
                say(':irc.test 375 %s :- irc.test Message of the day -' % nick)
                say(':irc.test 372 %s :- Malvina test server' % nick)
                say(':irc.test 376 %s :End of /MOTD command.' % nick)
                say('PING :tok%d' % n)
    except OSError:
        pass
    finally:
        try:
            c.close()
        except OSError:
            pass


def accept(s, tls):
    n = 0
    while True:
        c, _ = s.accept()
        if tls:
            try:
                c = ctx.wrap_socket(c, server_side=True)
            except (OSError, ssl.SSLError):
                c.close()
                continue
        with lock:
            n = len(conns) + 1
            conns.append(c)
        threading.Thread(target=irc, args=(c, n), daemon=True).start()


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
                    while not any(rx.search(k) for k in kept) and time.time() < end:
                        lock.wait(0.2)
                    ok = any(rx.search(k) for k in kept)
                c.sendall(b'ok\n' if ok else b'timeout\n')
            elif verb == 'count':
                rx = re.compile(arg)
                with lock:
                    k = sum(1 for x in kept if rx.search(x))
                c.sendall(b'%d\n' % k)
            elif verb == 'send':
                with lock:
                    t = conns[-1] if conns else None
                try:
                    t.sendall(arg.encode() + b'\r\n')
                    c.sendall(b'ok\n')
                except (OSError, AttributeError):
                    c.sendall(b'closed\n')
            elif verb == 'close':
                with lock:
                    t = conns[-1] if conns else None
                try:
                    t.shutdown(socket.SHUT_RDWR)
                    t.close()
                except (OSError, AttributeError):
                    pass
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


ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctx.load_cert_chain(os.path.join(CERTS, 'srv-rsa.pem'), os.path.join(CERTS, 'srv-rsa.key'))
pi, pt, pc = listen(), listen(), listen()
threading.Thread(target=accept, args=(pi, False), daemon=True).start()
threading.Thread(target=accept, args=(pt, True), daemon=True).start()


def ctl_accept():
    while True:
        c, _ = pc.accept()
        threading.Thread(target=control, args=(c,), daemon=True).start()


threading.Thread(target=ctl_accept, daemon=True).start()
print('ports', pi.getsockname()[1], pt.getsockname()[1], pc.getsockname()[1], flush=True)
while True:
    time.sleep(3600)
