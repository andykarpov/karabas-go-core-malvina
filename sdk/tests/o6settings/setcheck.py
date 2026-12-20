#!/usr/bin/env python3
"""О6.3 o6settings: the frames of Settings.mvx drawn again here and compared pixel by pixel. The window's elements
from the program's ui as the run dumped it (UISHOT / UIEL ... lines: __mv_ui_find + __mv_ui_dump), drawn as
o6uicheck.py draws them (the side list's icons: sicons.h); then what the program draws itself over ui: the page's title
(13 bold at 190, 30), on «О системе» the logo 48 at 190, 54 and "Malvina x.y" (18 bold at 254, 76).
  setcheck.py <frames dir> <run output> <look.h> <sicons.h> <fonts dir>"""
import os
import re
import sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'o6ui'))
sys.path.insert(0, os.path.join(HERE, '..', 'o4ui'))
sys.path.insert(0, os.path.join(HERE, '..', 'o4font'))
sys.path.insert(0, os.path.join(HERE, '..', 'o4desk'))
import o6uicheck as U6  # noqa: E402
import uicheck as UC  # noqa: E402
from mvfdraw import font  # noqa: E402

TABS = 7
PX, PY = 190, 50
TITLES = ['Язык и клавиатура', 'Дата и время', 'Звук', 'Сеть', 'Автозапуск', 'О системе', 'Вид']   # the pages' tabs (Звук: with snd only, О7.4; Сеть: Н1.5)
TITLES_EN = ['Language & keyboard', 'Date and time', 'Sound', 'Network', 'Startup', 'About', 'Appearance']   # s7: started again after English was chosen
TEXT = 0xFF1E2228


def sicons(path):
    s = open(path).read()
    m = re.search(r'sicon16\[\d+\]\[16 \* 16\] = \{(.*?)\n\};', s, re.S)
    ic16 = [np.array([int(v, 16) for v in re.findall(r'0x([0-9A-F]{4})', row)], np.int32).reshape(16, 16)
            for row in re.findall(r'\{ (.*?) \}', m.group(1))]
    m = re.search(r'slogo48\[48 \* 48\] = \{(.*?)\n\};', s, re.S)
    logo = np.array([int(v, 16) for v in re.findall(r'0x([0-9A-F]{4})', m.group(1))], np.int32).reshape(48, 48)
    return ic16, logo


def nicon(path):
    """the page «Сеть»'s 16 (nicons.h [0], Н1.5): the side list's square 4"""
    s = open(path).read()
    m = re.search(r'nicon16\[\d+\]\[16 \* 16\] = \{(.*?)\n\};', s, re.S)
    row = re.findall(r'\{ (.*?) \}', m.group(1))[0]
    return np.array([int(v, 16) for v in re.findall(r'0x([0-9A-F]{4})', row)], np.int32).reshape(16, 16)


def aicon(path):
    """the page «Автозапуск»'s 16 (aicon.h, О26): the square 5; «Вид»'s (vicon.h, О27): 6"""
    return np.array([int(v, 16) for v in re.findall(r'0x([0-9A-F]{4})', open(path).read())], np.int32).reshape(16, 16)


def rgb(c):
    return ((c >> 16) & 255, (c >> 8) & 255, c & 255)


LABEL, BUTTON, CHECK, DROP, FIELD, NUMBER, OFF = 1, 2, 4, 9, 3, 13, 0x10


def facts(sh):
    """what the test says the page shows (SETSHOT's state), from the dump: the errors' texts"""
    st, els, out = sh['state'], [e for e in sh['els'] if e.shown], []
    if st[0] == 'kbd':
        ch = [e for e in els if e.kind == CHECK]
        if not ch or not (ch[0].flags & OFF) or ch[0].value != 1:
            out.append('EN not a grey tick')
        elif ch[0].text.decode() != 'EN — английская (US)':   # О6.3: the built-in EN's title from the catalog
            out.append('EN titled %r' % ch[0].text.decode())
    if st[0] == 'time':
        d, m, y, hh, mm = map(int, st[1:6])
        num = sorted((e.y, e.x, e.value) for e in els if e.kind == NUMBER)
        got = [v for _, _, v in num]
        mon = [e.value for e in els if e.kind == DROP and e.y == PY]
        if got != [d, y, hh, mm] or mon != [m]:
            out.append('the date / time %s %s, want %s %s' % (got, mon, [d, y, hh, mm], [m]))
        # Н1.6 (n16-time.png): the zone always a list (the network's time is UTC); a local clock: the note under it
        zd = [e for e in els if e.kind == DROP and e.y == PY + 154]
        zn = [e for e in els if e.kind == LABEL and e.y == PY + 184 and e.text.decode().startswith('часам платы не нужен')]
        if len(zd) != 1:
            out.append('not the zone list')
        elif 'utc' in st:
            if zn or not zd[0].rows[zd[0].value].decode().startswith('UTC+3 — Москва, Стамбул'):
                out.append('UTC: not the zone list on UTC+3 — Москва, Стамбул (no note)')
        elif len(zn) != 1:
            out.append('local: not the note under the zone')
        # no net in this kernel's settings: the button grey, «нет сети»
        nb = [e for e in els if e.kind == BUTTON and e.text.decode() == 'Взять время']
        ns = [e for e in els if e.kind == LABEL and e.y == PY + 72 and e.x == PX + 300]
        if len(nb) != 1 or not (nb[0].flags & OFF) or len(ns) != 1 or not ns[0].text.decode().startswith('нет сети'):
            out.append('no network: not a grey «Взять время» and «нет сети»')
    return out


def main():
    fdir_frames, run, lh, sih, fdir = sys.argv[1:6]
    C, MK = UC.look_h(lh)
    F = {'r13': font(fdir, 'MalvinaSans', 'Regular', 13), 'b13': font(fdir, 'MalvinaSans', 'Bold', 13),
         'r12': font(fdir, 'MalvinaSans', 'Regular', 12), 'r11': font(fdir, 'MalvinaSans', 'Regular', 11),
         'b11': font(fdir, 'MalvinaSans', 'Bold', 11), 'b18': font(fdir, 'MalvinaSans', 'Bold', 18)}
    ic16, logo = sicons(sih)
    ic16 = ic16 + [nicon(sih.replace('sicons.h', 'nicons.h')), aicon(sih.replace('sicons.h', 'aicon.h')), aicon(sih.replace('sicons.h', 'vicon.h'))]
    shots, cur = [], None
    for ln in open(run, encoding='utf-8', errors='replace').read().split('\n'):
        p = ln.split()
        if not p:
            continue
        if p[0] == 'UISHOT':
            cur = {'name': p[1], 'at': tuple(map(int, p[2:6])), 'els': [], 'ext': {}}
        elif cur is None:
            continue
        elif p[0] == 'UIEL':
            cur['els'].append(UC.El(p))
        elif p[0] == 'UIX':
            cur['ext'][int(p[1])] = {'isz': int(p[2]), 'cols': [], 'rows': []}
        elif p[0] == 'UIR':
            h = lambda v: b'' if v == '-' else bytes.fromhex(v)
            cur['ext'][int(p[1])]['rows'].append((h(p[5]), int(p[3]), int(p[4]), h(p[6])))
        elif p[0] == 'UISET':
            cur['focus'], cur['active'] = int(p[1]), int(p[2])
        elif p[0] == 'SETSHOT':
            cur['version'], cur['state'] = int(p[2]), p[3:]
        elif p[0] == 'EMU' and p[1:3] == ['SHOTS', '1']:
            shots.append(cur)
            cur = None
    if len(shots) < 6:
        print('setcheck: %d shots' % len(shots))
        sys.exit(1)
    bad = 0
    pages = []
    for sh in shots:
        x, y, w, h = sh['at']
        S = UC.Surf(w, h)
        S.rect(0, 0, w, h, C['PAGE'])
        els = [e for e in sh['els'] if e.kind != TABS]   # the pages' tabs: off the window (x -2000), not drawn
        UC.draw(S, C, MK, F['r13'], F['b13'], els, sh['focus'], sh['active'], -1, w, h)
        U6.draw_into(S, C, MK, F, sh['els'], sh['ext'], sh['focus'], sh['active'], icon=lambda n, k: ic16[k])
        page = [e.value for e in sh['els'] if e.kind == TABS][0]
        pages.append(page)
        S.set_clip(None)
        S.text(F['b13'], PX, 30, (TITLES_EN if sh['name'] == 's7' else TITLES)[page].encode(), C['TEXT'])
        if page == 5:
            U6.blend(S, logo, PX, PY + 4)
            S.text(F['b18'], PX + 64, PY + 26, (('Malvina %d.%d' % (sh['version'] >> 8 & 255, sh['version'] & 255)) + ('.%d' % (sh['version'] >> 16) if sh['version'] >> 16 else '')).encode(),
                   C['TEXT'])
        for f in facts(sh):
            print('setcheck: %s: %s' % (sh['name'], f))
            bad += 1
        bad += UC.compare(fdir_frames, sh['name'], x, y, S, 'settings')
    s7 = [k for k, sh in enumerate(shots) if sh['name'] == 's7']
    if not s7 or pages[s7[0]] != 5:
        print('setcheck: s7 (Settings.mvx about): not О системе (pages %s)' % pages)
        bad += 1
    if bad:
        sys.exit(1)
    print('setcheck: %d frames (pages %s: the side list with its icons, drops, number fields, radios, checks, the zone '
          'field grey or the list; the title, the logo) the same as drawn here, pixel by pixel' % (len(shots), pages))


if __name__ == '__main__':
    main()
