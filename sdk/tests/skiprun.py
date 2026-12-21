#!/usr/bin/env python3
"""О9.8: run one test of make check, or skip it when its inputs did not change since its last green run.
   skiprun.py <stamp dir> <test> <command...>
The inputs: every file of the repository (sources, build products, references, the emulator) the test's run read
and did not write, seen by inotify (not strace: LeakSanitizer can not run traced; at -j3 the tests running beside
it count too - more runs, never a wrong skip; a lost event - no stamp); a directory of the sources it listed - its
names. Their contents (sha1) and the mode (MUTANTS, MUT_CHANGED's list, MALVINA_EMU_STOP_WRONG, *UPDATE*,
*NO_MUTANTS*, *_TIMEOUT) are the stamp, written after a green run only. The test's make prerequisites are built
before (check-tests: checkdeps.mk), so a changed source shows as a changed product. CHECK_FORCE=1: run every test
(the stamps written anew)."""
import ctypes
import hashlib
import json
import os
import re
import subprocess
import sys
import select
import struct
import time

stamps, test, cmd = sys.argv[1], sys.argv[2], sys.argv[3:]
ROOT = os.path.realpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
BUILD = os.path.join(ROOT, 'build') + '/'


def mode():
    m = {k: os.environ.get(k, '') for k in ('MUTANTS', 'MALVINA_EMU_STOP_WRONG')}
    m.update({k: v for k, v in os.environ.items() if 'UPDATE' in k or 'NO_MUTANTS' in k or k.endswith('_TIMEOUT')})
    ch = os.environ.get('MUT_CHANGED', '')
    m['MUT_CHANGED'] = hashlib.sha1(open(ch, 'rb').read()).hexdigest() if ch and os.path.isfile(ch) else ch
    return m


def digest(p, kind):
    try:
        if kind == 'dir':
            return hashlib.sha1('\n'.join(sorted(os.listdir(p))).encode()).hexdigest()
        h = hashlib.sha1()
        with open(p, 'rb') as f:
            for b in iter(lambda: f.read(1 << 20), b''):
                h.update(b)
        return h.hexdigest()
    except OSError:
        return '-'


# a stamp per mode: make check and make mutants keep their own
stamp = os.path.join(stamps, '%s-%s.json' % (test, hashlib.sha1(json.dumps(mode(), sort_keys=True).encode()).hexdigest()[:10]))
if not os.environ.get('CHECK_FORCE'):
    try:
        st = json.load(open(stamp))
    except (OSError, ValueError):
        st = None
    if st and st['mode'] == mode() and all(digest(p, k) == d for p, (k, d) in st['files'].items()):
        print('%s: inputs unchanged since its last green run: skipped (CHECK_FORCE=1 runs it)' % test)
        sys.exit(0)
if os.path.exists(stamp):
    os.remove(stamp)

IN_ACCESS, IN_MODIFY, IN_CLOSE_WRITE, IN_OPEN, IN_MOVED_TO, IN_CREATE = 0x1, 0x2, 0x8, 0x20, 0x80, 0x100
IN_Q_OVERFLOW, IN_ISDIR, IN_NONBLOCK = 0x4000, 0x40000000, 0o4000
libc = ctypes.CDLL(None, use_errno=True)
ino = libc.inotify_init1(IN_NONBLOCK)
if ino < 0:
    sys.exit('skiprun: no inotify')
wd = {}


def watch(d):
    for top, dirs, _ in os.walk(d):
        dirs[:] = [x for x in dirs if x != '.git']
        w = libc.inotify_add_watch(ino, top.encode(), IN_OPEN | IN_MODIFY | IN_CLOSE_WRITE | IN_MOVED_TO | IN_CREATE)
        if w >= 0:
            wd[w] = top


watch(ROOT)
read, written, lost = {}, set(), False


def drain():
    global lost
    while True:
        try:
            buf = os.read(ino, 1 << 16)
        except BlockingIOError:
            return
        o = 0
        while o < len(buf):
            w, mask, _, ln = struct.unpack_from('iIII', buf, o)
            name = buf[o + 16:o + 16 + ln].rstrip(b'\0').decode('utf-8', 'surrogateescape')
            o += 16 + ln
            if mask & IN_Q_OVERFLOW:
                lost = True
                continue
            d = wd.get(w)
            if d is None:
                continue
            p = os.path.join(d, name) if name else d
            if mask & (IN_MODIFY | IN_CLOSE_WRITE | IN_MOVED_TO | IN_CREATE):
                written.add(p)
                if mask & IN_CREATE and mask & IN_ISDIR:
                    watch(p)
            elif mask & IN_OPEN:
                if mask & IN_ISDIR:
                    if not p.startswith(BUILD):     # the build's directories gain other tests' files
                        read.setdefault(p, 'dir')
                else:
                    read.setdefault(p, 'file')


began = time.time()
child = subprocess.Popen(cmd, close_fds=False)   # make's jobserver to the test's inner makes
while child.poll() is None:
    select.select([ino], [], [], 0.2)
    drain()
drain()
print('time %4d s  %s' % (time.time() - began, test), flush=True)      # grep ^time build/check.log | sort -rn -k2
if child.returncode:
    sys.exit(child.returncode)
if lost:
    print('%s: inotify queue overflowed: no stamp, runs again next time' % test)
    sys.exit(0)
src_written = sorted(p for p in written if not p.startswith(BUILD) and '/__pycache__/' not in p)
if src_written:                         # a source edited during the run: what the test saw is not known
    print('%s: %s written during the run: no stamp, runs again next time' % (test, src_written[0]))
    sys.exit(0)
files = {p: (k, digest(p, k)) for p, k in read.items() if p not in written and os.path.exists(p)}
os.makedirs(stamps, exist_ok=True)
with open(stamp + '.tmp', 'w') as f:
    json.dump({'mode': mode(), 'files': files}, f, indent=0, sort_keys=True)
os.replace(stamp + '.tmp', stamp)
