#!/usr/bin/env python3
"""О31, by hand before a release (needs an old release's image): the whole way of a machine with the old image. The Catalogue
fetches the new system from a made-up server, the image becomes one with the starter, the machine restarts, the new system
comes up; a second one goes over it; both are taken away; the new image itself starts.
    upgrade.py <old release's disk.img> <new image: AUTORUN.MVX = the system, no release number> <a new folder> [<the old
               release's Catalog.mvx, built with the test's key>]: with it that one brings the new Catalogue first, as a package
    (after "make -C sdk o24cat o31sys"; frames: <folder>/*.png)"""
import atexit
import os
import subprocess
import sys
import time

OLD, NEW, W = map(os.path.abspath, sys.argv[1:4])
SDK = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../..'))
B = os.path.join(SDK, '../build')
KEY = B + '/o24/key.pem'
ENV = dict(os.environ, MTOOLS_SKIP_CHECK='1')
sys.path.insert(0, SDK + '/tools')
import mksystem      # noqa: E402


def run(*a, data=None):
    r = subprocess.run(a, input=data, env=ENV, capture_output=True)
    if r.returncode:
        sys.exit(f'upgrade: {" ".join(a[:5])}: {r.stderr.decode()[-600:]}')
    return r.stdout.decode(errors='replace')


def put(img, place, data):
    run('mcopy', '-o', '-i', img, '-', '::' + place, data=data)


os.makedirs(W)
was = mksystem.system(OLD)[0]
run('python3', SDK + '/tests/o24cat/mkpk.py', W, KEY, SDK + '/apps', B + '/sdk/o4/icon_paint.mvx', B + '/sdk/o4/icon_clock.mvx')
run('cp', OLD, W + '/d.img')
run('rm', '-r', W + '/www/sys')
run('cp', '-r', W + '/www/ok', W + '/www/sys')


def describe(k):
    """the k-th new system: its image, its description at the server"""
    run('cp', NEW, W + '/new.img')
    run(SDK + '/tools/imgstart.sh', W + '/new.img', str(was + 1000 * k), f'9.{k}')
    print(run('python3', SDK + '/tools/mksystem.py', W + '/new.img', W + '/www/sys', '--key', KEY, '--news', SDK + '/os/news.txt', '--base', OLD).strip())


describe(1)
if len(sys.argv) > 4:                     # the packages: only the new Catalogue, over the old one's version
    d = W + '/pkc/catalog'
    os.makedirs(d)
    run('cp', B + '/o24/cat/catalog.mvx', d + '/c.mvx')
    run('cp', SDK + '/apps/catalog/ru.cat', SDK + '/apps/catalog/icon.png', d)
    t = open(SDK + '/packages/catalog/package.txt', encoding='utf-8').read()
    for a, b in (('build/sdk/o4/catalog.mvx', 'c.mvx'), ('sdk/apps/catalog/', '')):
        t = t.replace(a, b)
    open(d + '/package.txt', 'w', encoding='utf-8').write(t)
    run('python3', SDK + '/tools/mkcatalog.py', W + '/pkc', W + '/www/sys', '--key', KEY, '--serial', '200')
srv = subprocess.Popen(['python3', SDK + '/tests/o24cat/srv.py', W + '/www', W + '/port', W + '/srv.log'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
atexit.register(srv.kill)
while not os.path.exists(W + '/port'):
    time.sleep(0.05)
if len(sys.argv) > 4:
    put(W + '/d.img', 'Programs/Catalog.mvx', open(sys.argv[4], 'rb').read())
else:
    put(W + '/d.img', 'Programs/Catalog.mvx', open(B + '/o24/cat/catalog.mvx', 'rb').read())
    put(W + '/d.img', 'System/Locale/ru/catalog.cat', open(SDK + '/apps/catalog/ru.cat', 'rb').read())
put(W + '/d.img', 'System/Settings/locale.cfg', b'lang = ru\n')
put(W + '/d.img', 'System/Settings/autostart.cfg', b'run = /disk/Programs/Catalog.mvx\n')
put(W + '/d.img', 'System/Settings/catalog.cfg', f'daily = 1\nserver = http://127.0.0.1:{open(W + "/port").read().strip()}/sys\n'.encode())
run('truncate', '-s', '64M', W + '/s.img')
run('mkfs.fat', '-F', '32', '-s', '1', W + '/s.img')


F2, F3, ENTER, TAB, SPACE, CTRL, DEL = 59, 60, 40, 43, 44, 224, 76
bad = []


def go(name, day, frames, keys, shots):
    """one switching on of the machine; -> its console"""
    keys = sorted(keys)
    open(W + '/s.txt', 'w').write(''.join(f'{f} key down {k}\n{f + (12 if k == CTRL else 3)} key up {k}\n' for f, k in keys))
    a = [SDK + '/../src/emu/build/malvina-emu', '--rom', B + '/sdk/loader.rom', '--disk', 'd.img', '--sd2', 's.img', '--frames', str(frames), '--quiet', '--debug-fifo', '8',
         '--no-eot', '--script', 's.txt', '--rtc', f'2026-12-{day} 12:00:00', '--esp-net', 'simnet', '--esp-log', 'esp.log']
    for f, n in shots.items():
        a += ['--shot', f'{f}:{name}{n}.png']
    r = subprocess.run(a, cwd=W, capture_output=True, text=True, timeout=600)
    out = r.stdout + r.stderr
    open(f'{W}/{name}.txt', 'w').write(out)
    want(name + ': no crash', not any(k in out for k in ('PANIC', 'CRASH')))
    want(name + ': both volumes sound', not any(subprocess.run(['fsck.fat', '-n', W + '/' + k], capture_output=True).returncode for k in ('d.img', 's.img')))
    return out


def want(what, ok):
    print('ok    ' if ok else 'WRONG ', what)
    if not ok:
        bad.append(what)


def systems(out):
    return [x[14:].strip() for x in out.splitlines() if x.startswith('start: system')]


def has(img, d):
    return subprocess.run(['mdir', '-b', '-i', W + img, '::' + d], env=ENV, capture_output=True, text=True).stdout


def text(img, p):
    return subprocess.run(['mtype', '-i', W + img, '::' + p], env=ENV, capture_output=True, text=True).stdout


try:
    if len(sys.argv) > 4:                # its own Catalogue first: the packages, itself among them (a program that runs is in the memory: replaced at once)
        out = go('0', 20, 9000, [(1500, F2), (1700, ENTER)], {1650: '_updates', 8900: '_all'})
        want('the old Catalogue fetched the new one', 'catalog.pkg' in has('/s.img', 'malvina/Packages'))
    # «Обновить всё», «Перезапуск»; the old Power.mvx asks: «Перезагрузить»
    out = go('1', 21, 17000, [(1500, F2), (1700, ENTER), (14100, ENTER), (14900, TAB), (14960, TAB), (14990, TAB), (15020, SPACE)],
             {1650: '_updates', 3000: '_fetch', 14000: '_ready', 14800: '_old_power', 16900: '_new'})
    # an old image with the starter (0.11 on) says "system 0" first, an older one nothing
    want('the old image, then the new system', systems(out) in (['1'], ['0', '1']) and out.count('desktop 0') == 2)
    root = has('/d.img', '')
    want('the starter in the image, its system beside', 'AUTORUN.MVX' in root and 'Malvina.mvx' in root and 'AUTORUN.NEW' not in root)
    want('the image\'s version', text('/d.img', 'System/version.txt').startswith(f'ver {was}\n'))
    # a second one over it: to the other place, what is the same copied; taken away then: the first one works again
    describe(2)
    open(W + '/srv.log', 'w').close()
    out = go('2', 23, 17000, [(1500, F2), (1700, ENTER), (12000, ENTER), (15000, F3)], {1650: '_updates', 11900: '_ready', 16900: '_installed'})
    want('the first one, then the second', systems(out) == ['1', '2'] and out.count('desktop 0') == 2)
    want('only the kernel fetched, the rest copied', open(W + '/srv.log').read().count('/sys/files/') == 1)
    for k in 'ds':                       # both taken away in one go: the restart is offered after each; then as before that
        run('cp', f'{W}/{k}.img', f'{W}/{k}2.img')
    out = go('2b', 23, 9000, [(1500, F3), (2000, CTRL), (2003, DEL), (2700, 41), (3000, CTRL), (3003, DEL), (3700, ENTER)], {2600: '_one', 3600: '_two', 8900: '_image'})
    want('both taken away at once: the image\'s', systems(out) == ['2', '0'])
    for k in 'ds':
        os.replace(f'{W}/{k}2.img', f'{W}/{k}.img')
    out = go('3', 23, 7000, [(1500, F3), (2000, CTRL), (2003, DEL), (2700, ENTER)], {2600: '_taken', 6900: '_back'})
    want('the second, taken away: the first', systems(out) == ['2', '1'])
    out = go('4', 23, 7000, [(1500, F3), (2000, CTRL), (2003, DEL), (2700, ENTER)], {2600: '_taken', 6900: '_back'})
    want('the first, taken away: the image\'s', systems(out) == ['1', '0'])
    want('nothing left on the card', not any(k in has('/s.img', 'malvina/System') for k in ('state.bin', '/A/', '/B/')))
    # the new image itself, as mkrelease.sh makes it
    os.replace(W + '/new.img', W + '/d.img')
    out = go('5', 23, 2000, [], {1900: '_image'})
    want('the new image starts', systems(out) == ['0'] and out.count('desktop 0') == 1)
finally:
    print('frames:', W)
sys.exit(bool(bad))
