#!/usr/bin/env python3
"""О58: the icon of The Lora's starter, 96 x 96: sdk/apps/demos/lora.png, the bottle of part 3 in the sea, cut out of a frame of the emulator.
python3 docs/sketches/o58_icon.py <frame.png> <left> <top> <size>"""
import os, sys
from PIL import Image, ImageDraw
x, y, s = map(int, sys.argv[2:5]); N = 384
im = Image.open(sys.argv[1]).convert('RGB').crop((x, y, x + s, y + s)).resize((N, N), Image.LANCZOS).convert('RGBA')
m = Image.new('L', (N, N), 0); ImageDraw.Draw(m).rounded_rectangle((8, 8, N - 9, N - 9), 76, fill=255); im.putalpha(m)
im.resize((96, 96), Image.LANCZOS).save(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'sdk/apps/demos/lora.png'))
