"""О63 o49bbs: xfreal.c against sx and rx of lrzsz, other people's XMODEM.   xfreal.py <xfreal> <work dir> [<punter peer>]
   By hand, with a peer built from CCGMS's test/punter.c (BSD, github.com/mist64/ccgmsterm; not kept here), Punter too:
   "<peer> recv <file>" and "<peer> send <file>" over stdin / stdout."""
import os
import random
import subprocess
import sys

XF, T = sys.argv[1:3]
PEER = sys.argv[3] if len(sys.argv) > 3 else None
R = random.Random(63)
bad = 0


def both(a, b):
    r1, w1 = os.pipe()
    r2, w2 = os.pipe()
    p = subprocess.Popen(a, stdin=r1, stdout=w2, stderr=subprocess.PIPE)
    q = subprocess.Popen(b, stdin=r2, stdout=w1, stderr=subprocess.DEVNULL)
    for fd in (r1, w1, r2, w2):
        os.close(fd)
    try:
        return p.communicate(timeout=60)[1].decode(), p.returncode, q.wait(15)
    except subprocess.TimeoutExpired:
        p.kill(), q.kill()
        return p.communicate()[1].decode() + ' TIMEOUT', -1, -1


def say(what, good, log):
    global bad
    print('%-60s %s' % (what, 'ok' if good else 'WRONG'))
    if not good:
        print('  %s' % (log,))
        bad += 1


def got():
    with open(dst, 'rb') as f:
        return f.read()


src, dst = os.path.join(T, 'xr_src'), os.path.join(T, 'xr_dst')
for size in (1, 128, 1000, 40000):
    data = bytes(R.randrange(256) for _ in range(size - 1)) + b'x'
    with open(src, 'wb') as f:
        f.write(data)
    pad = data + b'\x1a' * (-size % 128)
    for o in ([], ['-k']):
        r = both([XF, 'recv', 'x', dst], ['sx', '-b'] + o + [src])
        say('sx %s: %d bytes' % (' '.join(o), size), r[1:] == (0, 0) and got()[:size] == data and not got()[size:].strip(b'\x1a'), r)
    for o in ([], ['-c']):
        r = both([XF, 'send', 'x', src], ['rx', '-b'] + o + [dst])
        say('rx %s: %d bytes' % (' '.join(o), size), r[1:] == (0, 0) and got() == pad, r)
    if PEER:
        r = both([XF, 'recv', 'p', dst], [PEER, 'send', src])
        say('Punter, received: %d bytes' % size, r[1] == 0 and got() == data, r)
        r = both([XF, 'send', 'p', src], [PEER, 'recv', dst])
        say('Punter, sent: %d bytes' % size, r[1] == 0 and got() == (data if size > 1 else b''), r)       # that peer drops a block's only byte itself
sys.exit(bad != 0)
