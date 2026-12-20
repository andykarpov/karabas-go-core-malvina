#!/usr/bin/env python3
"""О8 sketch o8-boot.png for approval: the boot screen and the desktop's wallpaper after the idea
docs/sketches/ideas/boot-gpt.png (the user, 2026-12-09: the portrait of Malvina as in the idea; the flower variant kept;
the waves closer to the idea: see-through glowing bands of thin lines).
    A: the boot screen with the portrait     B: the same with the flower (the top bar's logo)
    C: the desktop with the wallpaper        D: the same with a window
The ground is a vertical gradient, the waves are bands of thin strands blended over it; all of it, the portrait
over it included, is rendered in float and put to RGB565 with the blitter's 4x4 ordered dither (as a picture made
offline, or by the CPU at start, would be), so no RGB565 banding. The portrait is cut out of the idea by a flood fill
of its background from the crop's border.
    python3 docs/sketches/o8_boot.py  ->  docs/sketches/o8-boot.png"""
import math
import os
import sys
import numpy as np
from PIL import Image, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import o4_frame as FR    # noqa: E402
import o4_desk as DK     # noqa: E402
import o4_toolkit as TK  # noqa: E402
import o6_desk as O      # noqa: E402

W, H = 800, 600
BAYER = np.array(DK.BAYER)
G_TOP, G_BOT = (14, 30, 58), (8, 17, 38)                  # the ground of the idea: deep blue, darker down
BLUE, VIOLET = (62, 118, 220), (176, 128, 236)            # the waves: blue on the left, violet on the right
IDEA = os.path.join(HERE, 'ideas', 'boot-gpt.png')


def to565(v):
    """v: float RGB (H, W, 3) -> the blitter's dithered RGB565, back to 8 bits"""
    h, w = v.shape[:2]
    d = BAYER[np.ix_(np.arange(h) & 3, np.arange(w) & 3)]
    out = np.empty(v.shape, np.int32)
    for k, (sh, bits) in enumerate(((3, 5), (2, 6), (3, 5))):
        q = np.minimum(255, np.maximum(0, v[..., k]).astype(np.int32) + ((d << sh) >> 4)) >> sh
        out[..., k] = (q << sh) | (q >> (2 * bits - 8))
    return out


def ground():
    t = np.linspace(0, 1, H)[:, None, None]
    v = np.array(G_TOP)[None, None, :] * (1 - t) + np.array(G_BOT)[None, None, :] * t
    v = np.repeat(v, W, axis=1).astype(float)
    yy, xx = np.mgrid[0:H, 0:W]                                     # a faint glow in the upper right, as in the idea
    g = np.exp(-(((xx - 700) / 420.0) ** 2 + ((yy - 120) / 300.0) ** 2))
    return v + g[..., None] * np.array([6, 14, 26])


def smooth(y, r=90):
    """a wide Gaussian over the curve (the user: the waves less angular); the ends extended straight"""
    k = np.exp(-0.5 * (np.arange(-3 * r, 3 * r + 1) / r) ** 2)
    k /= k.sum()
    p = np.concatenate([2 * y[0] - y[3 * r:0:-1], y, 2 * y[-1] - y[-2:-3 * r - 2:-1]])
    return np.convolve(p, k, mode='valid')


def spline(pts, xs):
    """Catmull-Rom through the points (x, y), smoothed"""
    px = [p[0] for p in pts]
    py = [pts[0][1]] + [p[1] for p in pts] + [pts[-1][1]]
    out = np.empty(len(xs))
    for n, x in enumerate(xs):
        i = max(0, min(len(px) - 2, np.searchsorted(px, x) - 1))
        t = (x - px[i]) / (px[i + 1] - px[i])
        p0, p1, p2, p3 = py[i], py[i + 1], py[i + 2], py[i + 3]
        out[n] = 0.5 * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (3 * p1 - p0 - 3 * p2 + p3) * t ** 3)
    return smooth(out)


# the bands, back to front: (the middle line's points, the thickness at the left and at the right, strands, strength)
BANDS = [
    ([(0, 230), (220, 270), (430, 350), (640, 300), (800, 190)], 70, 150, 10, 0.45),
    ([(0, 262), (240, 310), (420, 392), (620, 352), (800, 250)], 40, 120, 16, 1.0),
    ([(0, 330), (260, 360), (470, 420), (660, 400), (800, 330)], 30, 60, 8, 0.5),
]


def waves(v, dy=0, scale=1.0):
    xs = np.arange(W)
    col = np.array([[BLUE[k] + (VIOLET[k] - BLUE[k]) * (x / W) ** 2.2 for k in range(3)] for x in xs])
    for pts, t0, t1, ns, s in BANDS:
        mid = spline(pts, xs) * scale + dy
        th = (t0 + (t1 - t0) * (xs / W) ** 1.5) * scale
        top = mid - th / 2
        for x in xs:                                                  # the glow: brightest at the top, fading down
            y0 = int(top[x])
            n = int(th[x] * 1.6)
            j = np.arange(n)
            a = 0.42 * s * s * np.exp(-j / (0.40 * th[x]))
            ys = y0 + j
            ok = (ys >= 0) & (ys < H)
            v[ys[ok], x] = v[ys[ok], x] * (1 - a[ok, None]) + col[x] * a[ok, None]
        for k in range(ns):                                           # thin strands, spread over the band
            f = k / max(1, ns - 1)
            sy = top + th * f + 10 * scale * np.sin(xs / W * 2 * math.pi * 0.6 + 2.7 * f) * f
            a = s * (0.45 if k == 0 else 0.12 + 0.10 * (1 - f))
            c = col + (255 - col) * (0.35 if k == 0 else 0.1)
            for x in xs:
                y = sy[x]
                yi, fr = int(y), y - int(y)
                for yy, w in ((yi, 1 - fr), (yi + 1, fr)):
                    if 0 <= yy < H:
                        v[yy, x] = v[yy, x] * (1 - a * w) + c[x] * a * w
    return v


_por = None


def portrait():
    """the idea's portrait, cut out: (RGB float, alpha float), at the idea's scale"""
    global _por
    if _por is None:
        a = np.asarray(Image.open(IDEA).convert('RGB')).astype(float)[150:518, 500:880]
        h, w = a.shape[:2]
        bg = np.empty_like(a)
        L, R = a[:, :8].mean(1), a[:, -8:].mean(1)                # the background: the crop's sides, across
        for x in range(w):
            bg[:, x] = L + (R - L) * (x / (w - 1))
        dist = np.sqrt(((a - bg) ** 2).sum(-1))
        low = dist < 14
        bgm = np.zeros((h, w), bool)                              # flood fill of the background from the border
        stack = [(y, x) for y in range(h) for x in (0, w - 1)] + [(0, x) for x in range(w)]
        while stack:
            y, x = stack.pop()
            if 0 <= y < h and 0 <= x < w and low[y, x] and not bgm[y, x]:
                bgm[y, x] = True
                stack += [(y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)]
        al = (~bgm).astype(float)
        al[-1, :] = 0
        p = np.pad(al, 1, mode='edge')                            # a soft edge
        al = sum(p[j:j + h, i:i + w] for j in range(3) for i in range(3)) / 9
        _por = (a, al)
    return _por


def put_portrait(v, cx, y, n):
    a, al = portrait()
    h, w = al.shape
    nw, nh = int(w * n / h), n
    rgb = np.asarray(Image.fromarray(a.astype(np.uint8)).resize((nw, nh), Image.LANCZOS)).astype(float)
    m = np.asarray(Image.fromarray((al * 255).astype(np.uint8)).resize((nw, nh), Image.LANCZOS)).astype(float) / 255
    x = cx - nw // 2
    v[y:y + nh, x:x + nw] = v[y:y + nh, x:x + nw] * (1 - m[..., None]) + rgb * m[..., None]


def spaced(b, ttf, px, y, s, col, gap=3):
    ws = [FR.width(ttf, px, ch) for ch in s]
    x = W // 2 - (sum(ws) + gap * (len(s) - 1)) // 2
    for ch, w in zip(s, ws):
        FR.text(b, ttf, px, x, y, ch, col)
        x += w + gap


def bar(b, x, y, w, part):
    """the progress bar of the idea: a dark track with a thin light edge, the filled part blue -> light blue"""
    TK.rect(b, x + 1, y, w - 2, 8, BAR_EDGE)
    TK.rect(b, x, y + 1, w, 6, BAR_EDGE)
    TK.rect(b, x + 1, y + 1, w - 2, 6, BAR_TRACK)
    f = int(w * part)
    for i in range(1, f):
        t = i / max(1, w - 1)
        c = tuple(int(BAR_L[k] + (BAR_R[k] - BAR_L[k]) * t) for k in range(3))
        e = i in (1, f - 1)
        TK.rect(b, x + i, y + (2 if e else 1), 1, 4 if e else 6, c)


BAR = (200, 470, 400)                                     # the progress bar: x, y, w (8 high)
STEP_Y, STEP_COL = 504, (150, 164, 196)                   # the step's text: its line's top, its colour
BAR_EDGE, BAR_TRACK, BAR_L, BAR_R = (40, 54, 84), (22, 32, 56), (92, 140, 240), (76, 176, 244)


def boot(kind, live=True):
    """live: with the bar and a step (the sketch); else the picture of the file (the ROM and wm draw them)"""
    v = waves(ground(), dy=40)
    if kind == 'portrait':
        put_portrait(v, W // 2, 80, 200)
    b = to565(v)
    ty = 330
    if kind == 'flower':
        FR.put(b, DK.small(DK.icon('logo'), 96), W // 2 - 48, 170)
    tw = FR.width(FR.REG, 56, 'Malvina ') + FR.width(FR.REG, 56, 'OS')
    x = W // 2 - tw // 2
    FR.text(b, FR.REG, 56, x, ty, 'Malvina ', (236, 240, 248))
    FR.text(b, FR.REG, 56, x + FR.width(FR.REG, 56, 'Malvina '), ty, 'OS', (110, 160, 240))
    spaced(b, FR.REG, 13, ty + 34, 'МЕЧТАЙ  ·  ТВОРИ  ·  ИССЛЕДУЙ', (150, 164, 196), gap=2)
    if live:
        bar(b, *BAR, 0.4)
        t = 'Файловая система…'
        FR.text(b, FR.REG, 14, W // 2 - FR.width(FR.REG, 14, t) // 2, STEP_Y, t, STEP_COL)
    return b


def wallpaper():
    return to565(waves(ground(), dy=110, scale=1.1))


def desktop(window):
    b = wallpaper()
    O.topbar(b, 'Файлы' if window else '', ('Файл', 'Правка', 'Вид', 'Справка') if window else ())
    DK.desk_icon(b, 'disk', W - 44, 40, 'Диск')
    if window:
        O.win(b, 90, 90, 520, 330, 'Файлы — /disk', True)
    O.dock(b, ['files', 'term', 'settings'], ['files'] if window else [])
    return b


def main():
    cells = [('A: экран загрузки с портретом Мальвины (из образца)', boot('portrait')),
             ('B: то же с цветком (значок Malvina из строки сверху)', boot('flower')),
             ('C: рабочий стол с обоями (те же волны ниже, без портрета и текста)', desktop(False)),
             ('D: то же с окном', desktop(True))]
    O.sheet('О8: экран загрузки и обои (по образцу ideas/boot-gpt.png)', cells,
            ['Волны — полупрозрачные светящиеся полосы из тонких линий, синие слева → сиреневые справа; фон — тёмно-синий градиент со слабым свечением справа вверху.',
             'Всё в RGB565 с дизерингом 4×4, как у блиттера: полос от градиентов нет. Портрет вырезан из образца и впечатан в фон заранее (прямоугольник COPY).',
             'Полоса хода — настоящие шаги старта: чтение системы с диска (загрузчик ПЗУ), потом шаги ядра (файловая система, звук, окна, шрифты, рабочий стол).',
             'Название — Liberation Sans 56 (новый размер шрифта); девиз по-русски.'],
            'o8-boot.png')


ROM_TEXTS = [('BOOT_S_ESC', 'Esc — menu,  F8 — safe mode'), ('BOOT_S_LOAD', 'Loading the system…'), ('BOOT_S_SAFE', 'Safe mode…'),   # the boot ROM's steps (О15.7: en,
             ('BOOT_S_ESC_RU', 'Esc — меню,  F8 — безопасный режим'), ('BOOT_S_LOAD_RU', 'Загрузка системы…'), ('BOOT_S_SAFE_RU', 'Безопасный режим…')]     # ru when locale.cfg says lang = ru)


def emit(out):
    """--mvp DIR: the pictures of the OS (Boot.mvp, Boot-flower.mvp, Wallpaper.mvp) and bootlook.h (the bar and the
    step, drawn by the ROM and wm over the picture); committed, so the files do not change with the host FreeType"""
    sys.path.insert(0, os.path.join(HERE, '..', '..', 'sdk', 'tools'))
    import mvp
    for name, b in (('Boot.mvp', boot('portrait', False)), ('Boot-flower.mvp', boot('flower', False)),
                    ('Wallpaper.mvp', wallpaper())):
        open(os.path.join(out, name), 'wb').write(mvp.pack(mvp.rgb565(b.clip(0, 255))))
    emit_rom(out)


def emit_rom(out):
    """--rom DIR: only bootlook.h and bootfont.c (the pictures stay as committed)"""
    c = lambda t: '0xFF%02X%02X%02Xu' % t
    with open(os.path.join(out, 'bootlook.h'), 'w') as f:
        f.write('/* the boot screen\'s bar and step (sketch o8-boot.png, approved 2026-12-09); generated by\n'
                ' * docs/sketches/o8_boot.py --mvp sdk/os/pics: do not edit */\n')
        f.write('#define BOOT_BAR_X %d\n#define BOOT_BAR_Y %d\n#define BOOT_BAR_W %d\n#define BOOT_BAR_H 8\n' % BAR)
        f.write('#define BOOT_GROUND_TOP %s   /* the ground: shown at once, the picture over it when read */\n'
                '#define BOOT_GROUND_BOT %s\n' % (c(G_TOP), c(G_BOT)))
        f.write('#define BOOT_BAR_EDGE %s\n#define BOOT_BAR_TRACK %s\n#define BOOT_BAR_L %s\n#define BOOT_BAR_R %s\n'
                % (c(BAR_EDGE), c(BAR_TRACK), c(BAR_L), c(BAR_R)))
        asc = ImageFont.truetype(FR.REG, 14).getmetrics()[0]
        f.write('#define BOOT_STEP_Y %d     /* the step\'s baseline; its top for mv_text: */\n#define BOOT_STEP_TOP %d\n'
                '#define BOOT_STEP_COL %s\n' % (STEP_Y, STEP_Y - asc, c(STEP_COL)))
        f.write('#define BOOT_STRIP_Y %d   /* the rows under the step kept clean (below the picture) */\n#define BOOT_STRIP_H %d\n'
                % (STEP_Y - asc - 2, 24))
        for k, t in ROM_TEXTS:
            f.write('#define %s "%s"   /* %s */\n' % (k, ''.join('\\%03o' % b if b > 126 else chr(b) for b in t.encode()), t))
    import subprocess
    subprocess.run([sys.executable, os.path.join(HERE, '..', '..', 'src', 'tools', 'mkfont.py'), FR.REG, '14', 'boot_font',
                    os.path.join(out, 'bootfont.c'), '--chars', ''.join(t for _, t in ROM_TEXTS)], check=True)


if __name__ == '__main__':
    if sys.argv[1:2] == ['--mvp']:
        emit(sys.argv[2])
    elif sys.argv[1:2] == ['--rom']:
        emit_rom(sys.argv[2])
    else:
        main()
