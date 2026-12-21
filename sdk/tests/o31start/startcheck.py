#!/usr/bin/env python3
"""О31 o31start: startcheck.py <build dir> <start.mvx> <emulator> <loader.rom> <boot.mvp> <work dir>: the ROM, the starter and three
"kernels" (probe.c) on the emulator with an image and a card: which one starts, what it is told, the mark on the card."""
import concurrent.futures as cf
import os
import re
import struct
import subprocess
import sys

O, START, EMU, ROM, PIC, T = sys.argv[1:7]
ENV = dict(os.environ, MTOOLS_SKIP_CHECK='1')
IMAGE, A, B = 0, 1, 2
GOOD, NEW, TRY, BAD = range(4)
IMGVER = 26122108


def run(*a, data=None):
    r = subprocess.run(a, input=data, env=ENV, capture_output=True)
    if r.returncode:
        sys.exit(f'startcheck: {" ".join(a[:6])}: {r.stderr.decode()}')
    return r.stdout


def kernel(name):
    d = bytearray(open(O + '/probe.mvx', 'rb').read())
    i = d.index(b'NAME____')
    d[i:i + 8] = name.ljust(8, b'\0')
    p = d.index(struct.pack('>II', 0x50415454, 1))
    s, k, v = 0, 12345 + name[0], []
    for _ in range(262143):
        k = (k * 1103515245 + 12345) & 0xFFFFFFFF
        v.append(k)
        s = ((s << 1 | s >> 31) + k) & 0xFFFFFFFF
    d[p:p + 4 * 262144] = struct.pack('>262144I', *v, s)
    return bytes(d)


def state(slot, phase, prev=IMAGE):
    b = struct.pack('>IBBBB', 0x4D565359, slot, phase, prev, 0) + bytes(500)
    s = 0x31
    for x in struct.unpack('>127I', b):
        s = ((s << 1 | s >> 31) + x) & 0xFFFFFFFF
    return b + struct.pack('>I', s)


def disk(path, fat, mb, files):
    with open(path, 'wb') as f:
        f.truncate(mb << 20)
    run('mkfs.fat', '-F', fat, *(['-s', '1'] if fat == '32' else []), path)
    dirs = set()
    for p, d in files.items():
        parts = p.split('/')[:-1]
        for k in range(1, len(parts) + 1):
            q = '/'.join(parts[:k])
            if q not in dirs:
                dirs.add(q)
                run('mmd', '-i', path, '::' + q)
        run('mcopy', '-i', path, '-', '::' + p, data=d)


KIMG, KA, KB = kernel(b'image'), kernel(b'A'), kernel(b'B')
ver = lambda v, show, base=IMGVER: f'ver {v}\nshow {show}\nbase {base}\n'.encode()
S = 'malvina/System/'
CARD = {S + 'A/kernel.mvx': KA, S + 'A/version.txt': ver(26122500, '0.11'), S + 'B/kernel.mvx': KB, S + 'B/version.txt': ver(26123001, '0.12')}
IMG = {'AUTORUN.MVX': open(START, 'rb').read(), 'Malvina.mvx': KIMG, 'System/version.txt': f'ver {IMGVER}\nshow 0.10.1\n'.encode(),
       'System/Boot.mvp': open(PIC, 'rb').read(), 'System/Settings/locale.cfg': b'lang = ru\n'}
F8 = lambda f: f'{f} key down 65\n{f + 3} key up 65\n'


def case(name, st, want, after=None, safe=0, card=None, img=None, script='', opts=(), said='', fat='32', shot=0, writes=None, sd2=True, menu=False):
    """want: the system started; after: the state then (None: as it was); said: the version it says did not start"""
    d = os.path.join(T, name)
    os.makedirs(d)
    c, i = dict(CARD, **(card or {})), dict(IMG, **(img or {}))
    if st is not None:
        c[S + 'state.bin'] = st
    c, i = ({k: v for k, v in x.items() if v is not None} for x in (c, i))
    disk(d + '/d.img', '16', 24, i)
    if sd2:
        disk(d + '/s.img', fat, 40, c)
    open(d + '/s.txt', 'w').write(script)
    a = [EMU, '--rom', ROM, '--disk', 'd.img', '--sd2', 's.img' if sd2 else 'none', '--frames', '1500', '--quiet', '--script', 's.txt', '--blk-cut', '-1', *opts]
    if shot:
        a += ['--shot', f'{shot}:shot.png']
    r = subprocess.run(a, cwd=d, capture_output=True, text=True, timeout=200)
    out = r.stdout + r.stderr
    open(d + '/out.txt', 'w').write(out)
    bad = []
    m = re.findall(r'PROBE (\S+) sys (\w+) safe (\d) pic (\d) (\w+)', out)
    if menu:
        if m or 'loader: programs' not in out:
            bad.append('not the menu of the ROM')
    elif m != [(['image', 'A', 'B'][want], f'{0x53595300 + want:08X}', str(safe), '1', 'whole')]:
        bad.append(f'started: {m}')
    if re.findall(r'start: (\S+) did not start', out) != ([said] if said else []):
        bad.append(f'said: {re.findall("start: .*did not.*", out)}')
    if writes is not None and f'BLK WRITES {writes}' not in out:
        bad.append(f'writes: {re.findall("BLK WRITES.*", out)}')
    if sd2 and st is not None:
        now = run('mtype', '-i', d + '/s.img', '::' + S + 'state.bin')
        if now != (after or st):
            bad.append(f'the state: {now[:8].hex()}, not {(after or st)[:8].hex()}')
    if sd2 and subprocess.run(['fsck.fat', '-n', d + '/s.img'], capture_output=True).returncode:
        bad.append('the card is not sound')
    return name, bad, out


st = state
CASES = [
    dict(name='none', st=None, want=IMAGE, sd2=False),
    dict(name='empty', st=None, want=IMAGE, card={k: None for k in CARD}),
    dict(name='good', st=st(A, GOOD), want=A, writes=0),
    dict(name='goodb', st=st(B, GOOD, A), want=B, writes=0),
    dict(name='new', st=st(A, NEW), want=A, after=st(A, TRY), writes=1),
    dict(name='latched', st=st(A, NEW), want=A, after=st(A, TRY), opts=('--blk-latched',)),
    dict(name='fat16', st=st(A, NEW), want=A, after=st(A, TRY), fat='16'),
    dict(name='fell', st=st(A, TRY), want=IMAGE, after=st(A, BAD), said='0.11', shot=170),
    dict(name='fell2', st=st(B, TRY, A), want=A, after=st(B, BAD, A), said='0.12'),
    dict(name='fellen', st=st(A, TRY), want=IMAGE, after=st(A, BAD), said='0.11', shot=170, img={'System/Settings/locale.cfg': b'lang = en\n'}),
    dict(name='langcard', st=st(A, TRY), want=IMAGE, after=st(A, BAD), said='0.11', shot=170, img={'System/Settings/locale.cfg': b'lang = en\n'},
         card={'malvina/Settings/locale.cfg': b'lang = ru\n'}),
    dict(name='bad', st=st(A, BAD), want=IMAGE, writes=0),
    dict(name='bad2', st=st(B, BAD, A), want=A, writes=0),
    dict(name='safenew', st=st(A, NEW), want=IMAGE, safe=1, script=F8(20), writes=0),
    dict(name='safeload', st=st(A, NEW), want=IMAGE, safe=1, script=F8(110), writes=0),
    dict(name='safetry', st=st(A, TRY), want=IMAGE, safe=1, script=F8(20), writes=0),
    dict(name='newer', st=st(A, GOOD), want=IMAGE, card={S + 'A/version.txt': ver(26122500, '0.11', 26122500)}, img={'System/version.txt': b'ver 26122500\nshow 0.11\n'}),
    dict(name='base', st=st(A, GOOD), want=IMAGE, img={'System/version.txt': b'ver 26122200\nshow 0.10.2\n'}),
    dict(name='nokernel', st=st(B, NEW, A), want=A, card={S + 'B/kernel.mvx': None}),
    dict(name='cut', st=st(A, GOOD), want=IMAGE, card={S + 'A/kernel.mvx': KA[:-1000]}),
    dict(name='text', st=st(A, GOOD), want=IMAGE, card={S + 'A/kernel.mvx': b'a text, no program\n' * 99}),
    dict(name='high', st=st(A, GOOD), want=IMAGE, card={S + 'A/kernel.mvx': KA[:12] + struct.pack('>I', 0x3A0000) + KA[16:] + bytes(0x3A0000)}),
    dict(name='sum', st=st(A, GOOD)[:-1] + b'!', want=IMAGE),
    dict(name='short', st=st(A, GOOD)[:-4], want=IMAGE),
    dict(name='noimage', st=st(A, GOOD), want=IMAGE, card={S + 'A/kernel.mvx': None}, img={'Malvina.mvx': None}, menu=True, opts=('--no-eot',))]


def main():
    fails = 0
    with cf.ThreadPoolExecutor(int(os.environ.get('START_J', '3'))) as ex:
        for name, bad, out in ex.map(lambda c: case(**c), CASES):
            if bad:
                fails += 1
                print(f'o31start: {name}: ' + '; '.join(bad))
    print(f'o31start: {len(CASES)} starts, {fails} wrong')
    sys.exit(1 if fails else 0)


main()
