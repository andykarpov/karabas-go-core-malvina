#!/usr/bin/env python3
"""Н1.6 n16cmd: the PC's side. Prints "ports H S G L U T F" (HTTP, HTTPS, Gopher, line, UDP echo, telnet, FTP) and serves until
killed, on 127.0.0.1. HTTPS: tests/n1tlsc/certs/srv-rsa.pem (names test.malvina, localhost; CA ca-rsa).
HTTP(S)/1.0 GET paths (bytes: the pattern (i * 7 + (i >> 8)) & 255):
  /len/N   Content-Length N, N bytes;   /nolen/N  no Content-Length, N bytes, then the close;
  /cut/N   Content-Length N, N / 2 bytes, then the close;   /404  404 Not Found;
  /302     302 to /len/10;   /loop  302 to itself;   /slow/N  Content-Length N, in 20 pieces 0.5 s apart;
  /ua      the request's User-Agent line as the body (text).
Gopher: any selector -> "gopher <selector>\\r\\n.\\r\\n". Line: reads one line, answers "got <line>\\n", closes.
UDP: each datagram back with "u:" before it.
Telnet: IAC DO TTYPE, DO NAWS, WILL ECHO, WILL SGA, then "login: " echoing what comes (IAC IAC = one 0xFF) up to CR LF;
then "hello <name> tt=<TTYPE IS> naws=<w>x<h> do=<options the client sent DO for> will=<WILL>\r\n" (a 0xFF byte doubled
in it) and the close. The client's answers to SB TTYPE SEND are read too.
FTP: files in memory, passive only (ftp() below): users anonymous (any password) and andy / secret; PASV names
10.9.9.9 (a server behind NAT: the client must use the control connection's host)."""
import os
import socket
import ssl
import sys
import threading
import time

HOST = '127.0.0.1'
CERTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'n1tlsc', 'certs')


def pattern(n):
    return bytes(((i * 7 + (i >> 8)) & 255) for i in range(n))


def http(c):
    with c:
        c.settimeout(60)
        q = b''
        while b'\r\n\r\n' not in q:
            d = c.recv(4096)
            if not d:
                return
            q += d
        lines = q.split(b'\r\n')
        path = lines[0].split(b' ')[1].decode()
        ua = next((l for l in lines if l.lower().startswith(b'user-agent:')), b'')

        def send(code, body, length=True, head=b''):
            h = b'HTTP/1.0 %d X\r\n' % code + head
            if length:
                h += b'Content-Length: %d\r\n' % len(body)
            c.sendall(h + b'\r\n' + body)
        p = path.split('/')
        if path == '/302':
            send(302, b'', head=b'Location: /len/10\r\n')
        elif path == '/loop':
            send(302, b'', head=b'Location: /loop\r\n')
        elif path == '/ua':
            send(200, ua + b'\n')
        elif len(p) == 3 and p[1] in ('len', 'nolen', 'cut', 'slow') and p[2].isdigit():
            n = int(p[2])
            b = pattern(n)
            if p[1] == 'len':
                send(200, b)
            elif p[1] == 'nolen':
                send(200, b, length=False)
            elif p[1] == 'cut':
                c.sendall(b'HTTP/1.0 200 OK\r\nContent-Length: %d\r\n\r\n' % n + b[:n // 2])
            else:
                c.sendall(b'HTTP/1.0 200 OK\r\nContent-Length: %d\r\n\r\n' % n)
                k = (n + 19) // 20
                for i in range(0, n, k):
                    time.sleep(0.5)
                    c.sendall(b[i:i + k])
        else:
            send(404, b'no\n')
        if isinstance(c, ssl.SSLSocket):
            try:
                c.unwrap()
            except (OSError, ssl.SSLError):
                pass


def gopher(c):
    with c:
        c.settimeout(20)
        q = b''
        while not q.endswith(b'\r\n'):
            d = c.recv(256)
            if not d:
                return
            q += d
        c.sendall(b'gopher ' + q + b'.\r\n')


def line(c):
    with c:
        c.settimeout(20)
        q = b''
        while not q.endswith(b'\n'):
            d = c.recv(256)
            if not d:
                return
            q += d
        c.sendall(b'got ' + q)


IAC, DONT, DO, WONT, WILL, SB, SE = 255, 254, 253, 252, 251, 250, 240


def telnet(c):
    with c:
        c.settimeout(20)
        c.sendall(bytes([IAC, DO, 24, IAC, DO, 31, IAC, WILL, 1, IAC, WILL, 3]))
        tt, naws, dos, wills, name, asked = '', '', [], [], b'', False
        buf = b''

        def more():
            d = c.recv(256)
            if not d:
                raise OSError('closed')
            return d
        while True:
            if not buf:
                buf = more()
            b, buf = buf[0], buf[1:]
            if b == IAC:
                while not buf:
                    buf = more()
                v, buf = buf[0], buf[1:]
                if v == IAC:
                    name += b'\xff'
                    c.sendall(bytes([IAC, IAC]))
                    continue
                if v in (DO, DONT, WILL, WONT):
                    while not buf:
                        buf = more()
                    o, buf = buf[0], buf[1:]
                    if v == DO:
                        dos.append(o)
                    if v == WILL:
                        wills.append(o)
                        if o == 24 and not asked:
                            asked = True
                            c.sendall(bytes([IAC, SB, 24, 1, IAC, SE]))
                            c.sendall(b'login: ')
                    continue
                if v == SB:
                    sb = b''
                    while not sb.endswith(bytes([IAC, SE])):
                        while not buf:
                            buf = more()
                        sb, buf = sb + buf[:1], buf[1:]
                    sb = sb[:-2]
                    if sb[:2] == bytes([24, 0]):
                        tt = sb[2:].decode()
                    elif sb[:1] == bytes([31]) and len(sb) == 5:
                        naws = '%dx%d' % (sb[1] * 256 + sb[2], sb[3] * 256 + sb[4])
                continue
            if b == 13:
                continue
            if b == 10:
                break
            name += bytes([b])
            c.sendall(bytes([b]))
        line = b'\r\nhello ' + name + b' tt=%s naws=%s do=%s will=%s\r\n' % (
            tt.encode(), naws.encode(), ','.join(map(str, dos)).encode(), ','.join(map(str, wills)).encode())
        c.sendall(line.replace(b'\xff', b'\xff\xff'))


FTP_PASS = {'anonymous': None, 'andy': 'secret'}   # None: any password


def ftp(c):
    """an FTP server on files in memory (passive only): / with hello.txt, big.bin (20000 bytes, the pattern), pub/"""
    files = {'/hello.txt': b'hello ftp\n', '/big.bin': pattern(20000), '/my notes.txt': b'spaces ok\n'}
    dirs = {'/', '/pub'}
    # not listed; RETR ends with 426 (as Rebex after the ESP8266's reset): all of the file / its first 4 bytes
    rst = {'/rst.txt': (b'all of it\n', 10), '/cut.txt': (b'only half of it\n', 4)}
    with c:
        c.settimeout(30)
        f = c.makefile('rb')
        cwd, user, ok, data = '/', None, False, None

        def say(s):
            c.sendall(s.encode() + b'\r\n')

        def path(a):
            p = a if a.startswith('/') else (cwd.rstrip('/') + '/' + a)
            return p if p == '/' else p.rstrip('/')
        say('220-Welcome to the Malvina test FTP')
        say('220 ready')
        while True:
            ln = f.readline()
            if not ln:
                return
            ln = ln.decode(errors='replace').rstrip('\r\n')
            verb, _, arg = ln.partition(' ')
            verb = verb.upper()
            if verb == 'USER':
                user, ok = arg, False
                say('331 Password, please.')
            elif verb == 'PASS':
                ok = user in FTP_PASS and FTP_PASS[user] in (None, arg)
                say('230 Logged in.' if ok else '530 Login incorrect.')
            elif verb == 'QUIT':
                say('221 Bye.')
                return
            elif not ok:
                say('530 Not logged in.')
            elif verb == 'TYPE':
                say('200 Type set to ' + arg + '.')
            elif verb == 'PWD':
                say('257 "%s"' % cwd)
            elif verb == 'CWD':
                if path(arg) in dirs:
                    cwd = path(arg)
                    say('250 OK.')
                else:
                    say('550 No such directory.')
            elif verb == 'CDUP':
                cwd = cwd.rsplit('/', 1)[0] or '/'
                say('250 OK.')
            elif verb == 'PASV':
                data = socket.socket()
                data.bind((HOST, 0))
                data.listen(1)
                data.settimeout(30)
                p = data.getsockname()[1]
                say('227 Entering Passive Mode (10,9,9,9,%d,%d).' % (p >> 8, p & 255))   # as behind NAT: not its address
            elif verb in ('LIST', 'NLST', 'RETR', 'STOR'):
                if not data:
                    say('425 Use PASV first.')
                    continue
                if verb == 'RETR' and path(arg) not in files and path(arg) not in rst:
                    data.close()
                    data = None
                    say('550 No such file.')
                    continue
                say('150 Opening the data connection.')
                d, _ = data.accept()
                data.close()
                data = None
                with d:
                    d.settimeout(30)
                    if verb in ('LIST', 'NLST'):
                        base = path(arg) if arg else cwd
                        names = sorted([n for n in files if n.rsplit('/', 1)[0] == base.rstrip('/')] +
                                       [n for n in dirs if n != '/' and n.rsplit('/', 1)[0] == base.rstrip('/')])
                        for n in names:
                            nm = n.rsplit('/', 1)[1]
                            if verb == 'NLST':
                                d.sendall(nm.encode() + b'\r\n')
                            elif n in dirs:
                                d.sendall(b'drwxr-xr-x 1 ftp ftp 0 Dec 13 12:00 ' + nm.encode() + b'\r\n')
                            else:
                                d.sendall(b'-rw-r--r-- 1 ftp ftp %d Dec 13 12:00 ' % len(files[n]) + nm.encode() + b'\r\n')
                    elif verb == 'RETR' and path(arg) in rst:
                        b, n = rst[path(arg)]
                        d.sendall(b[:n])
                    elif verb == 'RETR':
                        d.sendall(files[path(arg)])
                    else:
                        b = b''
                        while True:
                            x = d.recv(4096)
                            if not x:
                                break
                            b += x
                        files[path(arg)] = b
                say('426 Transfer failed.' if verb == 'RETR' and path(arg) in rst else '226 Done.')
            elif verb == 'DELE':
                say('250 Deleted.' if files.pop(path(arg), None) is not None else '550 No such file.')
            elif verb == 'MKD':
                dirs.add(path(arg))
                say('257 "%s" created.' % path(arg))
            elif verb == 'RMD':
                say('250 Removed.' if path(arg) in dirs and not dirs.discard(path(arg)) else '550 No such directory.')
            elif verb == 'SIZE' and path(arg) in files:
                say('213 %d' % len(files[path(arg)]))
            elif verb == 'SIZE' and path(arg) in rst:
                say('213 %d' % len(rst[path(arg)][0]))
            else:
                say('502 Not implemented.')


ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctx.load_cert_chain(os.path.join(CERTS, 'srv-rsa.pem'), os.path.join(CERTS, 'srv-rsa.key'))
ctx.maximum_version = ssl.TLSVersion.TLSv1_2


def tls_http(c):
    try:
        c.settimeout(120)
        s = ctx.wrap_socket(c, server_side=True)
    except (OSError, ssl.SSLError):
        c.close()
        return
    http(s)


def quiet(f, c):
    try:
        f(c)
    except OSError:                     # the client went away (Ctrl+C, the mutants)
        pass


def serve(s, f):
    while True:
        c, _ = s.accept()
        threading.Thread(target=quiet, args=(f, c), daemon=True).start()


def tcp():
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind((HOST, 0))
    s.listen(8)
    return s


servers = [(tcp(), f) for f in (http, tls_http, gopher, line)]
tsrv = tcp()
threading.Thread(target=serve, args=(tsrv, telnet), daemon=True).start()
fsrv = tcp()
threading.Thread(target=serve, args=(fsrv, ftp), daemon=True).start()
for s, f in servers:
    threading.Thread(target=serve, args=(s, f), daemon=True).start()
u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
u.bind((HOST, 0))


def udp():
    while True:
        d, a = u.recvfrom(2048)
        u.sendto(b'u:' + d, a)


threading.Thread(target=udp, daemon=True).start()
print('ports', *[s.getsockname()[1] for s, _ in servers], u.getsockname()[1], tsrv.getsockname()[1], fsrv.getsockname()[1], flush=True)
time.sleep(int(sys.argv[1]) if len(sys.argv) > 1 else 900)
