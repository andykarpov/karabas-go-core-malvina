#!/usr/bin/env python3
"""О31, by hand before a release (needs an old release's image): the whole way of a machine with the old image. Its Catalogue
of programs is the new one (as a package would bring it, here with the test's key); it fetches the new system from a made-up
server, the image becomes one with the starter, the machine restarts, the new system comes up; then it is taken away.
    upgrade.py <old release's disk.img> <new image: AUTORUN.MVX = the system, no release number> <a new folder>
    (after "make -C sdk o24cat o31sys"; frames: <folder>/*.png)"""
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
new = was + 1000
run('python3', SDK + '/tests/o24cat/mkpk.py', W, KEY, SDK + '/apps', B + '/sdk/o4/icon_paint.mvx', B + '/sdk/o4/icon_clock.mvx')
run('cp', OLD, W + '/d.img')
run('cp', NEW, W + '/new.img')
run(SDK + '/tools/imgstart.sh', W + '/new.img', str(new), '9.9')
run('rm', '-r', W + '/www/sys')
run('cp', '-r', W + '/www/ok', W + '/www/sys')
print(run('python3', SDK + '/tools/mksystem.py', W + '/new.img', W + '/www/sys', '--key', KEY, '--news', SDK + '/os/news.txt', '--base', OLD).strip())
srv = subprocess.Popen(['python3', SDK + '/tests/o24cat/srv.py', W + '/www', W + '/port', W + '/srv.log'])
while not os.path.exists(W + '/port'):
    time.sleep(0.05)
put(W + '/d.img', 'Programs/Catalog.mvx', open(B + '/o24/cat/catalog.mvx', 'rb').read())
put(W + '/d.img', 'System/Locale/ru/catalog.cat', open(SDK + '/apps/catalog/ru.cat', 'rb').read())
put(W + '/d.img', 'System/Settings/locale.cfg', b'lang = ru\n')
put(W + '/d.img', 'System/Settings/autostart.cfg', b'run = /disk/Programs/Catalog.mvx\n')
put(W + '/d.img', 'System/Settings/catalog.cfg', f'daily = 1\nserver = http://127.0.0.1:{open(W + "/port").read().strip()}/sys\n'.encode())
run('truncate', '-s', '64M', W + '/s.img')
run('mkfs.fat', '-F', '32', '-s', '1', W + '/s.img')
F2, F3, ENTER, TAB, SPACE, CTRL, DEL = 59, 60, 40, 43, 44, 224, 76
# «Обновить всё»; «Перезапуск»; the old Power.mvx asks: «Перезагрузить»; «Установлено», «Убрать обновление»; «Перезапуск» again
keys = [(1500, F2), (1700, ENTER), (14100, ENTER), (14900, TAB), (14960, TAB), (14990, TAB), (15020, SPACE), (17500, F3), (18000, CTRL), (18003, DEL), (18600, ENTER)]
open(W + '/s.txt', 'w').write(''.join(f'{f} key down {k}\n{f + (12 if k == CTRL else 3)} key up {k}\n' for f, k in keys))
shots = {1650: '1_updates', 3000: '2_fetch', 14000: '3_ready', 14800: '4_old_power', 17900: '5_installed', 18500: '6_taken', 20900: '7_back'}
a = [SDK + '/../src/emu/build/malvina-emu', '--rom', B + '/sdk/loader.rom', '--disk', 'd.img', '--sd2', 's.img', '--frames', '21000', '--quiet', '--debug-fifo', '8',
     '--no-eot', '--script', 's.txt', '--rtc', '2026-12-21 12:00:00', '--esp-net', 'simnet', '--esp-log', 'esp.log']
for f, n in shots.items():
    a += ['--shot', f'{f}:{n}.png']
try:
    r = subprocess.run(a, cwd=W, capture_output=True, text=True, timeout=600)
finally:
    srv.kill()
out = r.stdout + r.stderr
open(W + '/out.txt', 'w').write(out)
root = subprocess.run(['mdir', '-b', '-i', W + '/d.img', '::'], env=ENV, capture_output=True, text=True).stdout
card = subprocess.run(['mdir', '-b', '-i', W + '/s.img', '::malvina/System'], env=ENV, capture_output=True, text=True).stdout
want = {
    'the old image starts, the new system, the image\'s again': [x[6:].strip() for x in out.splitlines() if x.startswith('start: system')] == ['system 1', 'system 0'],
    'three desktops': out.count('desktop 0') == 3,
    'the starter in the image, its system beside': all(x in root for x in ('AUTORUN.MVX', 'Malvina.mvx')) and 'AUTORUN.NEW' not in root,
    'the image\'s version': run('mtype', '-i', W + '/d.img', '::System/version.txt').startswith(f'ver {was}\n'),
    'taken away': 'state.bin' not in card,
    'both volumes sound': not any(subprocess.run(['fsck.fat', '-n', W + '/' + k], capture_output=True).returncode for k in ('d.img', 's.img')),
    'no crash': not any(k in out for k in ('PANIC', 'CRASH'))}
for k, v in want.items():
    print('ok    ' if v else 'WRONG ', k)
sys.exit(not all(want.values()))
