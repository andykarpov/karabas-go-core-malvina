#!/usr/bin/env python3
"""О24 o24core: cases.py <folder> <key>: packages for mkcatalog.py (its own refusals checked), and signed texts."""
import base64
import hashlib
import os
import subprocess
import sys
from PIL import Image

T, KEY = sys.argv[1], sys.argv[2]
HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, '../../tools/mkcatalog.py')
PK = {
    'game': ("ver 11\nshow 1.1\nos 0.7\nkind game\nname Malvina's Workshop\nname.ru Мастерская Мальвины\nname.uk Майстерня Мальвіни\nabout Chains\nabout.ru Игра ёжика\n"
             'icon i.png\nfile a Programs/W.mvx\nfile b System/Games/w.dat\n'),
    'paint': 'ver 5\nshow 1.4\nos 0.6\nkind app\nname Paint\nabout Pictures\nnews New\nnews.ru Новое\nnews.uk Нове\nicon i.png\nfile b Programs/Paint.mvx\n',
    'zz-9': 'ver 1\nshow 1.0\nos 0.6\nkind net\nname Zed\nabout The last\nnews Faster\nicon i.png\nfile a System/Bin/z.mvx\n'}


def make(root, pk):
    for k, t in pk.items():
        d = os.path.join(root, k)
        os.makedirs(d, exist_ok=True)
        open(d + '/package.txt', 'w').write(t)
        open(d + '/a', 'w').write('abc')
        open(d + '/b', 'w').write('hello')
        Image.new('RGBA', (48, 48), (255, 0, 0, 255)).save(d + '/i.png')


def tool(root, out):
    return subprocess.run([sys.executable, TOOL, root, out, '--key', KEY, '--serial', '77'], capture_output=True, text=True)


make(T + '/pk', PK)
r = tool(T + '/pk', T + '/out')
if r.returncode:
    sys.exit('cases: ' + r.stderr)
os.replace(T + '/out/catalog.txt', T + '/c.txt')
for k, (a, b) in enumerate((('System/Games/w.dat', 'System/Settings/w'), ('ver 11', 'ver 0'), ('Programs/W.mvx', 'Programs/../W'), ('kind game', 'kind toy'),
                            ('about Chains\n', ''), ('Programs/W.mvx', 'Programs/Paint.mvx'), ('show 1.1', 'show 1.1.1.1.1.1.1'), ('show 1.1', 'show 1 1'))):
    make(T + f'/bad{k}', dict(PK, game=PK['game'].replace(a, b)))
    if tool(T + f'/bad{k}', T + '/badout').returncode == 0:
        sys.exit(f'cases: mkcatalog.py took {a} -> {b}')

def mvx(lib, slot):                      # a program of 4 bytes, one relocation, one import, one library asked for
    w = lambda *v: b''.join(x.to_bytes(4, 'big') for x in v)
    return b'MVX2\0\1\0\0' + w(64, 4, 0, 0, 0, 1, 1, 1) + bytes(24) + bytes(4 + 4 + 8) + bytes([lib, 0]) + slot.to_bytes(2, 'big')


for k, (lib, slot, osv, ok) in enumerate(((4, 33, '0.7', 1), (4, 35, '0.7', 0), (4, 35, '0.8', 1), (4, 36, '0.7', 0), (4, 36, '0.9', 0), (4, 36, '0.10', 1), (3, 28, '0.7', 1), (2, 43, '0.9', 0), (1, 53, '0.7', 0), (7, 741, '0.6', 1), (4, 9999, '0.10', 0))):
    d = T + f'/os{k}'                    # "os" older than the libraries' slots: refused
    make(d, dict(PK, game=PK['game'].replace('os 0.7', 'os ' + osv)))
    open(d + '/game/a', 'wb').write(mvx(lib, slot))
    if (tool(d, T + '/osout').returncode == 0) != bool(ok):
        sys.exit(f'cases: mkcatalog.py: os {osv}, slot {slot} of library {lib}: {"refused" if ok else "taken"}')

pub = [sys.executable, TOOL, T + '/pk', T + '/out2', '--key', KEY, '--prev', T + '/c.txt']   # --prev: the same files, changed, a new version
if subprocess.run(pub, capture_output=True).returncode:
    sys.exit('cases: --prev: the same refused')
open(T + '/pk/paint/b', 'w').write('other')
if subprocess.run(pub, capture_output=True).returncode == 0:
    sys.exit('cases: --prev: files changed under the same version')
open(T + '/pk/paint/package.txt', 'w').write(PK['paint'].replace('ver 5', 'ver 6'))
if subprocess.run(pub, capture_output=True).returncode:
    sys.exit('cases: --prev: a new version refused')
# --only: the game built again stays as published
GF = [ln.split()[1] for ln in PK['game'].splitlines() if ln.startswith('file ')][0]
was = open(T + '/pk/game/' + GF, 'rb').read()
open(T + '/pk/game/' + GF, 'wb').write(was + b'!')
entry = lambda f: open(f).read().split('id game\n')[1].split('\nend\n')[0]
if subprocess.run(pub, capture_output=True).returncode == 0:
    sys.exit('cases: --prev: the game changed under the same version')
if subprocess.run(pub + ['--only', 'paint'], capture_output=True).returncode or entry(T + '/out2/catalog.txt') != entry(T + '/c.txt') or '\nver 6\n' not in open(T + '/out2/catalog.txt').read():
    sys.exit('cases: --only paint: the game must stay as published, paint 6 go in')
if open(T + '/out2/catalog.txt').read().splitlines().count('done') != 1:
    sys.exit('cases: --only: one done')
if subprocess.run(pub + ['--only', 'game'], capture_output=True).returncode == 0 or subprocess.run(pub + ['--only', 'nosuch'], capture_output=True).returncode == 0:
    sys.exit('cases: --only: a raised version left out, or an unknown package, taken')
open(T + '/pk/game/' + GF, 'wb').write(was)
# "outside": as published, its files not needed, until --only names it; never in the image's list
Z, GONE = T + '/pk/zz-9/package.txt', T + '/pk/zz-9/a'
zed = lambda f: open(f).read().split('id zz-9\n')[1].split('\nend\n')[0]
open(Z, 'w').write('outside\n' + PK['zz-9'])
os.remove(GONE)
if subprocess.run(pub, capture_output=True).returncode or zed(T + '/out2/catalog.txt') != zed(T + '/c.txt'):
    sys.exit('cases: outside: not as published')
if subprocess.run(pub + ['--only', 'paint,zz-9'], capture_output=True).returncode == 0 or tool(T + '/pk', T + '/badout').returncode == 0:
    sys.exit('cases: outside: published without its files')
open(GONE, 'w').write('new')
open(Z, 'w').write('outside\n' + PK['zz-9'].replace('ver 1', 'ver 2'))
if subprocess.run(pub, capture_output=True).returncode == 0:
    sys.exit('cases: outside: a raised version left out, not told')
if subprocess.run(pub + ['--only', 'paint,zz-9'], capture_output=True).returncode or '\nver 2\n' not in '\n' + zed(T + '/out2/catalog.txt') + '\n':
    sys.exit('cases: outside: --only zz-9: a new version refused')
r = subprocess.run([sys.executable, TOOL, T + '/pk', '--image'], capture_output=True, text=True)
if r.stdout != 'game 11 1.1\npaint 6 1.4\n':
    sys.exit('cases: outside: --image: ' + r.stdout + r.stderr)
r = subprocess.run([sys.executable, TOOL, T + '/pk', '--image', '--outside'], capture_output=True, text=True)
if r.stdout != 'game 11 1.1\npaint 6 1.4\nzz-9 2 1.0\n':
    sys.exit('cases: outside: --image --outside: ' + r.stdout + r.stderr)
open(Z, 'w').write(PK['zz-9'])
r = subprocess.run([sys.executable, TOOL, T + '/pk', '--image', '--without', 'game'], capture_output=True, text=True)
if r.stdout != 'paint 6 1.4\nzz-9 1 1.0\n':
    sys.exit('cases: --image: ' + r.stdout + r.stderr)

# О34: the last version for each older system kept as "old" when "os" grows; --hist: older catalogues read for them too
def step(d, ver, osv, data, prev=None, extra=()):
    make(d, dict(PK, game=PK['game'].replace('ver 11', f'ver {ver}').replace('show 1.1', f'show 1.{ver}').replace('os 0.7', 'os ' + osv) + 'news Better\n'))
    open(d + '/game/a', 'w').write(data)
    r = subprocess.run([sys.executable, TOOL, d, d + '/out', '--key', KEY, '--serial', '78'] + (['--prev', prev] if prev else []) + list(extra), capture_output=True, text=True)
    if r.returncode:
        sys.exit(f'cases: old: ver {ver}: {r.stderr}')
    return d + '/out/catalog.txt'


game = lambda f: [ln for ln in entry(f).splitlines() if ln.startswith(('old', 'ofile'))]
o1 = step(T + '/old-v11', 11, '0.7', 'abc')
o2 = step(T + '/old-v12', 12, '0.9', 'abcd', o1)
o3 = step(T + '/old-v13', 13, '0.9', 'abcde', o2)
o4 = step(T + '/old-v14', 14, '0.10', 'abcdef', o3)
SUM = lambda s: hashlib.sha256(s.encode()).hexdigest()
OLD13 = ['old 13 1.13 0.9', f'ofile {SUM("abcde")} 5 Programs/W.mvx', f'ofile {SUM("hello")} 5 System/Games/w.dat']
OLD11 = ['old 11 1.11 0.7', f'ofile {SUM("abc")} 3 Programs/W.mvx', f'ofile {SUM("hello")} 5 System/Games/w.dat']
if game(o2) != OLD11 or game(o3) != OLD11 or game(o4) != OLD13 + OLD11:
    sys.exit(f'cases: old: {game(o2)} {game(o3)} {game(o4)}')
if game(step(T + '/old-h14', 14, '0.10', 'abcdef', o1, ['--hist', o3])) != OLD13 + OLD11:
    sys.exit('cases: old: --hist not read')
if game(step(T + '/old-p14', 14, '0.10', 'abcdef', o4, ['--only', 'paint'])) != OLD13 + OLD11:
    sys.exit('cases: old: not in --only, its olds lost')
if game(step(T + '/old-s15', 15, '0.10', 'abcdefg', o4)) != OLD13 + OLD11 or game(step(T + '/old-u16', 16, '0.11', 'abcdefgh', o4)) != ['old 14 1.14 0.10'] + [f'ofile {SUM("abcdef")} 6 Programs/W.mvx', f'ofile {SUM("hello")} 5 System/Games/w.dat'] + OLD13 + OLD11:
    sys.exit('cases: old: the same os kept no new old, a grown one keeps all')
os.replace(o4, T + '/o.txt')

# О34: changes.txt: "news" from its newest version, the line "changes"; --os-changes: the system's
HP = '= 1.4 2026-12-21\nFill stays inside\nru Заливка не выходит\nuk Заливка не виходить\nSave as remembers\nru «Сохранить как» помнит\n\n# old\n= 1.3 2026-12-20\nFirst\n'
HO = '= 0.12 2026-12-21\nUkrainian\nru Украинский\nuk Українська\n= 0.1 2026-11-01\nThe start\n'


def hist(name, paint_txt, changes, extra=()):
    d = T + '/' + name
    make(d, dict(PK, paint=paint_txt))
    if changes is not None:
        open(d + '/paint/changes.txt', 'w').write(changes)
    open(d + '/os.txt', 'w').write(HO)
    return subprocess.run([sys.executable, TOOL, d, d + '/out', '--key', KEY, '--serial', '79', '--os-changes', d + '/os.txt'] + list(extra), capture_output=True, text=True), d


NONEWS = PK['paint'].replace('news New\nnews.ru Новое\nnews.uk Нове\n', '')
r, d = hist('h0', NONEWS, HP)
if r.returncode:
    sys.exit('cases: changes: ' + r.stderr)
cat = open(d + '/out/catalog.txt').read()
hp, ho = hashlib.sha256(HP.encode()).hexdigest(), hashlib.sha256(HO.encode()).hexdigest()
blk = cat.split('id paint\n')[1].split('\nend\n')[0].splitlines()
if f'changes {hp} {len(HP.encode())}' not in blk or f'\nchanges {ho} {len(HO.encode())}\nid ' not in cat or 'news Fill stays inside Save as remembers' not in blk or 'news.ru Заливка не выходит «Сохранить как» помнит' not in blk or any(ln.startswith('news.uk') for ln in blk):
    sys.exit('cases: changes: ' + '\n'.join(blk))
if open(f'{d}/out/files/{hp}').read() != HP or open(f'{d}/out/files/{ho}').read() != HO:
    sys.exit('cases: changes: the files')
os.replace(d + '/out/catalog.txt', T + '/h.txt')
open(T + '/hp.txt', 'w').write(HP)
for k, (p, c) in enumerate(((PK['paint'], HP), (NONEWS, HP.replace('= 1.4', '= 1.5')), (NONEWS, HP.replace('2026-12-20', '2026-12-22')), (NONEWS, HP.replace('= 1.3', '= 1.4')),
                            (NONEWS, 'Before\n' + HP), (NONEWS, HP.replace('\nFirst\n', '\nFirst\nru Раз\nru Два\n')), (NONEWS, HP.replace('Fill stays inside', 'Fill ' * 40)),
                            (NONEWS, HP.replace('\n# old\n= 1.3 2026-12-20\nFirst', '\n= 1.3 2026-12-20')), (NONEWS, HP.replace('2026-12-20', '2026-12-2')), (NONEWS, HP.replace('\n', '\r\n')),
                            (NONEWS, HP.replace('= 1.3 ', '= 1 3 ')), (NONEWS, HP + '= 1.2 2026-12-19\n'))):
    if hist(f'hb{k}', p, c)[0].returncode == 0:
        sys.exit(f'cases: changes: bad {k} taken')
CH = [(0, HP), (0, HO), (0, HP.replace('\nuk Заливка не виходить', '')), (-2, ''), (-2, 'Before\n' + HP), (-2, HP.replace('ru Заливка не выходит\n', 'ru Заливка не выходит\nru Ещё\n')),
      (-2, HP.replace('= 1.3 2026-12-20\nFirst\n', '= 1.3 2026-12-20\n')), (-2, HP.replace('2026-12-20', '2026-12-2x')), (-2, HP.replace('2026-12-20', '2026-12-200')), (-2, HP.replace('= 1.3 2026', '= 1.3.1.1.1.1.1 2026')),
      (-2, HP[:-1]), (-2, HP.replace('Fill', 'Fi\tll')), (-2, HP.replace('= 1.4 2026-12-21\n', '= 1.4 2026-12-21\nru Раньше\n')), (-2, HP.replace('uk Заливка не виходить', 'uk ')),
      (0, HP.replace('Save as remembers', 'ru')), (-2, HP.replace('= 1.3 2026', '=  2026')), (-2, '= 1 2026-01-01\nx\n' * 161), (0, '= 1 2026-01-01\nx\n' * 160), (-2, '= 1 2026-01-01\n' + 'x\n' * 1201), (0, '= 1 2026-01-01\n' + 'x\n' * 1200), (-2, '= 1.5 2026-12-22\n' + HP)]
with open(T + '/hc.txt', 'w') as f:
    for k, (want, t) in enumerate(CH):
        open(f'{T}/hc{k}', 'w').write(t)
        f.write(f'{want} hc{k}\n')

H = 'a' * 64
P = f'id a\nver 1\nshow 1\nos 0.1\nkind app\nname A\nabout B\nfile {H} 3 Programs/a\nend\n'
W = f'malvina-catalog 1\nserial 5\nicons {H} 6656\n' + P + 'done\n'
TEXTS = [(0, W), (-3, W.replace('catalog 1', 'catalog 2')), (-2, W.replace('malvina-', 'x-')), (-2, W.replace('serial 5\n', '')), (-2, W.replace('done\n', '')),
         (-2, W + 'x'), (-2, W + '\0x'), (-2, W.replace('end\n', '')), (-2, W.replace('6656', '4096')), (-2, W.replace('ver 1\n', '')), (-2, W.replace('os 0.1', 'os 0.256')),
         (-2, W.replace('id a', 'id ../a')), (0, W.replace('serial 5\n', 'serial 5\nlater thing\n')), (0, W.replace('ver 1\n', 'ver 1\nlater thing\n')),
         (0, W.replace('kind app', 'kind music')), (-2, W.replace(' 3 Programs', ' 0 Programs')), (-2, W.replace(H + ' 3', H[:-1] + 'g 3')),
         (-2, W.replace('ver 1\n', 'ver 1000000\n')), (-2, W.replace('serial 5', 'serial 9999999999')), (-2, W.replace('\ndone', '\ndone\0')), (-2, W.replace('name A', 'name')), (-2, W.replace('show 1', 'show 123456789012')),
         (-2, W.replace(P, P * 129).replace('6656', str(6656 * 129))), (0, W.replace(P, P * 128).replace('6656', str(6656 * 128))),
         (0, W.replace('serial 5\n', 'serial 5\n' + 'later thing\n' * 7900)), (-1, W.replace('serial 5\n', 'serial 5\n' + 'later thing\n' * 8200)),       # О69: 95 KB, 98 KB
         (-2, W.replace(f'file {H} 3 Programs/a\n', f'file {H} 3 Programs/a\n' * 17))]
PO = P.replace('ver 1\nshow 1\nos 0.1', 'ver 3\nshow 3\nos 0.13').replace('end\n', f'old 2 2 0.12\nofile {H} 4 Programs/a\nold 1 1 0.1\nofile {H} 5 Programs/a\nend\n')
WO = W.replace(P, PO)        # corehost: this system 0.12
TEXTS += [(0, WO), (0, WO.replace('os 0.13', 'os 0.12')), (-2, WO.replace('old 2 2', 'old 3 2')), (-2, WO.replace('old 1 1', 'old 2 1')), (-2, WO.replace('old 2 2 0.12', 'old 2 2')),
          (-2, WO.replace('0.12\n', '0.256\n')), (-2, WO.replace('old 2 2 ', 'old 2 123456789012 ')), (-2, WO.replace('old 1 1 0.1\n', 'old 1 1 0.1\nfile ' + H + ' 3 Programs/b\n')),
          (-2, WO.replace('old 1 1 0.1\n', 'old 1 1 0.1\nos 0.1\n')), (-2, W.replace('end\n', f'ofile {H} 3 Programs/a\nend\n')), (-2, WO.replace(f'ofile {H} 5', f'ofile {H} 0')),
          (-2, WO.replace(f'ofile {H} 4 Programs/a\n', '')), (0, WO.replace(f'ofile {H} 5 Programs/a\n', '')), (-2, WO.replace(f'ofile {H} 4', f'ofile {H[:-1]}g 4')),
          (-2, WO.replace(f'ofile {H} 4 Programs/a\n', f'ofile {H} 4 Programs/a\n' * 17)), (0, WO.replace(f'ofile {H} 5 Programs/a\n', f'ofile {H} 5 Programs/a\n' * 17)), (-2, WO.replace('old 2 2', 'old 0 2'))]
SF = f'file {H} 7 kernel.mvx\nfile {H} 2 start.mvx\nfile {H} 3 System/Bin/a.mvx\nfile {H} 4 Programs/T.mvx\n'
Y = 'malvina-system 1\nver 26122500\nshow 0.11\nnews One\nnews Two\nnews.ru Раз\nnews.ru Два\n' + SF + 'base 26122108 0 3\nbase 26122002 0 2 3\ndone\n'
SYS = [(0, Y), (0, Y.replace('show', 'later x\nshow').replace('news.ru Два\n', 'news.ru Два\nnews.uk Раз-у\nnews.uk Два-у\n')), (-3, Y.replace('system 1', 'system 2')), (-2, Y.replace('system 1', 'catalog 1')), (-2, Y.replace('done\n', '')), (-2, Y + 'x\n'), (-2, Y.replace('ver 26122500\n', '')),
       (-2, Y.replace('show 0.11\n', '')), (-2, Y.replace('0.11', '0.11.11.11.11')), (-2, Y.replace('news.ru Два\n', '')), (-2, Y.replace('news.ru Два\n', 'news.ru Два\nnews.uk Раз-у\n')), (-2, Y.replace('news One', 'news One\nnews 1')), (-2, Y.replace('news.ru Раз', 'news.ru Раз\nnews.ru 1')),
       (-2, Y.replace('kernel.mvx', 'k.mvx')), (-2, Y.replace('start.mvx', 'System/s')), (-2, Y.replace('Programs/T', 'Programs/../T')), (-2, Y.replace('Programs/T', 'Demo/T')), (-2, Y.replace('Programs/T.mvx', 'System/Settings/x.cfg')),
       (-2, Y.replace('108 0 3', '108 0 4')), (-2, Y.replace('108 0 3', '108 0 1')), (-2, Y.replace('108 0 3', '108 3')), (-2, Y.replace('108 0 3', '108 0 x')), (-2, Y.replace(' 4 Programs', ' 0 Programs')),
       (-2, Y.replace(SF, SF + f'file {H} 1 System/z\n' * 197)), (0, Y.replace(SF, SF + f'file {H} 1 System/z\n' * 196))]
with open(T + '/s.txt', 'w') as f:
    for k, (want, t) in enumerate(SYS):
        s = subprocess.run(['openssl', 'dgst', '-sha256', '-sign', KEY], input=t.encode(), capture_output=True, check=True).stdout
        open(f'{T}/s{k}', 'wb').write(b'sig ' + base64.b64encode(s) + b'\n' + t.encode())
        f.write(f'{want} s{k}\n')
with open(T + '/n.txt', 'w') as f:
    for k, (want, t) in enumerate(TEXTS):
        s = subprocess.run(['openssl', 'dgst', '-sha256', '-sign', KEY], input=t.encode(), capture_output=True, check=True).stdout
        open(f'{T}/t{k}', 'wb').write(b'sig ' + base64.b64encode(s) + b'\n' + t.encode())
        f.write(f'{want} t{k}\n')
