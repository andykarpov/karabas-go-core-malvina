#!/usr/bin/env python3
"""О31 o31sys: syscheck.py <demo image> <system.mvx> <start.mvx> <probe.mvx> <power.mvx> <emulator> <loader.rom> <Boot.mvp> <work dir>:
the whole way: the ROM, the starter, the real system from the card and from the image: the mark of a system that came up, its files over
the image's, the window after one that did not, its three buttons."""
import concurrent.futures as cf
import os
import re
import struct
import subprocess
import sys

IMG, SYS, START, PROBE, POWER, EMU, ROM, MVP, T = sys.argv[1:10]
CAT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../apps/power/ru.cat')
ENV = dict(os.environ, MTOOLS_SKIP_CHECK='1')
GOOD, NEW, TRY, BAD = range(4)
V = 26122108
S = 'malvina/System/'


def run(*a, data=None, ok=False):
    r = subprocess.run(a, input=data, env=ENV, capture_output=True)
    if r.returncode and not ok:
        sys.exit(f'syscheck: {" ".join(a[:6])}: {r.stderr.decode()}')
    return r.stdout


def state(slot, phase, prev=0, told=0):
    b = struct.pack('>IBBBB', 0x4D565359, slot, phase, prev, told) + bytes(500)
    s = 0x31
    for x in struct.unpack('>127I', b):
        s = ((s << 1 | s >> 31) + x) & 0xFFFFFFFF
    return b + struct.pack('>I', s)


def put(img, files):
    for p, d in files.items():
        parts = p.split('/')[:-1]
        for k in range(1, len(parts) + 1):
            run('mmd', '-D', 's', '-i', img, '::' + '/'.join(parts[:k]), ok=True)
        run('mcopy', '-D', 'o', '-i', img, '-', '::' + p, data=d)


HANG = open(PROBE, 'rb').read()
ver = lambda v, show: f'ver {v}\nshow {show}\nbase {V}\n'.encode()
KERNEL = open(SYS, 'rb').read()
POWER_D, MVP_D = open(POWER, 'rb').read(), open(MVP, 'rb').read()
ENTER, TAB, SPACE = 40, 43, 44


def machine(name, lang, card):
    d = os.path.join(T, name)
    os.makedirs(d)
    subprocess.run(['cp', '--sparse=always', IMG, d + '/d.img'], check=True)
    put(d + '/d.img', {'AUTORUN.MVX': open(START, 'rb').read(), 'Malvina.mvx': KERNEL, 'System/version.txt': f'ver {V}\nshow 0.10.1\n'.encode(),
                       'System/Power.mvx': POWER_D, 'System/Locale/ru/power.cat': open(CAT, 'rb').read(), 'System/Settings/locale.cfg': f'lang = {lang}\n'.encode()})
    with open(d + '/s.img', 'wb') as f:
        f.truncate(64 << 20)
    run('mkfs.fat', '-F', '32', '-s', '1', d + '/s.img')
    put(d + '/s.img', card)
    return d


def go(d, frames, keys=(), shots=(), n=[0]):
    """one run of the emulator; -> its console"""
    open(d + '/s.txt', 'w').write(''.join(f'{f} key down {k}\n{f + 3} key up {k}\n' for f, k in sorted(keys)))
    a = [EMU, '--rom', ROM, '--disk', 'd.img', '--sd2', 's.img', '--frames', str(frames), '--quiet', '--debug-fifo', '8', '--no-eot', '--script', 's.txt',
         '--rtc', '2026-12-21 12:00:00']
    for f, p in shots:
        a += ['--shot', f'{f}:{p}.png']
    r = subprocess.run(a, cwd=d, capture_output=True, text=True, timeout=300)
    out = r.stdout + r.stderr
    open(d + '/out.txt', 'a').write(out + '\n====\n')
    if re.search('PANIC|CRASH|exception', out):
        out += '\nstart: BROKEN'
    return out


def look(d):
    """the state on the card (None: none), the folders of its systems"""
    s = run('mtype', '-i', d + '/s.img', '::' + S + 'state.bin', ok=True)
    ls = run('mdir', '-b', '-i', d + '/s.img', '::malvina/System', ok=True).decode()
    if subprocess.run(['fsck.fat', '-n', d + '/s.img'], capture_output=True).returncode:
        return 'the card is not sound', ls
    return s or None, ''.join(k for k in 'AB' if f'/{k}/' in ls)


bad, checks = [], 0


def want(name, what, got, exp):
    global checks
    checks += 1
    if got != exp:
        show = lambda x: x[4:8].hex() if isinstance(x, bytes) else x
        bad.append(f'{name}: {what}: {show(got) if not isinstance(got, tuple) else tuple(map(show, got))}, not {show(exp) if not isinstance(exp, tuple) else tuple(map(show, exp))}')


started = lambda out: re.findall(r'^start: system (\d)', out, re.M)
SECOND = {S + 'A/kernel.mvx': KERNEL, S + 'A/version.txt': ver(26122500, '0.11')}
HANGS = {S + 'A/kernel.mvx': HANG, S + 'A/version.txt': ver(26122500, '0.11')}


def comes_up():         # installed, comes up: marked; its own files over the image's; then no writes for the mark; the image's unharmed
    d = machine('up', 'ru', {**SECOND, S + 'state.bin': state(1, NEW), S + 'A/System/Wallpaper.mvp': MVP_D})
    o = go(d, 600, shots=[(590, 'up')])
    want('up', 'started', started(o), ['1'])
    want('up', 'the kernel says', 'the system A of SD2' in o, True)
    want('up', 'the card', look(d), (state(1, GOOD), 'A'))
    o = go(d, 600)
    want('up', 'again', (started(o), look(d)), (['1'], (state(1, GOOD), 'A')))
    o = go(d, 600, keys=[(20, 65)], shots=[(590, 'safe')])
    want('up', 'F8', (started(o), look(d)), (['0'], (state(1, GOOD), 'A')))
    return d


def falls(name, lang, keys, after, again=None, card=None):
    d = machine(name, lang, card or {**HANGS, S + 'state.bin': state(1, NEW)})
    st = state(1, TRY) if not card else None
    if not card:
        o = go(d, 400)
        want(name, 'the first start', (started(o), look(d)[0]), (['1'], st))
    o = go(d, 1100, keys=keys, shots=[(690, name)])
    want(name, 'the one before', (started(o)[0], 'did not start' in o), ('0' if not card else '1', True))
    want(name, 'after the button', look(d), after)
    if again:
        want(name, 'restarted', started(o), again)
    else:
        o = go(d, 700, shots=[(690, name + '2')])
        want(name, 'not told twice', 'did not start' in o, False)
    return d


JOBS = [comes_up,
        lambda: falls('on', 'ru', [(720, ENTER)], (state(1, BAD, 0, 1), 'A')),
        lambda: falls('take', 'en', [(720, TAB), (730, TAB), (740, TAB), (750, SPACE)], (None, '')),
        lambda: falls('again', 'ru', [(720, TAB), (730, TAB), (740, SPACE)], (state(1, TRY), 'A'), ['0', '1']),
        lambda: falls('prev', 'ru', [(720, TAB), (730, TAB), (740, TAB), (750, SPACE)], (state(1, GOOD), 'A'),
                      card={**SECOND, S + 'B/kernel.mvx': HANG, S + 'B/version.txt': ver(26123001, '0.12'), S + 'state.bin': state(2, TRY, 1)})]
if __name__ == '__main__':
    pick = os.environ.get('SYS_ONLY')
    with cf.ThreadPoolExecutor(3) as ex:
        for f in [ex.submit(j) for k, j in enumerate(JOBS) if not pick or str(k) in pick]:
            f.result()
    for b in bad:
        print('o31sys: ' + b)
    print(f'o31sys: {checks} checks, {len(bad)} wrong')
    sys.exit(1 if bad else 0)
