"""О73: same.py <a> <b> <name>: two pictures, the same pixels or WRONG"""
import sys
from PIL import Image, ImageChops
a, b = (Image.open(p).convert("RGB") for p in sys.argv[1:3])
box = ImageChops.difference(a, b).getbbox() if a.size == b.size else (a.size, b.size)
print(sys.argv[3] + ": " + ("the picture is malvina-emu's" if not box else f"the pictures differ in {box} WRONG"))
sys.exit(1 if box else 0)
