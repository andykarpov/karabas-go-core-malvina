#!/usr/bin/env python3
# python3 docs/sketches/b18_cut_cards.py Atlasnye_playing_cards_deck_2.svg docs/sketches/b18_cards 72
# the SVG: https://commons.wikimedia.org/wiki/File:Atlasnye_playing_cards_deck_2.svg (Дмитрий Фомин, 2017, CC0 1.0)
# cut Fomin's Atlasnye deck (5490 x 2310: 14 x 4 cells; rows hearts, diamonds, clubs, spades; columns T 2..10 В Д К, extra)
# into 72 x 108 RGBA PNGs: rendered 4x, the green table -> transparent, reduced premultiplied
import subprocess, sys, os
import numpy as np
from PIL import Image
svg, out, W = sys.argv[1], sys.argv[2], int(sys.argv[3])
H = W * 3 // 2
S = 4
big = os.path.join(out, '..', 'atlas_big.tmp.png')
cellw = 5490 / 14
scale = W * S / 360.0                       # a card is 360 x 540 in the SVG
subprocess.run(['rsvg-convert', '-w', str(round(5490 * scale)), svg, '-o', big], check=True)
im = np.asarray(Image.open(big).convert('RGBA')).astype(np.float64)
green = im[2, 2, :3]
cw, ch = im.shape[1] / 14, im.shape[0] / 4
ranks = ['ace', '2', '3', '4', '5', '6', '7', '8', '9', '10', 'jack', 'queen', 'king']
suits = ['hearts', 'diamonds', 'clubs', 'spades']
extra = {(0, 13): 'back_red', (3, 13): 'back_blue', (1, 13): 'joker_red', (2, 13): 'joker_black'}
from PIL import ImageDraw
for r in range(4):
    for c in range(14):
        cell = im[int(r * ch):int((r + 1) * ch), int(c * cw):int((c + 1) * cw)]
        g = cell[..., 1] - np.maximum(cell[..., 0], cell[..., 2])
        card_px = g < 25                                 # the table is green; a card's edge is white or grey
        rows_ = np.where(card_px.mean(axis=1) > 0.5)[0]
        cols_ = np.where(card_px.mean(axis=0) > 0.5)[0]
        ys, xs = rows_, cols_
        y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
        card = cell[y0:y1, x0:x1, :3]
        h, w = card.shape[:2]
        m = Image.new('L', (w, h), 0)                    # the card's shape: a rounded rectangle
        ImageDraw.Draw(m).rounded_rectangle([0, 0, w - 1, h - 1], radius=round(w * 0.055), fill=255)
        a = np.asarray(m).astype(np.float64)
        pre = np.dstack([card * (a[..., None] / 255.0), a])
        chans = [Image.fromarray(pre[..., k].astype(np.float32), 'F').resize((W, H), Image.LANCZOS) for k in range(4)]
        pa = np.dstack([np.asarray(ch_) for ch_ in chans])
        al = np.clip(pa[..., 3], 0, 255)
        col = np.where(al[..., None] > 0, pa[..., :3] * 255.0 / np.maximum(al[..., None], 1), 0)
        outim = np.dstack([np.clip(col, 0, 255), al]).round().astype(np.uint8)
        name = extra.get((r, c)) or '%s_of_%s' % (ranks[c], suits[r])
        Image.fromarray(outim, 'RGBA').save(os.path.join(out, name + '.png'), optimize=True)
print('ok')
