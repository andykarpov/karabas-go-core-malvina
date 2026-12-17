#!/usr/bin/env python3
"""О18 o18mcode: Malvina Code (apps/mcode built on the host) on a pty of 80 x 25, keys in, the screen out through the
terminal's own VT model (vtdump: apps/term/vt.c with the colours), checked against the sketch o18-mcode.png (C1-C5);
then the plain answers (a pipe, operands) and the texts against the font (Malvina Mono's characters).
  mcodetest.py CODE VTDUMP SDK [--first]   (--first: stop at the first wrong check, for the mutants)
Exit code: the number of wrong checks."""
import fcntl
import json
import os
import re
import select
import shutil
import struct
import subprocess
import sys
import tempfile
import termios
import time

CODE, VTDUMP, SDK = sys.argv[1], sys.argv[2], sys.argv[3]
FIRST = '--first' in sys.argv
COLS, ROWS = 80, 25
bad = 0
n_ok = 0
RULE = '─' * COLS
HINT = '? for help   Esc to clear   Ctrl+C to quit'
OHINT = 'online: karabas.uk   /offline without the network   Ctrl+C to quit'
HERE = os.path.dirname(os.path.abspath(__file__))
TMP = tempfile.mkdtemp()
HELLO = ['Hello! I am all ears. Well, all UART.', 'Hi! Glad you came: I was bored doing nothing at 8 MIPS.',
         'Good day! Ask away, I am warmed up (the 68000 is, at least).']
VERBS = ['Thinking', 'Waiting for the SDRAM', 'Asking Karabas', 'Polishing the golden key', 'Counting on DIVU',
         'Looking for sense in the ROM', 'Warming up the 68000', 'Blitting thoughts', 'Feeding Artemon',
         'Rereading the manual', 'Flipping bits', 'Defragmenting brains', 'Waiting for the vblank', 'Burying gold coins']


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
        self.rows, self.fg = [], []
        for ln in dump.split('\n'):
            if ln.startswith('T'):
                self.rows.append(ln[2:])
            elif ln.startswith('F'):
                self.fg.append(ln[2:])
            elif ln.startswith('C '):
                x, y, v = (int(a) for a in ln[2:].split())
                self.cur, self.shown = (x, y), v
            elif ln.startswith('R '):
                self.region = tuple(int(a) for a in ln[2:].split())

    def find(self, text):
        """the first row holding text, -1"""
        for i, r in enumerate(self.rows):
            if text in r:
                return i
        return -1

    def colour(self, r, x):
        f = self.fg[r]
        return f[x] if x < len(f) else '.'

    def talk(self):
        return [r for r in self.rows[:ROWS - 4]]


class Pty:
    """the program on a new pty, its controlling terminal (a new size: SIGWINCH, as Malvina's MV_SIG_WINCH)"""

    def __init__(self, argv):
        self.m, s = os.openpty()
        self.cols, self.rows = COLS, ROWS
        fcntl.ioctl(s, termios.TIOCSWINSZ, struct.pack('HHHH', ROWS, COLS, 0, 0))
        name = os.ttyname(s)

        def child():
            os.setsid()
            fd = os.open(name, os.O_RDWR)
            fcntl.ioctl(fd, termios.TIOCSCTTY, 0)
            os.close(fd)
        self.p = subprocess.Popen(argv, cwd='/', stdin=s, stdout=s, stderr=s, close_fds=True, preexec_fn=child)
        os.close(s)
        self.out = b''

    def resize(self, cols, rows, quiet=0.3, limit=8.0):
        self.cols, self.rows = cols, rows
        fcntl.ioctl(self.m, termios.TIOCSWINSZ, struct.pack('HHHH', rows, cols, 0, 0))
        self.pump(quiet, limit)
        return self.screen()

    def wait_for(self, text, limit=10.0):
        """the output until the screen shows text (the spinner writes all the time: no quiet to wait for)"""
        t0 = time.time()
        while time.time() - t0 < limit:
            self.pump(0.1, 0.5)
            s = self.screen()
            if s.find(text) >= 0:
                return s
        return self.screen()

    def pump(self, quiet=0.15, limit=8.0):
        t0 = last = time.time()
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

    def keys(self, k, quiet=0.15, limit=8.0):
        os.write(self.m, k.encode() if isinstance(k, str) else k)
        self.pump(quiet, limit)
        return self.screen()

    def screen(self):
        d = subprocess.run([VTDUMP, str(self.cols), str(self.rows)], input=self.out, capture_output=True).stdout.decode()
        return Screen(d)

    def end(self, timeout=3):
        try:
            code = self.p.wait(timeout)
        except subprocess.TimeoutExpired:
            self.p.kill()
            code = -1
        self.pump(0.05, 1)
        return code


def answer_after(s, q):
    """the answer's first row after the question q"""
    r = s.find('> ' + q)
    return s.rows[r + 2] if r >= 0 and r + 2 < len(s.rows) else None


def box(s, what, text=''):
    check(what + ': the box', (s.rows[ROWS - 4], s.rows[ROWS - 3], s.rows[ROWS - 2], s.rows[ROWS - 1]),
          (RULE, ('> ' + text).rstrip(), RULE, ' ' + HINT))


def main():
    # C1: the start
    t = Pty([CODE, '-s', '7', '-f', '4'])
    t.pump(0.3)
    s = t.screen()
    check('C1 the box top', s.rows[0][:2], '┌─')
    check('C1 the title', s.rows[1], '│           Malvina Code v0.1 · AI on a 68000               │')
    check('C1 the model', s.rows[2][12:56], 'Model:  Pinocchio-68k (context 64 KB, brains')
    check('C1 the folder', s.rows[3][12:21], 'Folder: /')
    check('C1 the bow', (s.rows[2][2:11], s.rows[3][2:11], s.rows[4][2:11]), ('██▄   ▄██', '█████████', '██▀   ▀██'))
    check('C1 the bow: magenta, the knot dark', (s.colour(3, 2), s.colour(3, 6)), ('d', '5'))
    check('C1 the title white, the version grey', (s.colour(1, 13), s.colour(1, 27)), ('f', '8'))
    check('C1 the box grey', (s.colour(0, 0), s.colour(6, 30)), ('8', '8'))
    check('C1 the tip', s.rows[8], ' Tip: ask anything. There will be an answer. A right one: no promises.')
    box(s, 'C1')
    check('C1 the talk scrolls above the box', s.region, (1, ROWS - 4))
    check('C1 the cursor on the input line', (s.cur, s.shown), ((2, ROWS - 3), 1))

    # C2: thinking (slow frames), C3: the answer
    t.keys(b'\033[?')   # noise: nothing (an unknown sequence)
    t.keys('xyz\033', quiet=0.2)
    s = t.screen()
    box(s, 'Esc alone: the line cleared')
    t.keys('privet')
    s = t.keys('\033[D\033[D\x08')
    check('the line editor: Left, Backspace', s.rows[ROWS - 3], '> priet')
    t.keys('\x15')
    t.p.kill()
    t.end()

    t = Pty([CODE, '-s', '11', '-f', '150'])
    t.pump(0.3)
    s = t.keys('hello there\r', quiet=0.1, limit=1.0)
    r = s.find('> hello there')
    check('C2 the question in the talk, grey', (r, s.colour(r, 2)), (10, '8'))
    spin = s.rows[r + 2]
    m = re.match(r'^(\S) (.+)… \((\d+) s · ↓ (\d+) tokens · Esc to stop\)$', spin)
    check('C2 the spinner row', bool(m), True)
    if m:
        check('C2 a frame of · • * +', m.group(1) in '·•*+', True)
        check('C2 a verb of the list', m.group(2) in VERBS, True)
        check('C2 the spinner magenta, its numbers grey', (s.colour(r + 2, 0), s.colour(r + 2, len(m.group(2)) + 5)), ('d', '8'))
    check('C2 the hint: thinking', s.rows[ROWS - 1], ' thinking… Esc to stop')
    check('C2 no cursor', s.shown, 0)
    s = t.wait_for('made up in')
    a = answer_after(s, 'hello there')
    check('C3 hello: a hello answer', a[2:] if a else None, a[2:] if a and a[2:] in HELLO else HELLO[0])
    check('C3 the bullet blue', (a[:2] if a else None, s.colour(r + 2, 0)), ('• ', 'c'))
    st = s.rows[r + 4]
    m = re.match(r'^  \(made up in (\d+)\.(\d) s · (\d+) tokens · \$0\.00\)$', st)
    check('C3 the time and the tokens', bool(m), True)
    tok1 = int(m.group(3)) if m else 0
    check('C3 the time: 2-5 s', 2 <= int(m.group(1)) <= 5 if m else None, True)
    box(s, 'C3')
    check('C3 the cursor back', s.shown, 1)

    # Esc while thinking
    t.keys('anything\r', quiet=0.1, limit=1.0)
    s = t.keys('\033', quiet=0.3)
    r = s.find('> anything')
    check('Esc while thinking: interrupted', s.rows[r + 2], '  (interrupted. I was not going to say anything clever anyway)')
    box(s, 'Esc while thinking')
    t.keys('again\r', quiet=0.1, limit=1.0)
    s = t.keys('\x03', quiet=0.3)
    r = s.find('> again')
    check('Ctrl+C while thinking: interrupted, not quit', (s.rows[r + 2][:15], t.p.poll()), ('  (interrupted.', None))

    # C5: the commands
    s = t.keys('/cost\r', quiet=0.3)
    r = s.find('> /cost')
    m = re.match(r'^• Total: \$0\.00\. Tokens: (\d+)\. Questions: (\d+)\.', s.rows[r + 2])
    check('C5 /cost: three asked, more tokens than the first', (m.group(2), int(m.group(1)) >= tok1) if m else None, ('3', True))
    s = t.keys('/help\r', quiet=0.3)
    r = s.find('> /help')
    rows = [x.split()[0] for x in s.rows[r + 2:r + 10]]
    check('C5 /help: the commands', rows, ['/help', '/clear', '/cost', '/model', '/online', '/local', '/about', '/exit'])
    check('C5 /help: blue commands', s.colour(r + 2, 2), 'c')
    s = t.keys('?\r', quiet=0.3)
    r = s.find('> ?')
    check('? as /help', s.rows[r + 2].split()[0] if r >= 0 else None, '/help')
    s = t.keys('/model\r', quiet=0.3)
    r = s.find('> /model')
    check('/model: the list, the one now', (s.rows[r + 3], s.rows[r + 4]), ('  1 Pinocchio-68k (now)', '  2 Malvina-Pro'))
    s = t.keys('/model 3\r', quiet=0.3)
    check('/model 3', s.rows[s.find('> /model 3') + 2], '• Model: Artemon-Turbo. You will not notice the difference.')
    s = t.keys('/model 9\r', quiet=0.3)
    check('/model 9', s.rows[s.find('> /model 9') + 2], '• No such model. There are three, and they are all the same.')
    s = t.keys('/offline\r', quiet=0.3)
    check('/offline when offline', s.rows[s.find('> /offline') + 2], '• Already offline.')
    s = t.keys('/what\r', quiet=0.3)
    check('an unknown command', s.rows[s.find('> /what') + 2], '• Unknown command /what. /help lists them.')
    s = t.keys('\033[A\033[A', quiet=0.3)
    check('Up Up: the history', s.rows[ROWS - 3], '> /offline')
    t.keys('\x15')
    s = t.keys('/clear\r', quiet=0.4)
    check('/clear: the banner again on top', (s.rows[1][:24], s.find('> /what')), ('│           Malvina Code', -1))
    box(s, '/clear')
    s = t.keys('/model\r', quiet=0.3)
    check('/clear keeps the model', s.rows[s.find('> /model') + 5], '  3 Artemon-Turbo (now)')
    s = t.keys('ask a question that is long enough to need a second row of the talk, as the sketch wraps it\r', quiet=0.3)
    r = s.find('> ask a question')
    check('a long question wrapped, the rest under it', s.rows[r + 1], '  sketch wraps it')

    # a new size: at the prompt (the screen made again, the line kept), while thinking (the question again)
    t.keys('abc', quiet=0.2)
    s = t.resize(97, 29)
    check('a new size at the prompt: the banner on top again', s.rows[1][:24], '│           Malvina Code')
    check('a new size: the box at the new bottom, the line kept', (s.rows[25], s.rows[26], s.rows[28]), ('─' * 97, '> abc', ' ' + HINT))
    check('a new size: the region above it', s.region, (1, 25))
    t.keys('\x15', quiet=0.2)
    t.keys('who are you\r', quiet=0.1, limit=0.6)
    s = t.resize(80, 25, quiet=0.1, limit=0.6)
    s = t.wait_for('made up in')
    r = s.find('> who are you')
    check('a new size while thinking: the question again, the answer', (r > 0, (s.rows[r + 2] if r > 0 else '')[:2], s.rows[ROWS - 4]), (True, '• ', RULE))

    # quitting
    s = t.keys('\x03', quiet=0.3)
    code = t.end()
    s = t.screen()
    check('Ctrl+C: quit 0', code, 0)
    r = s.find('Bye! Come back with more questions.')
    check('Ctrl+C: bye, the box gone, the region whole', (r >= 0, RULE in s.rows, s.region, s.shown), (True, False, (1, ROWS), 1))

    t = Pty([CODE, '-s', '3', '-f', '2'])
    t.pump(0.3)
    t.keys('/exit\r', quiet=0.3)
    check('/exit: quit 0', t.end(), 0)
    t = Pty([CODE, '-s', '3', '-f', '2'])
    t.pump(0.3)
    t.keys('\x04', quiet=0.3)
    check('Ctrl+D: quit 0', t.end(), 0)
    online()
    local()

    # C4: a show, keywords (a pipe: plain text, no escapes, no waiting)
    def plain(qs, seed='5', args=()):
        p = subprocess.run([CODE, '-s', seed] + list(args), input='\n'.join(qs).encode(), capture_output=True, timeout=10)
        return p.returncode, p.stdout.decode()
    code, o = plain(['почини баг в ядре'])
    check('C4 a bug: the show', o.split('\n')[:3], ['* Read(/System/kernel.mvx)', '  Read 41 220 bytes. All clear. Nothing is clear.', '* Update(task.c)'])
    check('C4 the show: nothing touched', '(no files were touched: I only pretend)' in o, True)
    check('a pipe: no escapes', '\033' in o, False)
    check('a pipe: quit 0', code, 0)
    for q, want in [('Привет!', HELLO), ('кто ты?', ['I am Malvina Code. My papa is a 68000, my mama is a Spartan-6.', 'An AI assistant. A for Artificial, I for Imaginary.']),
                    ('собери проект', None), ('расскажи анекдот', None), ('ZX Spectrum forever', None)]:
        _, o = plain([q])
        if want:
            check('keywords: ' + q, o.strip() in want, True)
    _, o = plain(['hi!'])
    check('keywords: a word with punctuation after it', o.strip() in HELLO, True)
    _, o = plain(['собери проект'])
    check('keywords: build: the Bash show', o.split('\n')[0], '* Bash(make -j 1000)')
    _, o = plain(['what is the meaning of life'])
    check('keywords: the meaning: the Search show', o.split('\n')[0], '* Search("the meaning of life")')
    _, o = plain(['hi'] * 8)
    a = [x for x in o.split('\n') if x]
    check('the same rule: never the same answer twice in a row', all(a[i] != a[i + 1] for i in range(len(a) - 1)) and len(a) == 8, True)
    _, o1 = plain(['what?', 'and?', 'so?'], seed='42')
    _, o2 = plain(['what?', 'and?', 'so?'], seed='42')
    check('a seed: the same answers', o1, o2)
    _, o3 = plain(['what?', 'and?', 'so?'], seed='43')
    check('another seed: other answers', o1 != o3, True)
    gen = set()
    for k in range(60):
        _, o = plain(['tell me something'], seed=str(1000 + k))
        gen.add(o.split('\n')[0][:2] == '* ')
    check('general questions: answers and shows both', gen, {True, False})
    p = subprocess.run([CODE, 'hello', 'there'], capture_output=True, timeout=10)
    check('operands: one plain answer', (p.returncode, p.stdout.decode().strip() in HELLO), (0, True))
    p = subprocess.run([CODE, '-x'], capture_output=True, timeout=10)
    check('a bad option: 2', p.returncode, 2)

    # the texts: only Malvina Mono's characters
    sys.path.insert(0, os.path.join(SDK, 'tools'))
    import mkmvf
    have = set(mkmvf.cmap('/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf')) & set(mkmvf.CHARS)
    text = open(os.path.join(SDK, 'apps/mcode/ru.cat'), encoding='utf-8').read()
    for f in ('code.c', 'mtext.c', 'net.c'):
        text += ''.join(re.findall(r'"((?:[^"\\\n]|\\.)*)"', open(os.path.join(SDK, 'apps/mcode', f), encoding='utf-8').read()))
    check('the texts: all characters in the font', sorted(set(c for c in text if ord(c) >= 32 and ord(c) not in have)), [])


def local():
    """О19: its own model (a tiny one: tests/o19llm/tiny.mvl; the answers are nonsense, the mechanics are real)"""
    tiny = os.path.join(SDK, 'tests/o19llm/tiny.mvl')
    lo = [CODE, '-l', '-m', tiny, '-s', '3', '-f', '20']
    t = Pty(lo)
    t.pump(0.3)
    s = t.screen()
    check('--local: the banner line', s.rows[4][12:58].rstrip(), 'Thinks with its own model, right on the 68000.')
    check('--local: the hint', s.rows[ROWS - 1], ' local: my own model   /offline for the canned answers   Ctrl+C to quit')
    s = t.keys('hello model\r', quiet=0.3)
    s = t.wait_for('(my own model ·')
    r = s.find('> hello model')
    f = next((i for i in range(r, len(s.rows)) if s.rows[i].startswith('  (my own model ·')), -1)
    m = re.match(r'^  \(my own model · \d+\.\d s · (\d+) tokens?\)$', s.rows[f] if f >= 0 else '')
    check('local: an answer, then its time and tokens', (r >= 0, f > r + 2, bool(m), m and int(m.group(1)) > 0), (True, True, True, True))
    check('local: the answer has text', any(x.strip() for x in s.rows[r + 2:f]) if r >= 0 and f > 0 else None, True)
    s = t.keys('/offline\r', quiet=0.3)
    check('local -> /offline: the usual hint', s.rows[ROWS - 1], ' ' + HINT)
    s = t.keys('/local\r', quiet=0.3)
    check('/local: the hint again', s.rows[ROWS - 1], ' local: my own model   /offline for the canned answers   Ctrl+C to quit')
    t.keys('\x03', quiet=0.2)
    t.end()
    t = Pty([CODE, '-l', '-m', '/nonexistent.mvl', '-s', '3', '-f', '2'])
    t.pump(0.3)
    t.keys('hi\r', quiet=0.1)
    s = t.wait_for('(no model file', limit=5)
    check('local, no model file: the note under my answer', '  (no model file /nonexistent.mvl: I answered myself)' in s.rows, True)
    t.keys('\x03', quiet=0.2)
    t.end()

    def plain(seed, args, q='hi'):
        return subprocess.run([CODE, '-s', seed] + args + [q], capture_output=True, timeout=20).stdout.decode()
    a, b, c = plain('5', ['-l', '-m', tiny]), plain('5', ['-l', '-m', tiny]), plain('6', ['-l', '-m', tiny])
    check('local plain: the same seed, the same answer; another seed, another', (a == b, a != c, len(a.strip()) > 0), (True, True, True))
    o = plain('3', ['--local', '-m', '/nonexistent.mvl'])
    check('local: no model file, the note and my answer', (o.split('\n')[0], o.split('\n')[1].strip() in HELLO),
          ('(no model file /nonexistent.mvl: I answered myself)', True))


def online():
    """О18.2: the server (fakesrv.py on 127.0.0.1), C6 of the sketch"""
    log = os.path.join(TMP, 'srv.log')
    srv = subprocess.Popen([sys.executable, os.path.join(HERE, 'fakesrv.py'), log], stdout=subprocess.PIPE)
    try:
        port = int(srv.stdout.readline())
        url = 'http://127.0.0.1:%d/api/malvina/code' % port
        on = [CODE, '-o', '-u', url, '-t', '3000', '-s', '3', '-f', '20']

        def after(s, q, text):
            """the row of text after the question q (the last one asked), -1"""
            r = max([i for i, x in enumerate(s.rows) if x == '> ' + q] or [-1])
            if r < 0:
                return -1
            return next((i for i in range(r, len(s.rows)) if text in s.rows[i]), -1)

        def last():
            with open(log, encoding='utf-8') as f:
                return json.loads(f.readlines()[-1])

        t = Pty(on)
        t.pump(0.3)
        s = t.screen()
        check('C6 --online: the banner line', s.rows[4][12:56], 'Asks karabas.uk. Sense still not guaranteed.')
        check('C6 --online: the hint', s.rows[ROWS - 1], ' ' + OHINT)
        t.keys('hello server\r', quiet=0.1, limit=0.5)
        s = t.screen()
        r = s.find('> hello server')
        check('C6 the spinner: asking karabas.uk', (s.rows[r + 2] if r >= 0 else '')[2:20], 'Asking karabas.uk…')
        s = t.wait_for('(karabas.uk ·')
        r = s.find('> hello server')
        check('C6 the server answer', s.rows[r + 2], '• Server says hi.')
        m = re.match(r'^  \(karabas\.uk · (\d+)\.(\d) s\)$', s.rows[r + 4])
        check('C6 the time of the server, about a second', (bool(m), m and int(m.group(1)) <= 2), (True, True))
        q = last()
        check('the request: the path and the fields', (q['path'], q['q']['v'], q['q']['l'], q['q']['m'], q['q']['q']),
              ('/api/malvina/code', '1', 'en', '1', 'hello server'))
        check('the request: a session of 8 hex digits', bool(re.match(r'^[0-9a-f]{8}$', q['q']['s'])), True)
        sid = q['q']['s']
        s = t.keys('please show\r', quiet=0.1, limit=0.3)
        s = t.wait_for('(karabas.uk ·')
        r = s.find('> please show')
        check('C6 a show: the steps', [x.rstrip() for x in s.rows[r + 2:r + 9]],
              ['• Read(/System/kernel.mvx)', '  └ Read 41 220 bytes.', '', '• Update(task.c)', '  └ +1 -1 line',
               '      41 -   if (bug) crash();', '      41 +   if (bug) crash(); /* TODO */'])
        check('C6 a show: the tool green, del red, add green, the numbers grey', (s.colour(r + 2, 0), s.colour(r + 7, 9), s.colour(r + 8, 9), s.colour(r + 7, 6)), ('2', '1', '2', '8'))
        check('C6 a show: the answer, nothing touched', (s.rows[r + 10], s.rows[r + 11][:30]),
              ('• Bug fixed by the server.', '  (no files were touched: I on'))
        check('the session kept', last()['q']['s'], sid)
        s = t.keys('esc injection\r', quiet=0.1, limit=0.3)
        s = t.wait_for('(karabas.uk ·')
        r = s.find('> esc injection')
        check('control bytes and characters not in the font: ?', s.rows[r + 2], '• A?[2JB?C ? D?]0;x?E')
        check('the screen not cleared by the reply', any(x.strip() for x in s.rows[:r - 1]), True)
        s = t.keys('something big\r', quiet=0.1, limit=0.3)
        s = t.wait_for('(karabas.uk ·')
        r = s.find('(karabas.uk ·', )
        big = [x for x in s.rows if x.startswith('  line ')]
        check('a big reply: cut (bytes and lines)', (len(big) >= 1, all(len(x) <= COLS for x in s.rows), 'line 23' in ''.join(s.rows)), (True, True, False))
        s = t.keys('garbage please\r', quiet=0.1, limit=0.3)
        s = t.wait_for('(the network is silent')
        r = s.find('> garbage please')
        check('not a reply: my answer and the note', (s.rows[r + 2][:2], after(s, 'garbage please', '(the network is silent: I answered myself)') > r), ('• ', True))
        s = t.keys('e404 now\r', quiet=0.1, limit=0.3)
        time.sleep(1.5)
        s = t.wait_for('xx', 0.5)
        check('a 404: my answer', after(s, 'e404 now', '(the network is silent: I answered myself)') > 0, True)
        s = t.keys('rate limit\r', quiet=0.1, limit=0.3)
        s = t.wait_for('(karabas.uk ·')
        r = s.find('> rate limit')
        check('MC1 limit: its text shown', s.rows[r + 2], '• Too many questions, wait a minute.')
        s = t.keys('two multi\r', quiet=0.1, limit=0.3)
        s = t.wait_for('(karabas.uk ·')
        r = s.find('> two multi')
        check('paragraphs and a note', [x.rstrip() for x in s.rows[r + 2:r + 5]], ['• First paragraph.', '  Second paragraph.', '  a grey note'])
        t0 = time.time()
        s = t.keys('slow one\r', quiet=0.1, limit=0.3)
        while time.time() - t0 < 8 and after(s, 'slow one', '(the network is silent') < 0:
            s = t.wait_for('xx', 0.2)
        check('a slow server: my answer after the time out (3 s)', (after(s, 'slow one', '(the network is silent: I answered myself)') > 0, 2.5 < time.time() - t0 < 5.5), (True, True))
        s = t.keys('again quick\r', quiet=0.1, limit=0.3)
        t1 = time.time()
        while time.time() - t1 < 2 and after(s, 'again quick', '(karabas.uk ·') < 0:
            s = t.wait_for('xx', 0.2)
        check('the dropped question ends (a second at most): the next one asked', after(s, 'again quick', '(karabas.uk ·') > 0, True)
        time.sleep(3.5)
        s = t.keys('slow too\r', quiet=0.1, limit=0.6)
        s = t.keys('\033', quiet=0.3)
        r = s.find('> slow too')
        check('Esc while asking: interrupted', s.rows[r + 2][:15], '  (interrupted.')
        s = t.keys('right after\r', quiet=0.1, limit=0.3)
        t1 = time.time()
        while time.time() - t1 < 3 and after(s, 'right after', '(karabas.uk ·') < 0 and after(s, 'right after', '(the network') < 0:
            s = t.wait_for('xx', 0.2)
        check('a question while the dropped one still runs: an answer anyway', max(after(s, 'right after', '(karabas.uk ·'), after(s, 'right after', '(the network')) > 0, True)
        time.sleep(3.5)                 # whatever ran before is over (its own time out)
        s = t.keys('slow three\r', quiet=0.1, limit=0.6)
        s = t.keys('\033', quiet=0.1)
        time.sleep(1.5)
        s = t.keys('after esc\r', quiet=0.1, limit=0.3)
        t1 = time.time()
        while time.time() - t1 < 3 and after(s, 'after esc', '(karabas.uk ·') < 0 and after(s, 'after esc', '(the network') < 0:
            s = t.wait_for('xx', 0.2)
        check('Esc: the dropped question ends at once (the next one to the server)', after(s, 'after esc', '(karabas.uk ·') > 0, True)
        s = t.keys('/offline\r', quiet=0.3)
        check('/offline: back to my own answers', (s.rows[s.find('> /offline') + 2][:20], s.rows[ROWS - 1]), ('• Offline: I make th', ' ' + HINT))
        n = len(open(log).readlines())
        s = t.keys('anything\r', quiet=0.1, limit=0.3)
        s = t.wait_for('made up in', 6)
        check('offline: no request', len(open(log).readlines()), n)
        s = t.keys('/online\r', quiet=0.3)
        check('/online: what it does', (s.rows[s.find('> /online') + 2][:40], s.rows[ROWS - 1]), ('• Online: the questions go to karabas.uk', ' ' + OHINT))
        s = t.keys('/online\r', quiet=0.3)
        check('/online twice', s.rows[max(i for i, x in enumerate(s.rows) if x == '> /online') + 2], '• Already online.')
        t.keys('\x04', quiet=0.3)
        t.end()

        qlong = 'й' * 200
        p = subprocess.run(on + [qlong], capture_output=True, timeout=10)
        q = last()
        check('operands online: the server answer', (p.returncode, p.stdout.decode().strip()), (0, 'Server says hi.'))
        check('a long question: 120 characters sent, whole UTF-8', q['q']['q'], 'й' * 120)
        p = subprocess.run([CODE, '--online', '-u', url, 'what', 'now'], capture_output=True, timeout=10)
        check('--online: the server answers', (p.returncode, p.stdout.decode().strip()), (0, 'Server says hi.'))
        p = subprocess.run(on + ['please', 'show'], capture_output=True, timeout=10)
        check('a show online: plain', p.stdout.decode().split('\n')[:3], ['* Read(/System/kernel.mvx)', '  Read 41 220 bytes.', '* Update(task.c)'])
        p = subprocess.run(on + ['привет?&s=x'], capture_output=True, timeout=10)
        q = last()
        check('the question encoded (no fields of its own)', (q['q']['q'], q['q']['s'] != 'x', '%D0%BF' in q['raw']), ('привет?&s=x', True, True))
        p = subprocess.run(on + ['ru'], capture_output=True, timeout=10, env=dict(os.environ, MCODE_LANG='ru'))
        check('the language of the system', last()['q']['l'], 'ru')
        p = subprocess.run(on[:2] + ['-u', 'http://127.0.0.1:1/x', '-s', '3', 'hi'], capture_output=True, timeout=10)
        o = p.stdout.decode()
        check('no server: the note and my answer', (o.split('\n')[0], o.split('\n')[1].strip() in HELLO), ('(the network is silent: I answered myself)', True))
    finally:
        srv.kill()
        srv.wait()


try:
    main()
except Wrong:
    pass
shutil.rmtree(TMP, ignore_errors=True)
print('o18mcode: %d ok, %d wrong' % (n_ok, bad))
sys.exit(bad)
