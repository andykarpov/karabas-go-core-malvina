#!/usr/bin/env python3
"""Б3 b3less: less (apps/cmd/less.c built on the host) on a pty of 80 x 25, keys in, the screen out through the
terminal's own VT model (vtdump: apps/term/vt.c), checked against the sketch b3-less.png (L1-L6).
  lesstest.py LESS VTDUMP [--first]   (--first: stop at the first wrong check, for the mutants)
Exit code: the number of wrong checks."""
import fcntl
import os
import select
import struct
import subprocess
import sys
import tempfile
import termios
import time

LESS, VTDUMP = sys.argv[1], sys.argv[2]
FIRST = '--first' in sys.argv
COLS, ROWS = 80, 25
bad = 0
n_ok = 0


class Wrong(Exception):
    pass


def check(what, got, want):
    global bad, n_ok
    if got == want:
        n_ok += 1
        print('%-58s ok' % what)
        return
    bad += 1
    print('%-58s WRONG\n    got  %r\n    want %r' % (what, got, want))
    if FIRST:
        raise Wrong()


class Screen:
    def __init__(self, dump):
        self.rows, self.masks, self.status = [], {}, None
        for ln in dump.split('\n'):
            if ln.startswith('T '):
                self.rows.append(ln[2:])
            elif ln == 'T':
                self.rows.append('')
            elif ln.startswith('M '):
                self.masks[len(self.rows) - 1] = ln[2:]
            elif ln == 'S':
                self.status = len(self.rows)
            elif ln.startswith('C '):
                self.cur = tuple(int(x) for x in ln[2:].split())
            elif ln.startswith('A '):
                self.alt = int(ln[2:])

    def stat(self):
        return self.rows[ROWS - 1]

    def left(self):
        return self.stat().split('  ')[0].strip()

    def right(self):
        return self.stat().strip().split('  ')[-1].strip()

    def hits(self, r):
        """the highlighted words of row r"""
        m = self.masks.get(r, '')
        t, out, w = self.rows[r], [], ''
        for i, ch in enumerate(m):
            if ch == '^':
                w += t[i] if i < len(t) else ' '
            elif w:
                out.append(w)
                w = ''
        if w:
            out.append(w)
        return out


class Pty:
    """a program on a new pty (its controlling terminal: less opens /dev/tty for the keys of a pipe)"""

    def __init__(self, argv, cwd, stdin_pipe=None):
        self.m, s = os.openpty()
        fcntl.ioctl(s, termios.TIOCSWINSZ, struct.pack('HHHH', ROWS, COLS, 0, 0))
        name = os.ttyname(s)

        def child():
            os.setsid()
            fd = os.open(name, os.O_RDWR)
            fcntl.ioctl(fd, termios.TIOCSCTTY, 0)
            os.close(fd)
        self.p = subprocess.Popen(argv, cwd=cwd, stdin=s if stdin_pipe is None else stdin_pipe, stdout=s, stderr=s,
                                  preexec_fn=child, close_fds=True, env=dict(os.environ, LC_ALL='C'))
        os.close(s)
        self.out = b''

    def pump(self, quiet=0.05, limit=5.0):
        t0 = time.time()
        last = time.time()
        while time.time() - t0 < limit:
            r, _, _ = select.select([self.m], [], [], 0.02)
            if r:
                try:
                    d = os.read(self.m, 65536)
                except OSError:
                    break
                if not d:
                    break
                self.out += d
                last = time.time()
            elif time.time() - last > quiet:
                break

    def keys(self, k, quiet=0.05):
        for ch in ([k] if isinstance(k, bytes) else [k.encode()]):
            os.write(self.m, ch)
        self.pump(quiet)
        return self.screen()

    def screen(self):
        d = subprocess.run([VTDUMP, str(COLS), str(ROWS)], input=self.out, capture_output=True).stdout.decode()
        return Screen(d)

    def end(self, timeout=3):
        try:
            code = self.p.wait(timeout)
        except subprocess.TimeoutExpired:
            self.p.kill()
            code = -1
        self.pump(0.05, 1)
        return code


L10 = 'Line 10: ' + 'long ' * 25 + 'END'


def main():
    w = tempfile.mkdtemp()
    with open(os.path.join(w, 'f.txt'), 'w') as f:
        for i in range(1, 61):
            if i == 45:
                f.write('Line 45: the word Malvina here\n')
            elif i == 50:
                f.write('Line 50: and malvina again, Строка тоже\n')
            elif i == 10:
                f.write(L10 + '\n')   # 137 columns: 2 rows wrapped
            elif i == 12:
                f.write('Line 12:\ttab\x01ctl\n')
            else:
                f.write('Line %d — example text for less\n' % i)
    with open(os.path.join(w, 'g.txt'), 'w') as f:
        f.write('second file\nno newline at the end')

    # L1, L6: the page; q: the shell's screen as it was (the alternate screen)
    t = Pty(['sh', '-c', 'echo before; %s f.txt; echo "after $?"' % LESS], w)
    t.pump(0.3)
    s = t.screen()
    check('L1 alternate screen on', s.alt, 1)
    check('L1 row 0', s.rows[0], 'Line 1 — example text for less')
    check('L1 line 10 wrapped: its second row', s.rows[10], L10[80:])
    check('L1 tab as spaces, control as ?', s.rows[12], 'Line 12:        tab?ctl')
    check('L1 status left', s.left(), ':')
    check('L1 status right', s.right(), 'f.txt · lines 1–23 of 60 · 38 %')
    check('L1 the status row grey', s.status, ROWS - 1)
    s = t.keys(' ')
    check('Space: a page', (s.rows[0], s.right()), ('Line 24 — example text for less', 'f.txt · lines 24–47 of 60 · 78 %'))
    s = t.keys('b')
    check('b: back', s.rows[0], 'Line 1 — example text for less')
    s = t.keys('G')
    check('G: the end', (s.rows[23], s.right()), ('Line 60 — example text for less', 'f.txt · lines 37–60 of 60 · 100 %'))
    s = t.keys(' ')
    check('Space at the end: stays', s.rows[23], 'Line 60 — example text for less')
    s = t.keys('g')
    s = t.keys('jjj')
    check('g, j j j', s.rows[0], 'Line 4 — example text for less')
    s = t.keys('k')
    check('k', s.rows[0], 'Line 3 — example text for less')
    s = t.keys('jjjjjjjj')
    check('j into a wrapped line: its second row on top', s.rows[0], L10[80:])
    s = t.keys('\033[A')
    check('Up', s.rows[0][:8], 'Line 10:')
    s = t.keys('d')
    check('d: half a page', s.rows[0], 'Line 21 — example text for less')
    s = t.keys('\x15')
    check('Ctrl+U: half a page back', s.rows[0][:8], 'Line 10:')
    s = t.keys('\033[6~')
    check('PgDn', s.rows[0], 'Line 33 — example text for less')
    s = t.keys('\033[5~')
    check('PgUp', s.rows[0][:8], 'Line 10:')
    s = t.keys('\033[F')
    check('End', s.rows[23], 'Line 60 — example text for less')
    s = t.keys('\033[H')
    check('Home', s.rows[0], 'Line 1 — example text for less')

    # L2: the search
    s = t.keys('/malv')
    check('L2 / typed on the status row', (s.left(), s.cur), ('/malv', (5, 24)))
    s = t.keys('\r')
    check('L2 found: line 45 shown (the page: the text\'s last)', (s.rows[0][:8], s.rows[8]), ('Line 37 ', 'Line 45: the word Malvina here'))
    check('L2 the count (folded: both)', s.left(), 'found: 2')
    check('L2 highlighted on line 45', s.hits(8), ['Malv'])
    check('L2 and on line 50', s.hits(13), ['malv'])
    s = t.keys('n')
    check('n: line 50', s.left(), 'found: 2')
    s = t.keys('n')
    check('n past the last: not found, stays', (s.left(), s.rows[0][:8]), ('Not found: «malv»', 'Line 37 '))
    s = t.keys('gN')
    check('N from the start: none before', s.left(), 'Not found: «malv»')
    s = t.keys('g/tab\r')
    check('found in the middle: on top', s.rows[0][:8], 'Line 12:')
    s = t.keys('/Malv\r')
    check('a capital: the case kept', s.left(), 'found: 1')
    s = t.keys('g?malvina\r')
    check('? from the start: none before', s.left(), 'Not found: «malvina»')
    s = t.keys('G?malvina\r')
    check('? from the end: line 50 (shown)', (s.left(), s.hits(13)), ('found: 2', ['malvina']))
    s = t.keys('N')
    check('N after ?: forward: none after 50', s.left(), 'Not found: «malvina»')
    s = t.keys('n')
    check('n after ?: back: 45', s.hits(8), ['Malvina'])
    s = t.keys('g/строка\r')
    check('Cyrillic folded', (s.rows[0][:8], s.hits(13)), ('Line 37 ', ['Строка']))
    s = t.keys('g/zzz\r')
    check('L2 not found: the text stays', (s.left(), s.rows[0]), ('Not found: «zzz»', 'Line 1 — example text for less'))
    s = t.keys('/\r')
    check('/ Enter: the last one again', s.left(), 'Not found: «zzz»')
    s = t.keys('g/Line 1\r')
    check('highlighted on the screen: lines 1, 10-19', (s.hits(0), sum(1 for r in range(23) if s.hits(r))), (['Line 1'], 11))
    s = t.keys('\033')
    s = t.keys('u')
    check('Esc u: no highlighting', s.masks, {})
    s = t.keys('/ab\x7f\x7f\x7f')
    check('Backspace past the start: cancelled', s.left(), ':')
    s = t.keys('/ab\033')
    time.sleep(0.1)
    s = t.keys('')
    check('Esc: cancelled', s.left(), ':')

    # L3: -N, -S
    s = t.keys('g-N')
    check('L3 -N: numbers', s.rows[0], '     1 Line 1 — example text for less')
    check('L3 -N: the message', s.left(), 'line numbers: on')
    check('L3 -N: the flag on the right', s.right(), '-N · f.txt · lines 1–23 of 60 · 38 %')
    s = t.keys('-S')
    check('L3 -S: line 10 cut, ">" at the edge', (s.rows[9][:16], s.rows[9][-1:], len(s.rows[9])),
          ('    10 Line 10: ', '>', COLS))
    check('L3 -S: one row a line', s.rows[23][:9], '    24 Li')
    s = t.keys('\033[C')
    check('L3 Right: half a screen sideways', (s.rows[9], s.right()[:20]), ('    10 ' + L10[36:36 + 72] + '>', '-N -S · column 37 · '))
    s = t.keys('\033[C\033[C')
    check('L3 the line\'s end: no ">"', s.rows[9], '    10 ' + L10[108:])
    s = t.keys('\033[D\033[D\033[D\033[D')
    check('L3 Left to the start', s.rows[9][:16], '    10 Line 10: ')
    s = t.keys('-N')
    s = t.keys('-S')
    check('-N -S off', (s.rows[0], s.right()), ('Line 1 — example text for less', 'f.txt · lines 1–23 of 60 · 38 %'))

    # = and h (L5)
    s = t.keys('=')
    check('=: the numbers', s.left(), 'f.txt · lines: 60 · bytes: %d · 38 %%' % os.path.getsize(os.path.join(w, 'f.txt')))
    s = t.keys('h')
    check('L5 help: the title', s.rows[1].strip(), 'less — keys')
    check('L5 help: the status, the left side only', s.stat().strip(), 'Help — q back')
    s = t.keys('q')
    check('L5 q: back to the text', s.rows[0], 'Line 1 — example text for less')

    s = t.keys('q')
    code = t.end()
    s = t.screen()
    check('L6 q: the shell\'s screen back', (s.alt, s.rows[0], s.rows[1]), (0, 'before', 'after 0'))

    # files: :n :p, a missing one, a file with no last newline
    t = Pty(['sh', '-c', '%s nope f.txt g.txt; echo "code $?"' % LESS], w)
    t.pump(0.3)
    s = t.screen()
    check('files: the first readable', s.right(), 'f.txt · file 1 of 2 · lines 1–23 of 60 · 38 %')
    s = t.keys(':n')
    check(':n: the next', (s.rows[0], s.rows[1], s.right()), ('second file', 'no newline at the end', 'g.txt · file 2 of 2 · lines 1–2 of 2 · 100 %'))
    s = t.keys(':n')
    check(':n at the last', s.left(), 'No next file')
    s = t.keys(':p')
    check(':p', s.rows[0], 'Line 1 — example text for less')
    s = t.keys('\x03')
    t.end()
    s = t.screen()
    check('Ctrl+C: out; the missing one said, code 1', (s.rows[0], s.rows[1]), ('less: nope: no such file or directory', 'code 1'))

    # a pipe: the keys from the terminal
    t = Pty(['sh', '-c', 'seq 1 100 | %s; echo "code $?"' % LESS], w)
    t.pump(0.3)
    s = t.screen()
    check('pipe: the first page', (s.rows[0], s.rows[23], s.right()), ('1', '24', 'lines 1–24'))
    s = t.keys('G')
    check('pipe: G', (s.rows[23], s.right()), ('100', 'lines 77–100 of 100 · 100 %'))
    s = t.keys('q')
    t.end()
    check('pipe: q', t.screen().rows[0], 'code 0')

    # L4: F, a file growing (opened only while read)
    with open(os.path.join(w, 's6.txt'), 'w') as f:
        for i in range(1, 31):
            f.write('STAT %d\n' % i)
    t = Pty([LESS, 's6.txt'], w)
    t.pump(0.3)
    s = t.keys('F', 0.5)
    check('L4 F: the end, waiting', (s.rows[23], s.left()), ('STAT 30', 'Waiting for new lines… Ctrl+C — stop'))
    with open(os.path.join(w, 's6.txt'), 'a') as f:
        f.write('STAT 31\nSTAT 3')
    s = t.keys('', 0.6)
    check('L4 new lines come (the last one not ended)', (s.rows[22], s.rows[23]), ('STAT 31', 'STAT 3'))
    with open(os.path.join(w, 's6.txt'), 'a') as f:
        f.write('2\n')
    s = t.keys('', 0.6)
    check('L4 the last one grows', s.rows[23], 'STAT 32')
    s = t.keys('\x03')
    check('L4 Ctrl+C: browsing again', (s.left(), s.right()), (':', 's6.txt · lines 9–32 of 32 · 100 %'))
    s = t.keys('g')
    check('L4 then g', s.rows[0], 'STAT 1')
    t.keys('q')
    check('q: code 0', t.end(), 0)

    print('b3less: %d checks ok, %d wrong' % (n_ok, bad))


try:
    main()
except Wrong:
    pass
sys.exit(min(bad, 100))
