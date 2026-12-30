#!/usr/bin/env python3
"""О70 o70share: a PC works with the shared folder by smbclient and says what is wrong.
client.py <port> <work folder> <folder shared as it is on the PC, or -> [ro]"""
import os, random, re, subprocess, sys

port, work, card = sys.argv[1], sys.argv[2], None if sys.argv[3] == '-' else sys.argv[3]
ro = len(sys.argv) > 4
n = bad = 0


def smb(cmds, d=None):
    a = ['smbclient', '//127.0.0.1/SD2', '-p', port, '-N', '-m', 'SMB3', '-t', '60', '-s', os.path.join(work, 'smb.conf')]
    if d:
        a += ['-D', d]
    r = subprocess.run(a + ['-c', cmds], cwd=work, capture_output=True, timeout=300, encoding='utf-8', errors='replace')
    return r.stdout + r.stderr


def check(what, got, want=True):
    global n, bad
    n += 1
    if got != want:
        bad += 1
        print('%s: %r, not %r  WRONG' % (what, got, want))


def names(out):
    """a listing: name -> (size, time)"""
    r = {}
    for ln in out.splitlines():
        m = re.match(r'^  (.+?) +([DAHSRN]*) +(\d+)  (\w{3} \w{3} +\d+ [\d:]+ \d{4})$', ln)
        if m:
            r[m.group(1)] = (int(m.group(3)), m.group(4))
    return r


def put(name, data):
    with open(os.path.join(work, name), 'wb') as f:
        f.write(data)


def got(name):
    p = os.path.join(work, name)
    if not os.path.exists(p):
        return None
    with open(p, 'rb') as f:
        b = f.read()
    os.unlink(p)
    return b


open(os.path.join(work, 'smb.conf'), 'w').write('[global]\nclient min protocol = SMB2\n')
os.environ.update(LC_ALL='C.UTF-8', TZ='UTC')
R = random.Random(70)
big, small = R.randbytes(300001), b'hello\n'

ls = names(smb('ls'))
check('the root', {k: v[0] for k, v in ls.items() if k != 'malvina'}, {'.': 0, '..': 0, 'Music': 0, 'readme.txt': 21, 'big.bin': 200000, 'Привет мир.txt': 7,
      [k for k in ls if '~' in k][0] if any('~' in k for k in ls) else 'no stand-in': 9, 'many': 0})
check('  its time', ls['readme.txt'][1], 'Mon Jan  2 03:04:06 2023')
alias = [k for k in ls if '~' in k]
check('  a stand-in', len(alias) == 1 and bool(re.fullmatch(r'Мiсто~[0-9A-F]{4}\.txt', alias[0])))
smb('get "%s" al' % (alias or ['?'])[0])
check('  is read by it', got('al'), 'місто'.encode()[:9])
smb('get big.bin b1; get "Привет мир.txt" b2')
check('a big one', got('b1') == random.Random(1).randbytes(200000))
check('a Russian name', got('b2'), b'privet\n')
check('many: 700 of them', sorted(k for k in names(smb('ls many/*')) if k[0] != '.'), sorted('File number %03d of a folder.dat' % i for i in range(700)))
out = smb('du')
check('the room', re.search(r'(\d+) blocks of size (\d+)\. (\d+) blocks available', out) is not None)

put('u1', big)
put('u2', small)
if ro:
    out = smb('put u2 new.txt; mkdir nd; del readme.txt; rename readme.txt r2.txt; put u2 readme.txt; rmdir Music')
    check('read only: five refusals or more', out.count('NT_STATUS_') >= 5)
    ls = names(smb('ls'))
    check('  nothing changed', sorted(k for k in ls if k[0] != '.' and k != 'malvina'), sorted(['Music', 'readme.txt', 'big.bin', 'Привет мир.txt', 'many'] + alias))
    check('  the same bytes', smb('get readme.txt r') and got('r'), b'The first line here.\n')
else:
    out = smb('mkdir Новая; cd Новая; put u1 "копия 1.bin"; put u2 пусто.txt; get "копия 1.bin" d1; rename "копия 1.bin" "вторая.bin"; get вторая.bin d2; ls')
    check('written and read at once', got('d1') == big)
    check('renamed', got('d2') == big)
    ls = names(out)
    check('  the listing', {k: v[0] for k, v in ls.items() if k[0] != '.'}, {'вторая.bin': 300001, 'пусто.txt': 6})
    check('  no errors', out.count('NT_STATUS_'), 0)
    put('u3', b'short')
    out = smb('cd Новая; put u3 вторая.bin; get вторая.bin d3')
    check('a longer one replaced', got('d3'), b'short')
    out = smb('rmdir Новая')
    check('a folder not empty stays', 'NT_STATUS_DIRECTORY_NOT_EMPTY' in out)
    out = smb('rename Новая/пусто.txt readme.txt')
    check('a taken name is refused', 'NT_STATUS_' in out)
    check('  the old one lives', smb('get readme.txt r') and got('r'), b'The first line here.\n')
    put('u0', b'')
    out = smb('put u0 zero; get zero d0; rename Новая Старая; cd Старая; ls; get пусто.txt d4')
    check('an empty file', got('d0'), b'')
    check('a folder renamed', got('d4'), small)
    out = smb('rename Старая/пусто.txt Music/x.txt; get Music/x.txt d5; get ../../etc/passwd d6; get ..\\..\\x d7')
    check('moved to another folder', got('d5'), small)
    check('nothing out of the folder', (got('d6'), got('d7')), (None, None))
    out = smb('allinfo big.bin')
    check('allinfo', 'write_time:     Mon Jan  2 03:04:06 AM 2023' in out or 'write_time:     Mon Jan  2 03:04:06 2023' in out)
    smb('utimes "Привет мир.txt" -1 -1 24:06:07-08:10:12 -1')
    check('a time set from the PC', names(smb('ls'))['Привет мир.txt'][1], 'Fri Jun  7 08:10:12 2024')
    if card:
        check('  on the card in its zone', int(os.stat(os.path.join(card, 'Привет мир.txt')).st_mtime), 1717747812 + int(os.environ.get('SH_ZONE', 0)))
    out = smb('reput u1 u1r; get u1r d8')
    check('put again, going on', got('d8') == big)
    out = smb('setmode readme.txt +r; allinfo readme.txt; setmode readme.txt -r')
    check('read-only set', 'attributes: RA' in out or 'attributes: AR' in out or 'R' in re.findall(r'attributes: (\w+)', out + ' attributes: -')[0])
    out = smb('del Music/x.txt; del u1r; del zero; del Старая/вторая.bin; rmdir Старая; ls')
    check('deleted: no errors', out.count('NT_STATUS_'), 0)
    ls = names(out)
    check('  as it was', sorted(k for k in ls if k[0] != '.' and k != 'malvina'), sorted(['Music', 'readme.txt', 'big.bin', 'Привет мир.txt', 'many'] + alias))
    # the server keeps 8 requests: two big copies at a time may be refused by it, not by us
    ps = [subprocess.Popen(['smbclient', '//127.0.0.1/SD2', '-p', port, '-N', '-m', 'SMB3', '-t', '60', '-s', 'smb.conf', '-c', ('get big.bin p%d' if not i else 'ls many/*; get readme.txt p%d') % i], cwd=work,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT) for i in range(3)]
    say = [p.communicate(timeout=300)[0].decode(errors='replace') for p in ps]
    say = [ln for s in say for ln in s.splitlines() if 'NT_STATUS' in ln]
    check('  no errors', say, [])
    check('three at a time', [got('p%d' % i) == (b'The first line here.\n' if i else random.Random(1).randbytes(200000)) for i in range(3)], [True] * 3)
print('CLIENT %d checks, %d WRONG' % (n, bad))
sys.exit(bad != 0)
