#!/usr/bin/env python3
"""О70.3 o70ftp: an FTP server of the test, passive only, 127.0.0.1. ftpsrv.py <folder> [mode [log [port]]] prints its port.
Users: anonymous (any password), user / secret. Modes, joined by "+": mlsd (FEAT: MLST, UTF8), unix (default: LIST as ls -l), dos (LIST as IIS),
1251 (the names on the wire in CP1251), nosize (no SIZE), liar (FEAT says MLSD, it answers 500), idle (the first connection is dropped at its
4th CWD without a word), slow (8 KB, then a wait), evil (names that lead out of the folder in the listing)."""
import os, select, socket, sys, threading, time

root = os.path.abspath(sys.argv[1])
mode = set((sys.argv[2] if len(sys.argv) > 2 else 'unix').split('+'))
enc = 'cp1251' if '1251' in mode else 'utf-8'
log = open(sys.argv[3], 'w', buffering=1) if len(sys.argv) > 3 else None
MON = 'Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec'.split()
NOW = 1798459200                        # 2026-12-28 12:00:00 UTC, the emulator's clock
conns = 0


def listing(d, mlsd):
    out = []
    for n in sorted(os.listdir(d)):
        p = os.path.join(d, n)
        s = os.lstat(p)
        isdir, link = os.path.isdir(p) and not os.path.islink(p), os.path.islink(p)
        t = time.gmtime(int(s.st_mtime))
        if mlsd:
            k = 'type=OS.unix=slink:' + os.readlink(p) if link else 'type=dir' if isdir else 'type=file;size=%d' % s.st_size
            out.append('modify=%s;%s; %s' % (time.strftime('%Y%m%d%H%M%S', t), k, n))
        elif 'dos' in mode:
            out.append('%s  %20s %s' % (time.strftime('%m-%d-%y  %I:%M%p', t), '<DIR>         ' if isdir else s.st_size, n))
        else:
            when = '%02d:%02d' % (t.tm_hour, t.tm_min) if NOW - 180 * 86400 < s.st_mtime <= NOW else ' %d' % t.tm_year
            out.append('%s %3d %-8s %-8s %8d %s %2d %5s %s%s' % ('l' if link else 'd' if isdir else '-', 1, 'ftp', 'ftp', s.st_size, MON[t.tm_mon - 1], t.tm_mday, when, n,
                       ' -> ' + os.readlink(p) if link else ''))
            out[-1] = out[-1][0] + 'rwxr-xr-x' + out[-1][1:]
    if mlsd:
        out.insert(0, 'type=cdir; .')
    elif 'dos' not in mode:
        out.insert(0, 'total 12')
    if 'evil' in mode and d.rstrip('/') == root:
        out += ['-rw-r--r-- 1 a b 3 Jan 1 2020 ../../out.txt', '-rw-r--r-- 1 a b 3 Jan 1 2020 ..', 'drwxr-xr-x 1 a b 3 Jan 1 2020 /etc', '-rw-r--r-- 1 a b 7 Jan 1 2020 a\\b:c?.txt']
    return ''.join(x + '\r\n' for x in out)


def session(c, first):
    f = c.makefile('rb')
    cwd, user, ok, data, frm, cwds, binary = '/', '', False, None, None, 0, False

    def say(s):
        if log:
            log.write('  ' + s + '\n')
        c.sendall(s.encode(enc, 'replace') + b'\r\n')

    def real(a):
        v = os.path.normpath(a if a.startswith('/') else cwd + '/' + a).lstrip('/')
        if 'evil' in mode and v.endswith('a\\b:c?.txt'):
            v = 'readme.txt'
        return '/' + v, os.path.join(root, v) if v else root
    say('220-FTP of the test')
    say('220 ready')
    while True:
        ln = f.readline()
        if not ln:
            return
        ln = ln.decode(enc, 'replace').rstrip('\r\n')
        if log:
            log.write((ln if not ln.startswith('PASS') else 'PASS ***') + '\n')
        verb, _, arg = ln.partition(' ')
        verb = verb.upper()
        try:
            if verb == 'USER':
                user, ok = arg, False
                say('331 Password.')
            elif verb == 'PASS':
                ok = user == 'anonymous' or (user, arg) == ('user', 'secret')
                say('230 In.' if ok else '530 Wrong.')
            elif verb == 'QUIT':
                say('221 Bye.')
                return
            elif verb == 'FEAT' and mode & {'mlsd', 'liar'}:
                say('211-Features:\r\n MLST type*;size*;modify*;\r\n UTF8\r\n211 End')
            elif not ok:
                say('530 Log in.')
            elif verb in ('TYPE', 'NOOP', 'OPTS'):
                binary = binary or (verb, arg) == ('TYPE', 'I')
                say('200 OK.')
            elif verb == 'CWD':
                cwds += 1
                if 'idle' in mode and first and cwds == 4:
                    c.shutdown(socket.SHUT_RDWR)
                    return
                v, p = real(arg)
                if os.path.isdir(p) and os.access(p, os.R_OK):
                    cwd = v
                    say('250 OK.')
                else:
                    say('550 No such folder.')
            elif verb == 'PASV':
                data = socket.socket()
                data.bind(('127.0.0.1', 0))
                data.listen(1)
                data.settimeout(20)
                p = data.getsockname()[1]
                say('227 Entering Passive Mode (10,9,9,9,%d,%d).' % (p >> 8, p & 255))
            elif verb in ('LIST', 'RETR', 'STOR') or (verb == 'MLSD' and 'mlsd' in mode):
                v, p = real(arg)
                if verb == 'RETR' and not os.path.isfile(p):
                    data.close()
                    say('550 No such file.')
                    continue
                if verb == 'STOR' and (not os.path.isdir(os.path.dirname(p)) or os.path.basename(p).startswith('denied')):
                    data.close()
                    say('553 Not allowed.')
                    continue
                say('150 Here it is.')
                d, _ = data.accept()
                data.close()
                cut = False
                with d:
                    d.settimeout(20)
                    if verb in ('LIST', 'MLSD'):
                        d.sendall(listing(real('')[1] if not arg else p, verb == 'MLSD').encode(enc, 'replace'))
                    elif verb == 'RETR':
                        b = open(p, 'rb').read()
                        if not binary:
                            b = b.replace(b'\n', b'\r\n')
                        try:
                            if 'slow' in mode and len(b) > 8192:
                                d.sendall(b[:8192])
                                b = b[8192:]
                                if select.select([d], [], [], 15)[0]:
                                    raise OSError
                            d.sendall(b)
                        except OSError:
                            cut = True
                    else:
                        with open(p, 'wb') as g:
                            while x := d.recv(65536):
                                g.write(x)
                        stamp(p)
                say('426 Cut.' if cut else '226 Done.')
            elif verb == 'SIZE' and 'nosize' not in mode:
                p = real(arg)[1]
                say('213 %d' % os.path.getsize(p) if os.path.isfile(p) else '550 No such file.')
            elif verb == 'DELE':
                os.unlink(real(arg)[1])
                say('250 Deleted.')
            elif verb == 'RMD':
                os.rmdir(real(arg)[1])
                say('250 Removed.')
            elif verb == 'MKD':
                os.mkdir(real(arg)[1])
                stamp(real(arg)[1])
                say('257 Made.')
            elif verb == 'RNFR':
                frm = real(arg)[1]
                say('350 And to?' if os.path.lexists(frm) else '550 No such file.')
            elif verb == 'RNTO':
                os.rename(frm, real(arg)[1])
                say('250 Renamed.')
            else:
                say('500 Not known.')
        except OSError as e:
            if e.filename is None:
                raise
            say('550 ' + e.strerror)


def stamp(p):                           # what is made here now has the test's time, not today's
    os.utime(p, (NOW, NOW))
    if os.path.dirname(p) != root:
        os.utime(os.path.dirname(p), (NOW, NOW))


def run(c, first):
    try:
        session(c, first)
    except OSError:
        pass
    finally:
        c.close()


s = socket.socket()
s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
s.bind(('127.0.0.1', int(sys.argv[4]) if len(sys.argv) > 4 else 0))
s.listen(8)
print(s.getsockname()[1], flush=True)
while True:
    c, _ = s.accept()
    conns += 1
    threading.Thread(target=run, args=(c, conns == 1), daemon=True).start()
