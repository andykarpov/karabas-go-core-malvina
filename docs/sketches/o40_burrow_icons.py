#!/usr/bin/env python3
"""O40, the user 2026-12-22: Burrow's toolbar icons are rough (drawn by mv_line, no smoothing); "draw them nicely and put them
in the program as pictures". The icons are SVG (the source), rendered to 18 x 18 pictures with smoothing (rsvg-convert);
Burrow tints them by the theme. Two variants: A thin (1.5 px lines, as the system's menus), B dense (2 px, filled house).
Writes o40-burrow-icons.png."""
import math, os, subprocess, tempfile
from PIL import Image, ImageDraw, ImageFont

H = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(H, '../..')
F = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
FB = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
S = 18
LIGHT = dict(bar=(243, 244, 246), page=(255, 255, 255), box=(184, 190, 200), sep=(210, 214, 220), txt=(30, 34, 40),
             off=(160, 166, 176), sel=(220, 230, 246), dim=(96, 104, 116), goph=(90, 110, 150))
DARK = dict(bar=(33, 40, 57), page=(16, 24, 41), box=(80, 96, 122), sep=(54, 67, 88), txt=(224, 231, 242),
            off=(116, 131, 155), sel=(46, 68, 106), dim=(148, 163, 186), goph=(154, 176, 220))
STAR = (230, 168, 20)
STAR_EDGE = (184, 128, 0)


def arc_pts(cx, cy, r, a0, a1, n=24):
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cy + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


def head(x, y, ang, size):
    """a filled arrow head with its tip at x, y pointing at ang (degrees, y down)"""
    a = math.radians(ang)
    bx, by = x - size * math.cos(a), y - size * math.sin(a)
    nx, ny = -math.sin(a) * size * 0.62, math.cos(a) * size * 0.62
    return f'<path d="M{x:.2f} {y:.2f}L{bx + nx:.2f} {by + ny:.2f}L{bx - nx:.2f} {by - ny:.2f}Z" fill="#000"/>'


def reload_svg(w, r, hs):
    out = []
    for a0, a1 in ((195, 330), (15, 150)):       # two half arrows round, clockwise (the approved idea Б of o37-burrow2)
        ab = a1 - math.degrees(hs * 0.9 / r)     # the head's base on the arc
        p = arc_pts(9, 9, r, a0, ab)
        d = 'M' + 'L'.join(f'{x:.2f} {y:.2f}' for x, y in p)
        out.append(f'<path d="{d}" fill="none" stroke="#000" stroke-width="{w}" stroke-linecap="round"/>')
        bx, by = p[-1]
        ra = math.radians(ab)
        nx, ny = math.cos(ra) * hs * 0.6, math.sin(ra) * hs * 0.6     # across the arc
        tx, ty = 9 + r * math.cos(math.radians(a1)), 9 + r * math.sin(math.radians(a1))
        out.append(f'<path d="M{tx:.2f} {ty:.2f}L{bx + nx:.2f} {by + ny:.2f}L{bx - nx:.2f} {by - ny:.2f}Z" fill="#000"/>')
    return ''.join(out)


def star_d(cx, cy, ro, ri):
    pts = []
    for k in range(10):
        a = math.radians(-90 + 36 * k)
        r = ro if k % 2 == 0 else ri
        pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return 'M' + 'L'.join(f'{x:.2f} {y:.2f}' for x, y in pts) + 'Z'


def icons(v):
    w = 1.5 if v == 'A' else 2.0
    st = f'fill="none" stroke="#000" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"'
    I = {}
    if v == 'A':
        I['back'] = f'<path d="M15 9H3.5M8 4.5L3.5 9L8 13.5" {st}/>'
        I['fwd'] = f'<path d="M3 9H14.5M10 4.5L14.5 9L10 13.5" {st}/>'
        I['reload'] = reload_svg(w, 6.2, 4.2)
        I['stop'] = f'<path d="M4.5 4.5L13.5 13.5M13.5 4.5L4.5 13.5" {st}/>'
        I['home'] = f'<path d="M2.5 9.2L9 3.2L15.5 9.2M4.8 7.5V15.2H13.2V7.5M7.6 15.2V11H10.4V15.2" {st}/>'
        I['star'] = f'<path d="{star_d(9, 9.6, 7.8, 3.3)}" {st.replace(str(w), "1.3")}/>'
        I['star_on'] = f'<path d="{star_d(9, 9.6, 7.8, 3.3)}" fill="#F" stroke="#E" stroke-width="1.2" stroke-linejoin="round"/>'
    else:
        I['back'] = f'<path d="M14.5 9H4.5M8.5 4.5L4 9L8.5 13.5" {st}/>'
        I['fwd'] = f'<path d="M3.5 9H13.5M9.5 4.5L14 9L9.5 13.5" {st}/>'
        I['reload'] = reload_svg(w, 6.0, 4.8)
        I['stop'] = f'<path d="M5 5L13 13M13 5L5 13" {st}/>'
        I['home'] = ('<path d="M9 2.4L16.2 9H14V15.6H10.6V11.4H7.4V15.6H4V9H1.8Z" fill="#000"/>')
        I['star'] = f'<path d="{star_d(9, 9.7, 8.2, 3.6)}" {st.replace(str(w), "1.7")}/>'
        I['star_on'] = f'<path d="{star_d(9, 9.7, 8.2, 3.6)}" fill="#F" stroke="#E" stroke-width="1.5" stroke-linejoin="round"/>'
    return I


def render(svg_body, size=S, color=(0, 0, 0)):
    gold = 'star_on' in svg_body or '#F' in svg_body
    body = svg_body.replace('"#F"', '"#E6A814"').replace('"#E"', '"#B88000"')
    svg = f'<svg xmlns="http://www.w3.org/2000/svg" width="18" height="18" viewBox="0 0 18 18">{body}</svg>'
    with tempfile.NamedTemporaryFile(suffix='.svg', mode='w', delete=False) as f:
        f.write(svg)
    out = f.name + '.png'
    subprocess.run(['rsvg-convert', '-w', str(size), '-h', str(size), f.name, '-o', out], check=True)
    im = Image.open(out).convert('RGBA')
    os.unlink(f.name); os.unlink(out)
    if '#E6A814' in body:
        return im
    a = im.split()[3]
    c = Image.new('RGBA', im.size, color + (255,))
    c.putalpha(a)
    return c


def box(d, x, y, T, pressed=False):
    d.rectangle((x, y, x + 27, y + 25), fill=T['sel'] if pressed else T['page'], outline=T['box'])


def toolbar(I, T, state):
    """state: dict(back_off, loading, star_on, pressed)"""
    im = Image.new('RGBA', (300, 36), T['bar'] + (255,))
    d = ImageDraw.Draw(im)
    d.line((0, 35, 299, 35), fill=T['sep'])
    xs = {'back': 8, 'fwd': 40, 'reload': 72, 'home': 104}
    for k, x in xs.items():
        box(d, x, 5, T, state.get('pressed') == k)
        name = 'stop' if (k == 'reload' and state.get('loading')) else k
        col = T['off'] if (k == 'back' and state.get('back_off')) or (k == 'fwd' and state.get('fwd_off')) else T['txt']
        im.alpha_composite(render(I[name], color=col), (x + 5, 5 + 4))
    f = ImageFont.truetype(F, 11)
    bw = int(d.textlength('gopher', font=f)) + 10
    d.rectangle((140, 10, 140 + bw, 25), outline=T['goph'])
    d.text((145, 11), 'gopher', font=f, fill=T['goph'])
    d.rectangle((202, 5, 258, 30), fill=T['page'], outline=T['box'])
    box(d, 266, 5, T)
    im.alpha_composite(render(I['star_on' if state.get('star_on') else 'star'], color=T['dim']), (266 + 5, 9))
    return im


def zoom(im, k):
    return im.resize((im.width * k, im.height * k), Image.NEAREST)


def main():
    W = 1180
    out = Image.new('RGBA', (W, 1120), (255, 255, 255, 255))
    d = ImageDraw.Draw(out)
    fb, f = ImageFont.truetype(FB, 18), ImageFont.truetype(F, 14)
    d.text((20, 12), 'O40 — иконки панели «Норки»: картинки 18×18 со сглаживанием (SVG → PNG), цвет по теме', font=fb, fill=(20, 20, 20))
    cur = Image.open(os.path.join(ROOT, 'sdk/tests/o37burrow/ref/b1.png')).convert('RGBA').crop((0, 24, 140, 62))
    cur2 = Image.open(os.path.join(ROOT, 'sdk/tests/o37burrow/ref/b1.png')).convert('RGBA').crop((700, 24, 742, 62))
    d.text((20, 48), 'Сейчас (mv_line, ×3):', font=f, fill=(90, 90, 90))
    out.alpha_composite(zoom(cur, 3), (20, 70)); out.alpha_composite(zoom(cur2, 3), (460, 70))
    states = [('обычно', {'back_off': False}), ('назад нельзя, идёт загрузка (стоп), в закладках', {'back_off': True, 'fwd_off': True, 'loading': True, 'star_on': True}),
              ('нажата «обновить»', {'pressed': 'reload'})]
    y = 200
    for v, title in (('A', 'А — тонкие, линия 1,5 px (как значки меню системы)'), ('Б', 'Б — плотные, линия 2 px, домик залит')):
        I = icons('A' if v == 'A' else 'B')
        d.text((20, y), title, font=fb, fill=(20, 20, 20))
        y += 30
        x = 20
        for name, stt in states:
            d.text((x, y), name, font=ImageFont.truetype(F, 12), fill=(90, 90, 90))
            out.alpha_composite(toolbar(I, LIGHT, stt), (x, y + 18))
            out.alpha_composite(toolbar(I, DARK, stt), (x, y + 60))
            x += 320
        y += 104
        d.text((20, y), '×3: светлая и тёмная тема', font=ImageFont.truetype(F, 12), fill=(90, 90, 90))
        t1 = toolbar(I, LIGHT, {})
        out.alpha_composite(zoom(t1.crop((0, 0, 140, 36)), 3), (20, y + 18))
        out.alpha_composite(zoom(t1.crop((262, 0, 300, 36)), 3), (450, y + 18))
        t2 = toolbar(I, DARK, {'loading': True, 'star_on': True})
        out.alpha_composite(zoom(t2.crop((0, 0, 140, 36)), 3), (620, y + 18))
        out.alpha_composite(zoom(t2.crop((262, 0, 300, 36)), 3), (1050, y + 18))
        y += 150
    d.text((20, y + 10), 'Обе: SVG в sdk/apps/burrow/icons, при сборке — маски 18×18 в .mvx; цвет текста или серый по теме; звезда в закладках — своя, золотая.', font=f, fill=(60, 60, 60))
    out.convert('RGB').crop((0, 0, W, y + 40)).save(os.path.join(H, 'o40-burrow-icons.png'))


main()
