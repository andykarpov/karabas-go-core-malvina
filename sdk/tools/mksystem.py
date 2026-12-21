#!/usr/bin/env python3
"""О31: the signed description of a system for Catalog.mvx, and its files (apps/catalog/ccore.h sysd_open reads it).
    mksystem.py <disk.img of the release> <out> --key key.pem --news news.txt [--base disk.img ...]
        -> <out>/system.txt, <out>/files/<sha256>
The system: the kernel (/Malvina.mvx, "kernel.mvx" here), the starter (/AUTORUN.MVX, "start.mvx": for an image without one) and the files of
/System and /Programs that no package has (sdk/packages/*/package.txt: those are updated by themselves), without the
settings and the lists of the image. --base: the images released before: which of the files differ from theirs; the machine
fetches only these. --news: lines "text", "ru text" and "uk text", a change each.
The text, signed as catalog.txt:
    malvina-system 1
    ver 26122500                        the release build
    show 0.11
    news ..                             news.ru ..  news.uk ..
    file <sha256> <bytes> <place>       the places as under /disk; the first two: kernel.mvx, start.mvx
    base <ver> <n> <n> ..               of an image with this version: the files (from 0) that are not the same there
    done"""
import argparse
import base64
import hashlib
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mkcatalog as mc

SDK = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
MAX_FILES, MAX_TEXT, MAX_NEWS = 200, 40 * 1024, 2
NOT = ('system/settings/', 'system/packages.txt', 'system/version.txt', 'system/esp32.net', 'system/boot.mvp')     # Boot.mvp: the boot ROM reads the image's
ENV = dict(os.environ, MTOOLS_SKIP_CHECK='1')


def die(s):
    sys.exit('mksystem: ' + s)


def tool(*a, ok=False):
    r = subprocess.run(a, env=ENV, capture_output=True)
    if r.returncode and not ok:
        die(f'{" ".join(a)}: {r.stderr.decode(errors="replace").strip()}')
    return r.stdout


def packaged():
    """the places of the packages' files, small letters"""
    out, d = set(), os.path.join(SDK, 'packages')
    for p in os.listdir(d):
        f = os.path.join(d, p, 'package.txt')
        if os.path.exists(f):
            out |= {ln.split(' ', 2)[2].strip().lower() for ln in open(f, encoding='utf-8') if ln.startswith('file ')}
    return out


def names(img):
    root = [ln[3:] for ln in tool('mdir', '-b', '-i', img, '::').decode().splitlines()]
    out = []
    for d in ('Programs', 'System'):
        if d + '/' in root:
            out += [ln[3:] for ln in tool('mdir', '-s', '-b', '-i', img, '::' + d).decode().splitlines() if not ln.endswith('/')]
    return root, out


def system(img):
    """-> (the release build, {place: bytes})"""
    root, all_ = names(img)
    starter = 'Malvina.mvx' in root
    kernel = tool('mtype', '-i', img, '::Malvina.mvx' if starter else '::AUTORUN.MVX')
    i = kernel.find(b'MVRB')
    ver = int.from_bytes(kernel[i + 4:i + 8], 'big') if i >= 0 else 0
    mine = packaged()
    f = {'kernel.mvx': kernel}
    if starter:
        f['start.mvx'] = tool('mtype', '-i', img, '::AUTORUN.MVX')
    for p in sorted(all_):
        if p.lower() not in mine and not p.lower().startswith(NOT):
            f[p] = tool('mtype', '-i', img, '::' + p)
    return ver, f


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('image')
    ap.add_argument('out')
    ap.add_argument('--key', required=True)
    ap.add_argument('--news', required=True)
    ap.add_argument('--base', nargs='*', default=[])
    a = ap.parse_args()
    mc.modulus(a.key)
    ver, files = system(a.image)
    if not ver:
        die(f'{a.image}: a test build, no release number in the kernel')
    if 'start.mvx' not in files:
        die(f'{a.image}: no starter (/Malvina.mvx)')
    text = tool('mtype', '-i', a.image, '::System/version.txt').decode()
    show = re.search(r'^show (\S{1,11})$', text, re.M)
    if not show or not re.search(rf'^ver {ver}$', text, re.M):
        die('System/version.txt is not of this kernel')
    out = ['malvina-system 1', f'ver {ver}', f'show {show[1]}']
    en, ru, uk = [], [], []
    for ln in open(a.news, encoding='utf-8').read().splitlines():
        if ln.strip():
            (ru if ln.startswith('ru ') else uk if ln.startswith('uk ') else en).append(ln[3:] if ln[:3] in ('ru ', 'uk ') else ln)
    if not 1 <= len(en) <= MAX_NEWS or len(ru) != len(en) or len(uk) not in (0, len(en)) or any(len(s.encode()) > 159 for s in en + ru + uk):
        die(f'--news: 1..{MAX_NEWS} lines of 159 bytes at most, each in English and Russian, Ukrainian for all or none')
    out += [f'news {s}' for s in en] + [f'news.ru {s}' for s in ru] + [f'news.uk {s}' for s in uk]
    places = list(files)
    if len(places) > MAX_FILES:
        die(f'{len(places)} files, {MAX_FILES} at most')
    for p in places:
        if len(p.encode()) > 80 or not files[p]:
            die(f'{p}: a long name or an empty file')
        out.append(f'file {hashlib.sha256(files[p]).hexdigest()} {len(files[p])} {p}')
    seen = set()
    for img in a.base:
        bver, old = system(img)
        if not bver or bver >= ver or bver in seen:
            die(f'{img}: its release {bver}')
        seen.add(bver)
        diff = [k for k, p in enumerate(places) if p != 'start.mvx' and old.get(p) != files[p]]
        out.append(f'base {bver} ' + ' '.join(map(str, diff)))
        print(f'mksystem: from {bver}: {len(diff)} files, {sum(len(files[places[k]]) for k in diff)} bytes: ' + ' '.join(places[k] for k in diff[:12]) + (' ..' if len(diff) > 12 else ''))
    body = '\n'.join(out + ['done', '']).encode()
    text = b'sig ' + base64.b64encode(mc.sign(a.key, body)) + b'\n' + body
    if len(text) > MAX_TEXT:
        die(f'{len(text)} bytes, {MAX_TEXT} at most')
    os.makedirs(os.path.join(a.out, 'files'), exist_ok=True)
    for d in files.values():
        mc.write(os.path.join(a.out, 'files', hashlib.sha256(d).hexdigest()), d)
    mc.write(os.path.join(a.out, 'system.txt'), text)      # last: its files are there
    print(f'mksystem: {show[1]} ({ver}): {len(places)} files, {sum(map(len, files.values()))} bytes, the text {len(text)}')


if __name__ == '__main__':
    main()
