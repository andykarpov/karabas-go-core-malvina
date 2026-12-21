#!/usr/bin/env python3
"""О6.2 o6files: the window of Files.mvx (sketch o6-files.png A, B) against the same drawn here from the image's list
(mkimg.py) and the run's FILESHOT lines, by ../o4ui/uicheck.py (buttons, the path field, the status label) and
../o6ui/o6uicheck.py (the side list, the table, the grid), Files' icons from ficons.h:

- the side list 140 wide: ТОМА (Диск, SD2 - grey "нет карты" without a card -, RAM: "<free> свободно"), МЕСТА
  (Документы, Программы, Корзина); the row of the folder's place chosen, else its volume's;
- ← (off with nothing to go back to), ↑ (off at a volume's top), the path field with the folder;
- the table (columns Имя 0-wide, Размер 80 at the right, Изменён 130; the sorted one marked), or the grid with icons
  32; folders first, then by the column (names folded: Latin, Cyrillic, ё after е); hidden ones (a dot, the
  attribute) only with Ctrl+H; sizes Б / КБ (up) / МБ with a decimal comma; times dd.mm.yyyy hh:mm;
- the status label: "N объектов[, выделен 1 (size) | , выделена папка] · свободно F из T", the rule above it.

  filescheck.py <frames dir> <run output> <list> <look.h> <ficons.h> <fonts dir>"""
import os
import re
import struct
import subprocess
import sys
import time
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
for d in ('o4ui', 'o4font', 'o4desk', 'o6ui'):
    sys.path.insert(0, os.path.join(HERE, '..', d))
import uicheck as UC  # noqa: E402
import o6uicheck as O6  # noqa: E402
from mvfdraw import font  # noqa: E402

CW, CH, SIDE_W = 698, 450, 140
LABEL, BUTTON, FIELD = 1, 2, 3
WIDE, TALL, BOTTOM, OFF, HIDDEN = 4, 8, 2, 16, 128
K_DIR, K_PROG, K_LUA, K_IMG, K_DOC, K_DISK, K_SD, K_RAM, K_TRASHV = range(9)
ICON_AT = 56                            # struct mvx2_header: icon
TRASH, DOCS, PROGS = '/disk/.Trash', '/disk/Documents', '/disk/Programs'


def ficons(path):
    s = open(path).read()
    out = {}
    for m in re.finditer(r'static const uint16_t ficon(\d+)\[\d+\]\[\d+ \* \d+\] = \{(.*?)\n\};', s, re.S):
        n = int(m.group(1))
        out[n] = [np.array([int(v, 16) for v in re.findall(r'0x([0-9A-F]{4})', row)], np.int32).reshape(n, n)
                  for row in re.findall(r'\{ (.*?) \}', m.group(2))]
    return out


def fold(name):
    out = []
    for ch in name:
        c = ord(ch)
        if ord('A') <= c <= ord('Z'):
            c += 32
        elif 0x410 <= c <= 0x42F:
            c += 0x20
        elif 0x400 <= c <= 0x40F:
            c += 0x50
        if c == 0x451:
            c = 0x435 * 2 + 1
        elif 0x436 <= c < 0x450:
            c = c * 2 + 2
        elif 0x430 <= c <= 0x435:
            c = c * 2
        out.append(c)
    return out


def own_icon(img, path):
    """the icon of the program path in the image, {16: pixels, 32: pixels} as Files makes them of its 48 x 48, or None"""
    d = subprocess.run(['mtype', '-i', img, '::' + path[len('/disk'):]], capture_output=True).stdout if path.startswith('/disk/') else b''
    if d[:4] != b'MVX2':
        return None
    off = struct.unpack_from('>I', d, ICON_AT)[0]
    if not off:
        return None
    p = np.frombuffer(d, '>u2', 48 * 48, off).reshape(48, 48).astype(np.int64)
    ch = [p >> 12, p >> 8 & 15, p >> 4 & 15, p & 15]

    def mean(w, table):                     # the alpha-weighted mean of the taps w, weights 9 in all; table: third()'s rounding
        rec = np.array([0] + [(32768 + k // 2) // k for k in range(1, 136)])
        a = sum(ch[0][y][:, x] * k for y, x, k in w)
        one = np.all([ch[0][y][:, x] == ch[0][w[0][0]][:, w[0][1]] for y, x, _ in w], axis=0)
        out = (a + 4) // 9 << 12
        for c, sh in ((1, 8), (2, 4), (3, 0)):
            s = sum(ch[0][y][:, x] * ch[c][y][:, x] * k for y, x, k in w)
            v = (s + a // 2) // np.maximum(a, 1)
            if table:
                plain = sum(ch[c][y][:, x] * k for y, x, k in w)
                v = np.where(one, (plain * rec[9] + 16384) >> 15, (s * rec[a] + 16384) >> 15)
            out = out | v << sh
        return np.where(a > 0, out, 0)
    t16 = np.arange(16) * 3
    i16 = mean([(t16 + j, t16 + i, 1) for j in range(3) for i in range(3)], 0)
    v = np.arange(32)
    c0 = v // 2 * 3 + (v & 1) * 2           # the tap of weight 2 (the corner's side), the middle one of weight 1
    c1 = v // 2 * 3 + 1
    i32 = mean([(c0, c0, 4), (c0, c1, 2), (c1, c0, 2), (c1, c1, 1)], 1)
    return {16: i16, 32: i32}


def kind(name, d):
    if d:
        return K_DIR
    e = name.rsplit('.', 1)[1].lower() if '.' in name else ''
    return {'mvx': K_PROG, 'lua': K_LUA, 'png': K_IMG, 'bmp': K_IMG, 'jpg': K_IMG, 'jpeg': K_IMG, 'gif': K_IMG}.get(e, K_DOC)


def size_text(v):
    if v < 1024:
        return '%d\u00a0Б' % v
    if v < 1024 * 1024:
        return '%d\u00a0КБ' % ((v + 1023) // 1024)
    unit, sh = ('МБ', 10) if v < 1 << 30 else ('ГБ', 20)
    t = ((v >> sh) * 10 + 512) >> 10
    return '%d\u00a0%s' % ((t + 5) // 10, unit) if t >= 100 else '%d,%d\u00a0%s' % (t // 10, t % 10, unit)


def date_text(t):
    if t <= 0:
        return ''
    g = time.gmtime(t)
    return '%02d.%02d.%04d %02d:%02d' % (g.tm_mday, g.tm_mon, g.tm_year, g.tm_hour, g.tm_min)


def plural(n, one, few, many):
    a, b = n % 100, n % 10
    return many if 11 <= a <= 14 else one if b == 1 else few if 2 <= b <= 4 else many


def listing(ents, path, hidden, col, down):
    """the shown entries of path: (name, dir, bytes, mtime), sorted as Files sorts"""
    rel = path[len('/disk'):].lstrip('/')
    out = []
    for p, (d, b, t, a) in ents.items():
        parent, _, name = p.rpartition('/')
        if parent != rel:
            continue
        if not hidden and (name.startswith('.') or a & 6):
            continue
        out.append((name, d, b, t))

    def key(e):
        k = e[2] if col == 1 and not e[1] else e[3] if col == 2 else 0
        return (k, fold(e[0]))
    dirs = sorted([e for e in out if e[1]], key=key, reverse=bool(down))
    files = sorted([e for e in out if not e[1]], key=key, reverse=bool(down))
    return dirs + files


def el(i, kind, flags, x, y, w, h, value=0, top=0, text=b'', hint=b'', shown=1, cur=0, anchor=0):
    p = ['UIEL'] + [str(v) for v in (i, kind, flags, x, y, w, h, shown, value, 0, 0, top, cur, anchor, 0, 0)] + ['0']
    p += [text.hex().upper() or '-', hint.hex().upper() or '-']
    return UC.El(p)


def draw(C, MK, F, IC, ents, st):
    path, icons, col, down, hidden, sel, back_on = st['path'], st['icons'], st['col'], st['down'], st['hidden'], st['sel'], st['back']
    shown = listing(ents, path, hidden, col, down)
    names = [e[0] for e in shown]
    si = names.index(sel) if sel in names else (0 if shown else -1)
    mk = st.get('mk')                       # OS-API 61 с: (the cursor, the selected rows)
    if mk:
        si = mk[0]
    vols = {0: (True, st['disk']), 1: (st['sd2'], st['sd2v']), 2: (True, st['ram'])}
    subs = []
    for k in range(3):
        there, (fr, tot) = vols[k]
        subs.append((size_text(fr) + ' свободно') if there else 'нет карты')
    side_rows = [('ТОМА', -1, 1, ''), ('Диск', K_DISK, 0, subs[0]), ('SD2', K_SD, 0 if vols[1][0] else 2, subs[1]),
                 ('RAM', K_RAM, 0, subs[2]), ('МЕСТА', -1, 1, ''), ('Документы', K_DIR, 0, ''), ('Программы', K_DIR, 0, ''),
                 ('Корзина', K_TRASHV, 0, '')]
    side_sel = -1
    for k, pl in ((7, TRASH), (5, DOCS)):   # О34: /disk/Programs opened as a folder: Диск («Программы» is the place with SD2's)
        if path.lower() == pl.lower() or path.lower().startswith(pl.lower() + '/'):
            side_sel = k
            break
    vo = ['/disk', '/sd2', '/ram'].index('/' + path.split('/')[1])
    if side_sel < 0:
        side_sel = 1 + vo
    tw, th = CW - SIDE_W - 20, CH - 72
    vis = (th - 23 - 1) // 20
    top = max(0, si - vis + 1) if not icons else 0
    root = path.count('/') == 1
    els = [el(0, O6.SIDE, TALL, 0, 0, SIDE_W, CH - 22, side_sel),
           el(1, BUTTON, 0 if back_on else OFF, SIDE_W + 10, 8, 26, 24, 3, hint='Назад (Alt+Left)'.encode()),
           el(2, BUTTON, OFF if root else 0, SIDE_W + 40, 8, 26, 24, 1, hint='Вверх (Alt+Up)'.encode()),
           el(3, FIELD, WIDE, SIDE_W + 74, 8, CW - SIDE_W - 84, 24, text=('Корзина' if path.lower() == TRASH.lower() else path).encode()),
           el(4, O6.TABLE, WIDE | TALL | O6.MULTI, SIDE_W + 10, 40, tw, th, si, top, hint='Папка пуста'.encode(), shown=0 if icons else 1),
           el(5, O6.GRID, WIDE | TALL | O6.MULTI, SIDE_W + 10, 40, tw, th, si, 0, shown=1 if icons else 0)]
    if st['hov']:                           # the pointer on the button: lit
        els[st['hov']].hover = 1
    if icons:                               # the grid's first row shown: the selection in sight (from the top)
        g_vis = max((th - 1 - 6 - 72) // 76 + 1, 1)
        for b in (0, 1):
            g_cols = max((tw - 2 - (16 if b else 0)) // 88, 1)
            if (len(shown) + g_cols - 1) // g_cols <= g_vis:
                break
        r = si // g_cols if si >= 0 else 0
        els[5].top = max(0, r - g_vis + 1)
    status = ('%d %s' % (len(shown), plural(len(shown), 'объект', 'объекта', 'объектов'))) if shown else 'пусто'
    one = mk[1][0] if mk and len(mk[1]) == 1 else None if mk else si
    if one is not None and 0 <= one < len(shown):
        status += ', выделена папка' if shown[one][1] else ', выделен 1 (%s)' % size_text(shown[one][2])
    elif mk and len(mk[1]) > 1:
        fl = [shown[k] for k in mk[1] if not shown[k][1]]
        status += (', выделено %d (%s)' % (len(mk[1]), size_text(sum(f[2] for f in fl)))) if fl else ', выделено %d' % len(mk[1])
    there, (fr, tot) = vols[vo]
    if there:
        status += ' · свободно %s из %s' % (size_text(fr), size_text(tot))
    if path.lower() == TRASH.lower() and one is not None and 0 <= one < len(shown):   # О34: where it came from (.info)
        came = {t.split('/')[-1]: f for f, t in (m.split('>') for m in st['moves'].split('|') if m) if f and t.startswith('.Trash/')}
        if shown[one][0] in came:
            d = ('/disk/' + came[shown[one][0]]).rsplit('/', 1)[0]
            status = '%s — из %s · %d %s' % (shown[one][0], d, len(shown), plural(len(shown), 'объект', 'объекта', 'объектов'))
    els.append(el(6, LABEL, BOTTOM | WIDE, 8, CH - 18, CW - 16, 16, text=status.encode()))
    own = {n: own_icon(st['img'], path + '/' + n) for n, d, *_ in shown if kind(n, d) == K_PROG}
    mine = [n for n in own if own[n]]
    rows = [(('%s\t%s\t%s' % (n, '' if d else size_text(b), date_text(t))).encode() if not icons else n.encode(), 100 + mine.index(n) if n in mine else kind(n, d), 0, b'')
            for n, d, b, t in shown]
    cols = [(0, 0, 'Имя'.encode()), (80, 1, 'Размер'.encode()), (130, 0, 'Изменён'.encode())]
    cols[col] = (cols[col][0], cols[col][1] | (4 if down else 2), cols[col][2])
    ext = {0: {'isz': 16, 'cols': [], 'rows': [(t.encode(), i, f, s.encode()) for t, i, f, s in side_rows]},
           4: {'isz': 16, 'cols': cols, 'rows': [] if icons else rows},
           5: {'isz': 32, 'cols': [], 'rows': rows if icons else []}}
    ext[5 if icons else 4]['mk'] = set(mk[1]) if mk else ({si} if si >= 0 else set())
    S = UC.Surf(CW, CH)
    focus = 5 if icons else 4
    UC.draw(S, C, MK, F['r13'], F['b13'], els, focus, 1, -1, CW, CH)
    O6.draw_into(S, C, MK, F, els, ext, focus, 1, icon=lambda n, k: own[mine[k - 100]][n] if k >= 100 else IC[n][k])
    S.rect(0, CH - 22, CW, 1, 0xFFD6DAE0)
    if st['hov']:                           # its tooltip (OS-API 61 л): under the pointer, as a cut name's
        t = ('Назад (Alt+Left)', 'Вверх (Alt+Up)')[st['hov'] - 1].encode()
        tw = UC.width(F['r12'], t) + 12
        tx, ty = st['px'] - st['x'], st['py'] + 20 - st['y']
        S.rect(tx, ty, tw, 20, C['TIP'])
        for r in ((tx + 1, ty, tw - 2, 1), (tx + 1, ty + 19, tw - 2, 1), (tx, ty + 1, 1, 18), (tx + tw - 1, ty + 1, 1, 18)):
            S.rect(*r, C['TIP_LINE'])
        S.text(F['r12'], tx + 6, ty + 14, t, C['TIP_TEXT'])
    return S


def moved(ents, spec):
    """the list after the run's moves ("from>to|…" under /disk; ">to": a folder made)"""
    e = dict(ents)
    for m in filter(None, spec.split('|')):
        a, b = m.split('>')
        if not a:
            e[b] = (True, 0, 0, 16)
            continue
        for p in [p for p in e if p == a or p.startswith(a + '/')]:
            e[b + p[len(a):]] = e.pop(p)
    return e


DW, DH = 378, 106
CANCEL, DEFAULT = 0x40, 0x20


def dialog(C, MK, F, kind, text, cur, anchor):
    """Новая папка / Переименовать (sketch o6-files-dlg.png A, B): its content"""
    els = [el(0, LABEL, 0, 16, 11, 0, 16, text=('Имя папки:' if kind == 1 else 'Новое имя:').encode()),
           el(1, FIELD, 0, 16, 34, DW - 32, 24, text=text.encode(), cur=cur, anchor=anchor),
           el(2, BUTTON, CANCEL, DW - 13 - 120 - 10 - 100, 67, 100, 26, text='Отмена'.encode()),
           el(3, BUTTON, DEFAULT, DW - 13 - 120, 67, 120, 26, text=('Создать' if kind == 1 else 'Переименовать').encode())]
    S = UC.Surf(DW, DH)
    S.rect(0, 0, DW, DH, C['PAGE'])
    UC.draw(S, C, MK, F['r13'], F['b13'], els, 1, 1, -1, DW, DH)
    return S


PW, PH = 378, 124


def progress_win(C, MK, F, what, name, fill):
    """«Копирование» (sketch o6-files.png D): what, the name (grey), the bar filled fill px of PW - 36, Отмена"""
    els = [el(0, LABEL, 0, 16, 11, PW - 32, 16, text=what.encode()),
           el(1, LABEL, OFF, 16, 31, PW - 32, 16, text=name.encode()),
           el(2, O6.PROGRESS, 0, 16, 57, PW - 32, 14, value=fill),
           el(3, BUTTON, CANCEL, PW - 16 - 100, 87, 100, 26, text='Отмена'.encode())]
    els[2].max = PW - 36
    S = UC.Surf(PW, PH)
    S.rect(0, 0, PW, PH, C['PAGE'])
    UC.draw(S, C, MK, F['r13'], F['b13'], els, -1, 1, -1, PW, PH)
    O6.draw_into(S, C, MK, F, els, {2: {'isz': 16, 'cols': [], 'rows': []}}, -1, 1)
    return S


def alert_check(C, MK, F, text, check):
    """mv_ui_alert_check, 3 buttons (sketch o6-files-over.png C): 400 x 130, the check box under 2 lines, off"""
    AW, AH = 400, 130
    els = [el(0, LABEL, 0, 56, 14, 0, 16, text=text.encode()),
           el(1, UC.CHECK, 0, 56, 65, AW - 72, 16, text=check.encode())]
    for b, (t, f) in enumerate((('Заменить', DEFAULT), ('Пропустить', 0), ('Отмена', CANCEL))):
        els.append(el(2 + b, BUTTON, f, AW - 14 - 90 - b * 100, AH - 40, 90, 26, text=t.encode()))
    S = UC.Surf(AW, AH)
    S.rect(0, 0, AW, AH, C['PAGE'])
    UC.draw(S, C, MK, F['r13'], F['b13'], els, -1, 1, -1, AW, AH)
    S.mark(MK['alert'], 16, 15, C['ALERT'])
    S.text(F['b13'], 28, 34, b'!', C['WHITE'])
    return S


def bar_fill(fdir, name, x, y):
    """the bar's filled pixels in the frame (it moves: taken from the frame, then all else compared)"""
    from PIL import Image
    im = np.asarray(Image.open(os.path.join(fdir, name + '_000.png')).convert('RGB')).astype(np.int32)
    ln = im[y + 64, x + 18:x + 18 + PW - 36]
    return int(np.sum(np.any(ln != ln[-1], axis=1))) if len(ln) else 0


def main():
    fdir_frames, run, lst, lh, fih, fdir = sys.argv[1:7]
    C, MK = UC.look_h(lh)
    IC = ficons(fih)
    F = {'r13': font(fdir, 'MalvinaSans', 'Regular', 13), 'b13': font(fdir, 'MalvinaSans', 'Bold', 13),
         'r12': font(fdir, 'MalvinaSans', 'Regular', 12), 'r11': font(fdir, 'MalvinaSans', 'Regular', 11),
         'b11': font(fdir, 'MalvinaSans', 'Bold', 11)}
    ents = {}
    for ln in open(lst, encoding='utf-8').read().split('\n'):
        if ln:
            p, d, b, t, a = ln.split('\t')
            ents[p] = (d == 'd', int(b), int(t), int(a))
    shots = []
    for ln in open(run, encoding='utf-8', errors='replace').read().split('\n'):
        p = ln.split()
        if p[:1] != ['FILESHOT']:
            continue
        h = lambda v: '' if v == '-' else bytes.fromhex(v).decode()
        shots.append({'name': p[1], 'x': int(p[2]), 'y': int(p[3]), 'path': h(p[4]), 'icons': int(p[5]), 'col': int(p[6]),
                      'down': int(p[7]), 'hidden': int(p[8]), 'sel': h(p[9]), 'back': int(p[10]), 'disk': (int(p[11]), int(p[12])),
                      'sd2': int(p[13]) == 1, 'sd2v': (int(p[14]), int(p[15])), 'ram': (int(p[16]), int(p[17])),
                      'hov': int(p[18]), 'px': int(p[19]), 'py': int(p[20]), 'moves': h(p[21]),
                      'mk': None if len(p) < 23 or p[22] == '-' else (int(p[22].split(':')[0]), [int(v) for v in p[22].split(':')[1].split(',')])})
    if len(shots) < 8:
        print('filescheck: %d FILESHOT lines' % len(shots))
        sys.exit(1)
    bad = 0
    for st in shots:
        st['img'] = os.path.join(fdir_frames, 'disk.img')
        S = draw(C, MK, F, IC, moved(ents, st['moves']), st)
        bad += UC.compare(fdir_frames, st['name'], st['x'], st['y'], S, 'files')
    dlgs = 0
    for ln in open(run, encoding='utf-8', errors='replace').read().split('\n'):
        p = ln.split()
        if p[:1] == ['DLGSHOT']:
            t = bytes.fromhex(p[5]).decode()
            bad += UC.compare(fdir_frames, p[1], int(p[2]), int(p[3]), dialog(C, MK, F, int(p[4]), t, int(p[6]), int(p[7])), 'dialog')
            dlgs += 1
    progs = 0
    for ln in open(run, encoding='utf-8', errors='replace').read().split('\n'):
        p = ln.split()
        if p[:1] == ['PROGSHOT']:
            x, y = int(p[2]), int(p[3])
            fill = bar_fill(fdir_frames, p[1], x, y)
            if not 0 < fill < PW - 36:
                print('filescheck: %s: the bar filled %d of %d' % (p[1], fill, PW - 36))
                bad += 1
            bad += UC.compare(fdir_frames, p[1], x, y, progress_win(C, MK, F, 'В /ram: 1 из 1 файла', 'big.bin', fill), 'progress')
            progs += 1
    alerts = 0
    for ln in open(run, encoding='utf-8', errors='replace').read().split('\n'):
        p = ln.split()
        if p[:1] == ['ALERTSHOT']:
            bad += UC.compare(fdir_frames, p[1], int(p[2]), int(p[3]),
                              alert_check(C, MK, F, 'В «m» уже есть «x1.txt». Заменить его?', 'Так же для остальных совпадений'), 'alert')
            alerts += 1
    if alerts < 1:
        print('filescheck: no ALERTSHOT line')
        bad += 1
    if progs < 1:
        print('filescheck: no PROGSHOT line')
        bad += 1
    if dlgs < 2:
        print('filescheck: %d DLGSHOT lines' % dlgs)
        bad += 1
    if bad:
        sys.exit(1)
    print('filescheck: the question with «Так же для остальных совпадений», «Копирование» (its bar as in the frame), 2 dialogs (a name all selected, without its extension) and %d frames of Files (/disk, a folder, by size up / down, icons, hidden files, 300 scrolled to the end, '
          'the trash not made, a card gone; ◀ ▲, a button\'s tooltip) the same as drawn here from the image\'s list, pixel by pixel' % len(shots))


if __name__ == '__main__':
    main()
