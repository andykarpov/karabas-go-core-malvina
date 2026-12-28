#!/usr/bin/env python3
"""О70 o70share: the card after the client: whole (fsck.fat), the files as they were. lookcard.py <image> <folder it was made from>"""
import os, subprocess, sys
img, card = sys.argv[1:]
part = img + '.part'
with open(img, 'rb') as f, open(part, 'wb') as g:
    f.seek(1 << 20)
    while b := f.read(1 << 20):
        g.write(b)
r = subprocess.run(['fsck.fat', '-n', part], capture_output=True, text=True)
os.unlink(part)
bad = r.returncode
if bad:
    print(r.stdout)
for name in ['readme.txt', 'big.bin', 'Привет мир.txt', 'Місто.txt', 'many/File number 699 of a folder.dat']:
    got = subprocess.run(['mtype', '-i', img + '@@1M', '::' + name], capture_output=True).stdout
    if got != open(os.path.join(card, name), 'rb').read():
        bad = 1
        print(name, 'is not as it was')
ls = subprocess.run(['mdir', '-b', '-i', img + '@@1M', '::'], capture_output=True, text=True).stdout.split('\n')
want = {'::/readme.txt', '::/big.bin', '::/Привет мир.txt', '::/Місто.txt', '::/many/', '::/Music/', '::/malvina/', '::/done.flg', ''}
if set(ls) != want:
    bad = 1
    print('the root:', ls)
sys.exit(bad != 0)
