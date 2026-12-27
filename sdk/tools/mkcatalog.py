#!/usr/bin/env python3
"""О24: the signed catalogue of programs for Catalog.mvx (apps/catalog/ccore.h has the format).
    mkcatalog.py <packages> <out> --key key.pem [--serial N]     <out>/catalog.txt, icons.bin by its sum, files/<sha256>
        --root DIR: the packages' files and icons are named from DIR (sdk/packages: the repository), not beside package.txt
        --prev catalog.txt: the one published: a package whose files changed must have a greater "ver"
        --prev: О34: a package whose "os" grew keeps the version before as "old" (with its "ofile" lines): the last version for each
        older system, newest first, the files already on the server; --hist catalog.txt (again and again): older catalogues, read
        for these too
    --os-changes os/changes.txt: О34, the system's releases (a line "changes" of the catalogue); a package's changes.txt beside
        package.txt: its history, and "news" from its newest version
    --prev with a package of the line "outside" (its files are built in a repository beside this one): it stays as
            published until --only names it, and its files need not be there
        --only ID,ID: with --prev: the new packages are these, the others stay as published, line by line (a program built
            again for a newer OS differs in its table of libraries alone, and would not start on the OS it was made for)
    mkcatalog.py <packages> --image [--outside] [--without ID]   the image's list, "<id> <ver> <show>" (/disk/System/packages.txt);
                                                                 those "outside" with --outside only (tools/mkrelease.sh)
    mkcatalog.py --icon FILE.png                              C: an icon as in icons.bin (О31: the system's row)
    mkcatalog.py --pub key.pem                                   the public key as C (apps/catalog/key.h)
<packages>/<id>/package.txt: the fields "ver", "show", "os", "kind", "name", "about", "news" (+ ".ru", ".uk"), "icon FILE.png",
"outside" (see above), lines "file SOURCE PLACE" (SOURCE beside package.txt, PLACE under /disk). The key: RSA-2048 with the exponent 3
(openssl genrsa -3: the 68000 checks it in about a second); it never goes into the repository."""
import argparse
import base64
import hashlib
import os
import re
import subprocess
import sys
import time

KINDS = ('game', 'app', 'net', 'system')
ROOTS = ('Programs/', 'System/Games/', 'System/Locale/', 'System/Bin/')
LIMIT = {'show': 11} | {k + l: n for k, n in (('name', 47), ('about', 119), ('news', 159)) for l in ('', '.ru', '.uk')}   # bytes of UTF-8
MAX_PKGS, MAX_FILES, MAX_TEXT = 128, 16, 96 * 1024       # О69: ccore.h CAT_MAX, CAT_FILES, CAT_TEXT; the Catalogue before 1.7: 64, 16, 48 KB
MAX_CHG = 64 * 1024                     # О34: a history (ccore.h CHG_TEXT; CHG_VERS, CHG_ITEMS)
# the slots of each library by the OS version, as the released images have them (os/lib/*.lock may come later: gfx had 28 in
# 0.7 already): a program that asks for more does not start on an older OS (MV_ELIBBAD). 0.0: what 0.7, the first OS with the
# catalogue, has. A new slot: a pair here, with the release that brings it.
SLOTS = {1: ('exec', (52, 0, 0), (53, 0, 8)), 2: ('dos', (41, 0, 0), (42, 0, 8), (43, 0, 10)), 3: ('gfx', (28, 0, 0)),
         4: ('wm', (33, 0, 0), (35, 0, 8), (38, 0, 10)), 5: ('snd', (14, 0, 0), (16, 0, 8))}


def die(s):
    sys.exit('mkcatalog: ' + s)


def needs(data):
    """the oldest OS (major, minor) whose libraries have the slots an MVX2 program asks for, and the library that says so"""
    if data[:4] != b'MVX2' or len(data) < 64:
        return (0, 0), ''
    w = lambda at: int.from_bytes(data[at:at + 4], 'big')
    at = w(8) + w(12) + 4 * w(28) + 8 * w(32)             # after the header, the image, the relocations and the imports
    old, why = (0, 0), ''
    for k in range(w(36)):
        lib, n = data[at + 4 * k], int.from_bytes(data[at + 4 * k + 2:at + 4 * k + 4], 'big')
        name, *had = SLOTS.get(lib, ('', (65535, 0, 0)))
        since = next((s[1:] for s in had if n <= s[0]), None)
        if not since:
            die(f'a program asks for slot {n} of {name}: SLOTS here does not say which OS has it')
        if since > old:
            old, why = since, f'slot {n} of {name}'
    return old, why


def icon4444(path):
    """32 x 32, then 48 x 48"""
    from PIL import Image
    im = Image.open(path).convert('RGBA')
    if im.size[0] != im.size[1] or im.size[0] < 48:
        die(f'{path}: {im.size}, a square of 48 or more is needed')
    out = bytearray()
    for n in (32, 48):
        for r, g, b, a in (im if im.size == (n, n) else im.resize((n, n), Image.LANCZOS)).getdata():
            v = (r + 8) // 17 << 8 | (g + 8) // 17 << 4 | (b + 8) // 17 | (a + 8) // 17 << 12
            out += v.to_bytes(2, 'big')
    return bytes(out)


def history(path):
    """О34: changes.txt -> (its bytes, [(show, date, [[en, ru, uk]])]); as ccore.c chg_open reads it, stricter"""
    data = open(path, 'rb').read()
    text = data.decode('utf-8')
    if len(data) > MAX_CHG or '\r' in text or (text and not text.endswith('\n')):
        die(f'{path}: over {MAX_CHG} bytes, CR or no last newline')
    out = []
    for ln in text.split('\n')[:-1]:
        if any(ord(c) < 32 for c in ln):
            die(f'{path}: a control character')
        if not ln or ln.startswith('#'):
            continue
        if ln.startswith('= '):
            m = re.fullmatch(r'= (\S{1,11}) (\d{4}-\d\d-\d\d)', ln)
            if not m or (out and not out[-1][2]):
                die(f'{path}: "{ln}"')
            if out and (m[2] > out[-1][1] or m[1] in [v[0] for v in out]):
                die(f'{path}: {m[1]}: the newest first, each version once')
            out.append((m[1], m[2], []))
        elif not out:
            die(f'{path}: a change before "= <version> <date>"')
        elif ln[:3] in ('ru ', 'uk '):
            k = 1 if ln[:2] == 'ru' else 2
            if not out[-1][2] or out[-1][2][-1][k] or not ln[3:]:
                die(f'{path}: "{ln}": a translation of no change, or twice')
            out[-1][2][-1][k] = ln[3:]
        else:
            out[-1][2].append([ln, None, None])
    if not out or not out[-1][2] or len(out) > 160 or sum(len(v[2]) for v in out) > 1200:
        die(f'{path}: no versions, an empty one, or too many')
    return data, out


def fields(folder):
    """the lines of package.txt as a dict (of "file" the last)"""
    rows = (ln.partition(' ') for ln in open(os.path.join(folder, 'package.txt'), encoding='utf-8').read().splitlines())
    return {k: v.strip() for k, _, v in rows if k}


def package(folder, pid, root=None, read=True):
    """-> (the lines, the icon, {sum: bytes}); read=False: the files not read, no lines of them"""
    if not re.fullmatch(r'[a-z0-9-]{1,24}', pid):
        die(f'{pid}: not an id')
    f, files = {}, []
    for ln in open(os.path.join(folder, 'package.txt'), encoding='utf-8').read().splitlines():
        if not ln.strip() or ln.startswith('#'):
            continue
        k, _, v = ln.partition(' ')
        v = v.strip()
        if k == 'outside' and not v:
            continue
        if k == 'file':
            src, _, place = v.partition(' ')
            place = place.strip()
            if not place.startswith(ROOTS) or re.search(r'//|/\.|[\\:*?"<>|\x00-\x1f]|/$', place) or len(place.encode()) > 80:
                die(f'{pid}: the place "{place}"')
            files.append((src, place))
        elif k in ('ver', 'os', 'kind', 'icon') or k in LIMIT:
            if k in f:
                die(f'{pid}: "{k}" twice')
            if len(v.encode()) > LIMIT.get(k, 200):
                die(f'{pid}: "{k}" is over {LIMIT[k]} bytes')
            f[k] = v
        else:
            die(f'{pid}: unknown line "{ln}"')
    chg = os.path.join(folder, 'changes.txt')
    cdata = None
    if os.path.exists(chg):                                 # О34: "news" from its newest version
        cdata, vers = history(chg)
        if any(k.startswith('news') for k in f):
            die(f'{pid}: "news" in package.txt and changes.txt: one of them')
        if vers[0][0] != f.get('show'):
            die(f'{pid}: changes.txt begins with {vers[0][0]}, "show" is {f.get("show")}')
        for k, l in (('news', 0), ('news.ru', 1), ('news.uk', 2)):
            items = vers[0][2]
            if l and not all(i[l] for i in items):
                continue
            v = items[0][l]                         # its changes while they fit
            for i in items[1:]:
                if len((v + ' ' + i[l]).encode()) > LIMIT[k]:
                    break
                v += ' ' + i[l]
            if len(v.encode()) > LIMIT[k]:
                die(f'{pid}: the first change of the newest version of changes.txt, as "{k}", is over {LIMIT[k]} bytes')
            f[k] = v
    for k in ('ver', 'show', 'os', 'kind', 'name', 'about', 'icon'):
        if not f.get(k):
            die(f'{pid}: no "{k}"')
    if re.search(r'\s', f['show']):
        die(f'{pid}: "show" with a blank (the line "old" is cut at blanks)')
    if not re.fullmatch(r'[1-9][0-9]{0,5}', f['ver']) or not re.fullmatch(r'[0-9]{1,3}\.[0-9]{1,3}', f['os']) or f['kind'] not in KINDS:
        die(f'{pid}: ver, os or kind')
    if not 1 <= len(files) <= MAX_FILES or len({p.lower() for _, p in files}) != len(files):
        die(f'{pid}: its files')
    out, blobs = [f'id {pid}'], {}
    for k in ('ver', 'show', 'os', 'kind', 'name', 'name.ru', 'name.uk', 'about', 'about.ru', 'about.uk', 'news', 'news.ru', 'news.uk'):
        if f.get(k):
            out.append(f'{k} {f[k]}')
    for src, place in files if read else ():
        try:
            data = open(os.path.join(root or folder, src), 'rb').read()
        except OSError as e:
            die(f'{pid}: {e}')
        if not data:
            die(f'{pid}: {src} is empty')
        since, why = needs(data)
        if since > tuple(map(int, f['os'].split('.'))):
            die(f'{pid}: {place} needs Malvina {since[0]}.{since[1]} ({why}), its "os" says {f["os"]}')
        h = hashlib.sha256(data).hexdigest()
        blobs[h] = data
        out.append(f'file {h} {len(data)} {place}')
    if read and cdata:
        h = hashlib.sha256(cdata).hexdigest()
        blobs[h] = cdata
        out.append(f'changes {h} {len(cdata)}')
    return out + ['end'], icon4444(os.path.join(root or folder, f['icon'])), blobs


def sign(key, body):
    r = subprocess.run(['openssl', 'dgst', '-sha256', '-sign', key], input=body, capture_output=True)
    if r.returncode or len(r.stdout) != 256:
        die('openssl: ' + r.stderr.decode(errors='replace') + f' ({len(r.stdout)} bytes, RSA-2048 gives 256)')
    return r.stdout


def modulus(key):
    r = subprocess.run(['openssl', 'rsa', '-in', key, '-noout', '-text'], capture_output=True, text=True)
    if r.returncode or not re.search(r'publicExponent: 3 ', r.stdout):
        die('the key: RSA with the exponent 3 (openssl genrsa -3 2048)')
    m = subprocess.run(['openssl', 'rsa', '-in', key, '-noout', '-modulus'], capture_output=True, text=True).stdout
    n = bytes.fromhex(m.strip().split('=')[1])
    if len(n) != 256:
        die('the key: RSA-2048')
    return n


def published(path):
    """{id: (ver, its file lines, all its lines)}"""
    out, pid, ver, files, rows = {}, None, 0, [], []
    for ln in open(path, encoding='utf-8').read().splitlines():
        k, _, v = ln.partition(' ')
        if k == 'id':
            pid, files, rows = v, [], []
        elif k == 'ver':
            ver = int(v)
        elif k == 'file':
            files.append(ln)
        rows.append(ln)
        if k == 'end' and pid:
            out[pid] = (ver, sorted(files), rows[:])
    return out


def versions(rows):
    """the latest and the "old" of a package's lines: [(ver, show, (major, minor), [the file lines as "ofile .."])]"""
    out = []
    for ln in rows:
        k, _, v = ln.partition(' ')
        if k == 'id' or k == 'old':
            out.append([0, '', (0, 0), []])
            if k == 'old':
                ver, show, osv = v.split(' ')
                out[-1][:3] = int(ver), show, tuple(map(int, osv.split('.')))
        elif k == 'ver' and len(out) == 1:
            out[0][0] = int(v)
        elif k == 'show' and len(out) == 1:
            out[0][1] = v
        elif k == 'os' and len(out) == 1:
            out[0][2] = tuple(map(int, v.split('.')))
        elif k in ('file', 'ofile'):
            out[-1][3].append('ofile ' + v)
    return out


def with_olds(ls, known):
    """ls (one package's lines, without "old") with the last version for each older system of known (versions())"""
    ver, _, osv, _ = versions(ls)[0]
    olds, low = [], osv
    for v, show, o, files in sorted(known, key=lambda e: -e[0]):
        if v < ver and o < low and files and not any(v == x[0] for x in olds):
            olds.append((v, show, o, files))
            low = o
    add = [ln for v, show, o, files in olds for ln in [f'old {v} {show} {o[0]}.{o[1]}'] + files]
    return ls[:-1] + add + ['end']


def write(path, data):
    """beside, then renamed: the server never shows a half"""
    if os.path.exists(path) and open(path, 'rb').read() == data:
        return
    with open(path + '.part', 'wb') as f:
        f.write(data)
    os.replace(path + '.part', path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('packages', nargs='?')
    ap.add_argument('out', nargs='?')
    ap.add_argument('--key')
    ap.add_argument('--serial', type=int)
    ap.add_argument('--pub')
    ap.add_argument('--icon')
    ap.add_argument('--root')
    ap.add_argument('--prev')
    ap.add_argument('--only')
    ap.add_argument('--hist', action='append', default=[])
    ap.add_argument('--os-changes')
    ap.add_argument('--image', action='store_true')
    ap.add_argument('--outside', action='store_true')
    ap.add_argument('--without', action='append', default=[])
    a = ap.parse_args()
    if a.icon:
        d = icon4444(a.icon)
        print('/* the system\'s icon in the catalogue, 32 x 32 and 48 x 48 ARGB4444 (tools/mkcatalog.py --icon) */\nstatic const unsigned char SYS_ICON[] = {')
        for k in range(0, len(d), 32):
            print('\t' + ' '.join(f'{b},' for b in d[k:k + 32]))
        print('};')
        return
    if a.pub:
        n = modulus(a.pub)
        print('/* the public key of the catalogue (tools/mkcatalog.py --pub): RSA-2048, the exponent 3 */')
        print('static const unsigned char CAT_KEY[256] = {')
        for k in range(0, 256, 16):
            print('\t' + ' '.join(f'0x{b:02X},' for b in n[k:k + 16]))
        print('};')
        return
    if a.image:
        for d in sorted(os.listdir(a.packages)):
            p = os.path.join(a.packages, d, 'package.txt')
            if os.path.exists(p) and d not in a.without:
                f = fields(os.path.join(a.packages, d))
                if a.outside or 'outside' not in f:
                    print(d, f['ver'], f['show'])
        return
    if not (a.packages and a.out and a.key):
        ap.error('packages, out and --key')
    modulus(a.key)
    serial = int(time.time()) // 60 if a.serial is None else a.serial
    ids = sorted(d for d in os.listdir(a.packages) if os.path.exists(os.path.join(a.packages, d, 'package.txt')))
    if not 1 <= len(ids) <= MAX_PKGS:
        die(f'{len(ids)} packages')
    if 'malvina' in ids:
        die('malvina: the id of the system\'s own row (tools/mksystem.py)')
    lines, icons, blobs, places = [], b'', {}, {}
    prev = published(a.prev) if a.prev else {}
    hist = [published(h) for h in a.hist]
    only = set(a.only.split(',')) if a.only else {d for d in ids if d not in prev or 'outside' not in fields(os.path.join(a.packages, d))}
    if a.only and not a.prev or only - set(ids):
        die(f'--only: {"it needs --prev" if not a.prev else "no package " + ", ".join(sorted(only - set(ids)))}')
    for pid in ids:
        ls, ic, bl = package(os.path.join(a.packages, pid), pid, a.root, pid in only)
        ver, files = int(ls[1].split()[1]), sorted(ln for ln in ls if ln.startswith('file '))
        if pid not in only:
            if pid not in prev or ver != prev[pid][0]:
                die(f'{pid}: not in --only, but its version {ver} is not the published one')
            news = [ln for ln in ls if ln.startswith(('news ', 'news.'))]
            ls, bl = prev[pid][2][:], {}                  # its files are on the server
            if news and not any(ln.startswith('news ') for ln in ls):      # О69: left out for want of room once: back
                at = next(i for i, ln in enumerate(ls) if ln.startswith(('file ', 'end')))
                ls[at:at] = news
        elif pid in prev and (ver < prev[pid][0] or (ver == prev[pid][0] and files != prev[pid][1])):
            die(f'{pid}: not as published, its version must be over {prev[pid][0]}')
        ls = [ln for ln in ls if not ln.startswith(('old ', 'ofile '))]   # О34: made again from what was published
        ls = with_olds(ls, [e for h in [prev] + hist if pid in h for e in versions(h[pid][2])])
        for ln in ls:
            if ln.startswith('file '):
                p = ln.split(' ', 3)[3].lower()
                if p in places:
                    die(f'{pid} and {places[p]}: both have {p}')
                places[p] = pid
        lines += ls
        icons += ic
        blobs.update(bl)
    h = hashlib.sha256(icons).hexdigest()
    blobs[h] = icons
    top = []
    if a.os_changes:                                        # О34: the system's releases
        cdata, _ = history(a.os_changes)
        ch = hashlib.sha256(cdata).hexdigest()
        blobs[ch] = cdata
        top = [f'changes {ch} {len(cdata)}']
    def body_of():
        return '\n'.join(['malvina-catalog 1', f'serial {serial}', f'icons {h} {len(icons)}'] + top + lines + ['done', '']).encode()

    # О67: over the reader's limit: the "news" of the packages changed longest ago go (the reader shows "about" then; the same
    # text stays in their "changes"), one package after another, till it fits
    dated = []
    for pid in ids:
        chg = os.path.join(a.packages, pid, 'changes.txt')
        if os.path.exists(chg):
            dated.append((history(chg)[1][0][1], pid))
    short = []
    for _, pid in sorted(dated):
        if len(body_of()) + 349 <= MAX_TEXT:                # the line "sig": 4 + 344 + 1
            break
        at = lines.index(f'id {pid}')
        end = lines.index('end', at)
        had = [ln for ln in lines[at:end] if ln.startswith('changes ')]
        if had:
            lines[at:end] = [ln for ln in lines[at:end] if not ln.startswith(('news ', 'news.'))]
            short.append(pid)
    if short:
        print('mkcatalog: over the limit: no "news" of ' + ', '.join(short))
    body = body_of()
    text = b'sig ' + base64.b64encode(sign(a.key, body)) + b'\n' + body
    if len(text) > MAX_TEXT:
        die(f'{len(text)} bytes, {MAX_TEXT} at most')
    os.makedirs(os.path.join(a.out, 'files'), exist_ok=True)
    for k, d in blobs.items():
        write(os.path.join(a.out, 'files', k), d)
    write(os.path.join(a.out, 'catalog.txt'), text)       # last: its files are there
    print(f'mkcatalog: serial {serial}, {len(ids)} packages, {len(blobs)} files, {sum(map(len, blobs.values()))} bytes')


if __name__ == '__main__':
    main()
