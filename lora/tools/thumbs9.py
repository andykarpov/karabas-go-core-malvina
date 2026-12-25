#!/usr/bin/env python3
"""The little pictures of part 9: frames of the parts themselves -> tools/thumbs9.png, nine of 142 x 108 side by side.   thumbs9.py 1.png .. 9.png (- : leave as it is)"""
import os, sys
from PIL import Image
f = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'thumbs9.png'); s = Image.open(f).convert('RGB') if os.path.exists(f) else Image.new('RGB', (142 * 9, 108), (20, 10, 40))
for i, p in enumerate(sys.argv[1:10]):
    if p != '-': s.paste(Image.open(p).convert('RGB').resize((142, 108), Image.LANCZOS), (142 * i, 0))
s.save(f, optimize=True)
