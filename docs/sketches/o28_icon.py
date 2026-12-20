#!/usr/bin/env python3
"""О28: sdk/apps/power/icon.png, the power sign: python3 docs/sketches/o28_icon.py"""
import os
from PIL import Image, ImageDraw
S = 8
im = Image.new('RGBA', (48 * S, 48 * S), (0, 0, 0, 0))
d = ImageDraw.Draw(im)
d.rounded_rectangle([3 * S, 3 * S, 45 * S, 45 * S], 10 * S, fill=(60, 90, 140, 255), outline=(36, 56, 92, 255), width=S)
d.arc([12 * S, 13 * S, 36 * S, 37 * S], -55, 235, fill=(255, 255, 255, 255), width=4 * S)
d.rounded_rectangle([22 * S, 9 * S, 26 * S, 25 * S], 2 * S, fill=(255, 255, 255, 255))
im.resize((48, 48), Image.LANCZOS).save(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../sdk/apps/power/icon.png'))
