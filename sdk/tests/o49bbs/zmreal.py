"""О52 o49bbs: zmreal.c against sz and rz of lrzsz, other people's ZMODEM.   zmreal.py <zmreal> <work dir>"""
import os
import random
import re
import subprocess
import sys

ZM, T = sys.argv[1:3]
R = random.Random(52)
ODD = b'\x18\x18\xff\xff\r\0\r\n@\r\x11\x13\x91\x93\x10\x90**\x18B00\x7f'
bad = 0


def both(a, b, cwd):
    r1, w1 = os.pipe()
    r2, w2 = os.pipe()
    p = subprocess.Popen(a, stdin=r1, stdout=w2, stderr=subprocess.PIPE)
    q = subprocess.Popen(b, stdin=r2, stdout=w1, stderr=subprocess.DEVNULL, cwd=cwd)
    for fd in (r1, w1, r2, w2):
        os.close(fd)
    try:
        return p.communicate(timeout=40)[1].decode(), p.returncode, q.wait(10)
    except subprocess.TimeoutExpired:
        p.kill(), q.kill()
        return p.communicate()[1].decode() + ' TIMEOUT', -1, -1


def say(what, good, log):
    global bad
    print('%-60s %s' % (what, 'ok' if good else 'WRONG'))
    if not good:
        print('  ' + log.replace('\n', ' / '))
        bad += 1


names = {'empty.bin': 0, 'one.bin': 1, 'odd.bin': 5000, 'big.bin': 300000}
src, dst = os.path.join(T, 'zr_src'), os.path.join(T, 'zr_dst')
os.makedirs(src, exist_ok=True)
data = {}
for n, size in names.items():
    b = b''
    while len(b) < size:
        b += ODD + bytes(R.randrange(256) for _ in range(150)) + b'text ' * 20
    data[n] = b[:size]
    open(os.path.join(src, n), 'wb').write(data[n])


def clean():
    subprocess.run(['mkdir', '-p', dst], check=True)
    for n in os.listdir(dst):
        os.unlink(os.path.join(dst, n))


def same(ns):
    return all(os.path.exists(os.path.join(dst, n)) and open(os.path.join(dst, n), 'rb').read() == data[n] for n in ns)


for o in ([], ['-o'], ['-8'], ['--start-8k'], ['-e'], ['-L', '100'], ['-l', '4096'], ['-w', '4096']):
    clean()
    log, r, q = both([ZM, 'recv', dst], ['sz', '-b'] + o + list(names), src)
    say('sz %s: four files' % ' '.join(['-b'] + o), r == 0 and q == 0 and same(names) and 'end 1 files 4 errors 0' in log and 'left' not in log, '%s %d %d' % (log, r, q))
for o in ([], ['-e'], ['-B', '4096'], ['-w', '2048']):
    for n in names:
        clean()
        log, r, q = both([ZM, 'send', os.path.join(src, n), n], ['rz', '-b', '-y'] + o, dst)
        say('rz %s: %s' % (' '.join(['-b'] + o), n), r == 0 and q == 0 and same([n]) and re.search('end 1 files 1 errors 0', log) and 'left' not in log, '%s %d %d' % (log, r, q))
clean()
log, r, q = both([ZM, 'send', os.path.join(src, 'big.bin'), 'big.bin'], ['rz', '-b', '-y', '--errors', '70000'], dst)
say('rz --errors 70000: it asks to go back', r == 0 and q == 0 and same(['big.bin']) and 'errors 0' not in log, '%s %d %d' % (log, r, q))
clean()
open(os.path.join(dst, 'odd.bin'), 'wb').write(b'other')
log, r, q = both([ZM, 'send', os.path.join(src, 'odd.bin'), 'odd.bin'], ['rz', '-b', '-p'], dst)
say('rz -p: a file that is there: not wanted', 'end 8' in log and open(os.path.join(dst, 'odd.bin'), 'rb').read() == b'other', '%s %d %d' % (log, r, q))
sys.exit(bad != 0)
