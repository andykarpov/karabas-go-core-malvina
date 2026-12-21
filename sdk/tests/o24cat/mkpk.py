#!/usr/bin/env python3
"""О24 o24cat: mkpk.py <folder> <key.pem> <apps> <small .mvx> <small2 .mvx>: the packages and the made-up servers' folders
(ok, old), the image's packages.txt."""
import os
import shutil
import subprocess
import sys

T, KEY, APPS, M1, M2 = sys.argv[1:6]
TOOL = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../tools/mkcatalog.py')
GAME = bytes((k * 7 + (k >> 8)) & 255 for k in range(90000))
PK = {
    'workshop': ('11', '1.1', '0.6', 'game', "Malvina's Workshop", 'Мастерская Мальвины', 'A puzzle of chain reactions', 'Игра: цепные реакции и свои уровни',
                 'fifteen', [('a.mvx', 'Programs/Workshop.mvx'), ('w.dat', 'System/Games/workshop/Workshop.dat'), ('w.cat', 'System/Locale/ru/workshop.cat')]),
    'paint': ('6', '1.4', '0.6', 'app', 'Paint', 'Рисовалка', 'Pictures PNG and BMP', 'Рисунки PNG и BMP, кисти, заливка, текст', 'paint', [('b.mvx', 'Programs/Paint.mvx')]),
    'chess': ('3', '1.2', '0.6', 'game', 'Chess', 'Шахматы', 'Against the computer', 'Против компьютера, вдвоём и по сети', 'chess', [('a.mvx', 'Programs/Chess.mvx')]),
    'irc': ('2', '1.1', '0.6', 'net', 'IRC chat', 'Чат IRC', 'Channels', 'Каналы irc.karabas.uk и других серверов', 'irc', [('b.mvx', 'Programs/IRC.mvx')]),
    'audius': ('1', '1.0', '0.6', 'net', 'Audius', 'Audius', 'Music', 'Музыка из сети, нужен ZiFi32', 'audius', [('a.mvx', 'Programs/Audius.mvx')]),
    'nardy': ('1', '1.0', '0.6', 'game', 'Nardy', 'Длинные нарды', 'Backgammon', 'Против компьютера и по сети', 'nardy', [('a.mvx', 'Programs/Nardy.mvx')]),
    'future': ('1', '3.0', '9.0', 'system', 'Future', 'Будущее', 'Later', 'Для системы, которой ещё нет', 'clock', [('a.mvx', 'System/Bin/future.mvx')])}
NEWS = {'paint': 'Заливка не выходит за край выделения. «Сохранить как» помнит последнюю папку.', 'irc': 'Каналы запоминаются.'}


def make(root):
    for pid, (ver, show, osv, kind, en, ru, aen, aru, icon, files) in PK.items():
        d = os.path.join(root, pid)
        os.makedirs(d)
        shutil.copy(os.path.join(APPS, icon, 'icon.png'), d + '/i.png')
        shutil.copy(M1, d + '/a.mvx')
        shutil.copy(M2, d + '/b.mvx')
        open(d + '/w.dat', 'wb').write(GAME)
        open(d + '/w.cat', 'w').write('0 Мастерская\n')
        t = f'ver {ver}\nshow {show}\nos {osv}\nkind {kind}\nname {en}\nname.ru {ru}\nabout {aen}\nabout.ru {aru}\nicon i.png\n'
        if pid in NEWS:
            t += f'news New things\nnews.ru {NEWS[pid]}\n'
        open(d + '/package.txt', 'w').write(t + ''.join(f'file {a} {b}\n' for a, b in files))


make(T + '/pk')
subprocess.run([sys.executable, TOOL, T + '/pk', T + '/www/ok', '--key', KEY, '--serial', '100'], check=True, stdout=subprocess.DEVNULL)
# О34 olds: «Будущее» 2.9 published for 0.6, then 3.0 for 9.0: 2.9 stays as "old", the last for this system
was = PK['future']
PK['future'] = ('2', '2.9', '0.6') + was[3:9] + ([('b.mvx', 'System/Bin/future.mvx')],)
make(T + '/pkf0')
subprocess.run([sys.executable, TOOL, T + '/pkf0', T + '/www/olds0', '--key', KEY, '--serial', '103'], check=True, stdout=subprocess.DEVNULL)
PK['future'] = ('3', '3.0', '9.0') + was[3:]
make(T + '/pkf1')
subprocess.run([sys.executable, TOOL, T + '/pkf1', T + '/www/olds', '--key', KEY, '--serial', '104', '--prev', T + '/www/olds0/catalog.txt'], check=True, stdout=subprocess.DEVNULL)
PK['future'] = was
# О31 next: Workshop 1.2: another program, its data and texts the same; Audius 1.1: the image's program and one file more
now = dict(PK)
PK['workshop'] = ('12', '1.2') + PK['workshop'][2:9] + ([('b.mvx', 'Programs/Workshop.mvx')] + PK['workshop'][9][1:],)
PK['audius'] = ('2', '1.1') + PK['audius'][2:9] + (PK['audius'][9] + [('w.cat', 'System/Locale/ru/audius.cat')],)
make(T + '/pk1')
subprocess.run([sys.executable, TOOL, T + '/pk1', T + '/www/next', '--key', KEY, '--serial', '101'], check=True, stdout=subprocess.DEVNULL)
# the queue of «Обновить всё» (srv.py, /many/): five updates, one's file broken off once, two's always damaged
PK = dict(now)
for pid, ver, extra in (('audius', '2', b'CUT once' * 500), ('chess', '4', b'DAMAGED ' * 500), ('irc', '2', None), ('nardy', '2', b'DAMAGED ' * 400), ('paint', '6', None)):
    PK[pid] = (ver, '2.0') + PK[pid][2:9] + (PK[pid][9] + ([('q.dat', f'System/Games/{pid}.dat')] if extra else []),)
    if extra:
        os.makedirs(f'{T}/q', exist_ok=True)
        open(f'{T}/q/{pid}', 'wb').write(extra)
make(T + '/pk2')
for pid in ('audius', 'chess', 'nardy'):
    shutil.copy(f'{T}/q/{pid}', f'{T}/pk2/{pid}/q.dat')
subprocess.run([sys.executable, TOOL, T + '/pk2', T + '/www/many', '--key', KEY, '--serial', '102'], check=True, stdout=subprocess.DEVNULL)
PK = now
PK['paint'] = ('5', '1.3') + PK['paint'][2:]
make(T + '/pk0')
subprocess.run([sys.executable, TOOL, T + '/pk0', T + '/www/old', '--key', KEY, '--serial', '99'], check=True, stdout=subprocess.DEVNULL)
# О31: a system: the image it is fetched over (no starter in it), the new one, its description in /sys/
ENV = dict(os.environ, MTOOLS_SKIP_CHECK='1')


def disk(name, files):
    p = f'{T}/{name}.img'
    subprocess.run(['mformat', '-C', '-i', p, '-h', '16', '-s', '63', '-t', '32', '::'], check=True, env=ENV)
    for k in ('System', 'System/Bin', 'Programs'):
        subprocess.run(['mmd', '-i', p, '::' + k], check=True, env=ENV)
    for k, d in files.items():
        subprocess.run(['mcopy', '-i', p, '-', '::' + k], input=d, check=True, env=ENV)
    return p


kern = lambda v: b'MVRB' + v.to_bytes(4, 'big') + bytes((k * 11 + v) & 255 for k in range(89992))
one = disk('sys0', {'AUTORUN.MVX': kern(26122108), 'System/Bin/cat.mvx': b'cat 0', 'System/Bin/ls.mvx': b'ls 0'})
two = disk('sys1', {'AUTORUN.MVX': b'the starter', 'Malvina.mvx': kern(26122500), 'System/version.txt': b'ver 26122500\nshow 0.11\n', 'System/Bin/cat.mvx': b'cat 1',
                    'System/Bin/ls.mvx': b'ls 0', 'Programs/Terminal.mvx': b'terminal 1'})
open(T + '/news.txt', 'w').write('One look of the About windows\nPaint opens big pictures when memory is short\n'
                                 'ru окна «О программе» одного вида\nru Рисовалка открывает большие картинки, когда памяти мало\n')
shutil.copytree(T + '/www/ok', T + '/www/sys')
subprocess.run([sys.executable, os.path.join(os.path.dirname(TOOL), 'mksystem.py'), two, T + '/www/sys', '--key', KEY, '--news', T + '/news.txt', '--base', one], check=True, stdout=subprocess.DEVNULL)
open(T + '/kernel.old', 'wb').write(kern(26122108))
open(T + '/kernel.new', 'wb').write(kern(26122500))
open(T + '/packages.txt', 'w').write('audius 1 1.0\nchess 3 1.2\nirc 1 1.0\nnardy 1 1.0\npaint 5 1.3\n')
open(T + '/w.dat', 'wb').write(GAME)
