#!/usr/bin/env python3
"""Б1.8: the Solitaire's deck file (cards.deck, packed by gamepak.py into /disk/System/Games/cards.pak) for apps/cards/cards.c.

  mkdeck.py <faces dir> <deckart.png> <out>

faces: docs/sketches/b18_cards/<rank>_of_<suit>.png (72 x 108 RGBA, «Атласная» колода, CC0); deckart.png: the own back
and the empty places on magenta (docs/sketches/b18_games.py --emit cards). The file: "MVDECK1\\0", then big-endian u16
card w, h, the grid's columns, rows, the colour key (RGB565), 0; then the grid's pixels row by row, RGB565 big-endian:
rows ♠ ♥ ♦ ♣ (ace .. king), the fifth: the back, an empty place, the homes' ♠ ♥ ♦ ♣. A face's pixel of alpha < 128:
the key; a real pixel equal to the key: one blue step less."""
import os
import struct
import sys
from PIL import Image

W, H, COLS, ROWS, KEY = 72, 108, 13, 5, 0xF81F
RANKS = ['ace', '2', '3', '4', '5', '6', '7', '8', '9', '10', 'jack', 'queen', 'king']
SUITS = ['spades', 'hearts', 'diamonds', 'clubs']


def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def main():
    faces, art, out = sys.argv[1:4]
    grid = [[KEY] * (COLS * W) for _ in range(ROWS * H)]

    def put(im, col, row, magenta):
        im = im.convert('RGBA')
        assert im.size == (W, H), im.size
        px = im.load()
        for y in range(H):
            line = grid[row * H + y]
            for x in range(W):
                r, g, b, a = px[x, y]
                if (magenta and (r, g, b) == (255, 0, 255)) or (not magenta and a < 128):
                    v = KEY
                else:
                    v = rgb565(r, g, b)
                    if v == KEY:
                        v -= 1
                line[col * W + x] = v

    for s, suit in enumerate(SUITS):
        for r, rank in enumerate(RANKS):
            put(Image.open(os.path.join(faces, '%s_of_%s.png' % (rank, suit))), r, s, False)
    a = Image.open(art).convert('RGBA')
    for k in range(a.width // W):
        put(a.crop((k * W, 0, k * W + W, H)), k, 4, True)
    with open(out, 'wb') as f:
        f.write(b'MVDECK1\0' + struct.pack('>6H', W, H, COLS, ROWS, KEY, 0))
        for line in grid:
            f.write(struct.pack('>%dH' % len(line), *line))


if __name__ == '__main__':
    main()
