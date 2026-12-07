"""О6.3: the ru catalogs of the test images (tests/l10n/add_ru.sh) for the checkers' models: a program's name in
Russian (text 0 of its catalog, named as its file in lowercase without .mvx), as mvx2_local_name gives it."""
import os

SDK = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
CATS = {'wm': 'os/wm', 'settings': 'apps/settings', 'files': 'apps/files', 'terminal': 'apps/term', 'apps': 'apps/apps'}


def text(cat, n):
    """text n of the ru catalog cat ("terminal"), None: none"""
    d = CATS.get(cat)
    p = d and os.path.join(SDK, d, 'ru.cat')
    if not p or not os.path.exists(p):
        return None
    for ln in open(p, encoding='utf-8').read().split('\n'):
        ln = ln.strip()
        if ln and not ln.startswith('#'):
            k, _, t = ln.partition(' ')
            if k == str(n):
                return t.strip().replace('\\s', ' ')
    return None


def local_name(path, name):
    """name (bytes) in Russian for the program file path, cut at 31 bytes on a whole character"""
    b = os.path.basename(path).lower()
    if not b.endswith('.mvx'):
        return name
    t = text(b[:-4], 0)
    if not t:
        return name
    t = t.encode()
    if len(t) > 31:
        n = 31
        while n and (t[n] & 0xC0) == 0x80:
            n -= 1
        t = t[:n]
    return t
