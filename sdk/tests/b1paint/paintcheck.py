#!/usr/bin/env python3
"""Б1.4 b1paint: the Paint's frames and paint.cfg against the references (--update: written, after a look); the files
it saved: «Untitled.png» (mv_image_save) and b.bmp (its own BMP) read by PIL, the same pixels, and as the canvas on
the screen (PAINTSHOT canvas: the emulator's frame, RGB565 widened its own way: within 7 a channel).

  paintcheck.py <run output> <shots dir> <ref dir> <saved dir> [--update]
  paintcheck.py make <dir>      the pictures to open: pic.png 300 x 200, big.png 1024 x 700, cut.png the first half of a
                               640 x 400 one"""
import os
import sys
from PIL import Image, ImageDraw

FRAMES = ['p1', 'p2', 'p3', 'p4', 'p5', 'p6', 'p7', 'p8', 'p9', 'p10', 'p11', 'p12', 'p13', 'p14']


def make(d):
    im = Image.new('RGB', (300, 200))
    px = im.load()
    for y in range(200):
        for x in range(300):
            px[x, y] = (x * 255 // 299, y * 255 // 199, 160)
    dr = ImageDraw.Draw(im)
    dr.ellipse((40, 40, 140, 140), fill=(250, 220, 40), outline=(0, 0, 0))
    dr.rectangle((170, 60, 270, 150), fill=(30, 60, 160))
    im.save(os.path.join(d, 'pic.png'))
    big = Image.new('RGB', (1024, 700))
    px = big.load()
    for y in range(700):
        for x in range(1024):
            px[x, y] = ((x // 64) * 16, (y // 50) * 18, 200 - (x + y) % 200)
    big.save(os.path.join(d, 'big.png'))
    cut = os.path.join(d, 'cut.png')
    big.crop((0, 0, 640, 400)).save(cut)
    data = open(cut, 'rb').read()
    open(cut, 'wb').write(data[:len(data) // 2])


def main():
    if sys.argv[1] == 'make':
        make(sys.argv[2])
        return 0
    run, shots, ref, saved = sys.argv[1:5]
    update = '--update' in sys.argv
    bad, n, cfg, canvas = 0, [], [], None
    for line in open(run, errors='replace'):
        if line.startswith('PAINTCFG '):
            cfg.append(line[9:].rstrip('\n'))
        if not line.startswith('PAINTSHOT '):
            continue
        name, x, y, w, h = line.split()[1], *map(int, line.split()[2:6])
        win = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB').crop((x, y, x + w, y + h))
        if name == 'canvas':
            canvas = win
            continue
        r = os.path.join(ref, name + '.png')
        n.append(name)
        if update:
            os.makedirs(ref, exist_ok=True)
            win.save(r)
        elif not os.path.exists(r) or Image.open(r).convert('RGB').tobytes() != win.tobytes():
            print('paintcheck: frame %s: not as %s' % (name, r))
            bad += 1
    rc = os.path.join(ref, 'paint.cfg')
    text = '\n'.join(cfg) + '\n'
    if update:
        open(rc, 'w').write(text)
    elif not os.path.exists(rc) or open(rc).read() != text:
        print('paintcheck: paint.cfg not as %s:\n%s' % (rc, text))
        bad += 1
    if n != FRAMES or not cfg:
        print('paintcheck: frames %s, %d lines of paint.cfg' % (n, len(cfg)))
        bad += 1
    try:
        png = Image.open(os.path.join(saved, 'png.png'))
        bmp = Image.open(os.path.join(saved, 'b.bmp'))
        kinds = (png.format, png.mode, png.size, bmp.format, bmp.mode, bmp.size)
        png, bmp = png.convert('RGB'), bmp.convert('RGB')
    except OSError as e:
        print('paintcheck: the saved files: %s' % e)
        return 1
    if kinds != ('PNG', 'RGB', (640, 400), 'BMP', 'RGB', (640, 400)):
        print('paintcheck: the saved files: %s' % (kinds,))
        bad += 1
    elif png.tobytes() != bmp.tobytes():
        print('paintcheck: «Untitled.png» and b.bmp differ')
        bad += 1
    elif canvas is None:
        print('paintcheck: no PAINTSHOT canvas')
        bad += 1
    else:
        a, b = png.tobytes(), canvas.tobytes()
        far = sum(1 for i in range(len(a)) if abs(a[i] - b[i]) > 7)
        colours = len(set(png.getdata()))
        if far or colours < 8:
            print('paintcheck: the saved picture against the canvas on the screen: %d channels off by more than 7, %d colours' % (far, colours))
            bad += 1
    if not bad:
        print('paintcheck: %d frames and paint.cfg %s; the PNG and the BMP saved: the same 640 x 400, as the canvas on the screen' % (len(n), 'written' if update else 'as the references'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
