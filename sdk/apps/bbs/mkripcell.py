"""О53: apps/bbs/ripcell.h: the small letters of the RIPscrip text window, 8 x 8, for the characters of bbfont.h.
   From unscii-8.hex (Unscii 2, by Viznut, in the public domain: http://viznut.fi/unscii/); 8 x 14 is bb_font without a line
   above and below, 7 dots wide: the last column left out.
   mkripcell.py <bbfont.h> <unscii-8.hex> > ripcell.h"""
import re
import sys

src = open(sys.argv[1], encoding='utf-8').read()
codes = [int(v, 16) for v in re.findall(r'0x([0-9A-F]{4}),', src[src.index('BB_CODE'):src.index('bb_font')])]
big = [[int(v, 16) for v in re.findall(r'0x([0-9A-F]{2})', m)] for m in re.findall(r'\{ (0x[0-9A-Fx, ]+) \}', src[src.index('bb_font'):])]
uns = {}
for ln in open(sys.argv[2], encoding='ascii'):
    n, _, h = ln.strip().partition(':')
    if len(h) == 16:
        uns[int(n, 16)] = list(bytes.fromhex(h))
lost = []
print('/* apps/bbs/mkripcell.py from unscii-8.hex: Unscii by Viznut, in the public domain, http://viznut.fi/unscii/ */')
print('static const uint8_t CELL8[%d][8] = {' % len(codes))
for k, n in enumerate(codes):
    g = uns.get(n)
    if g is None:                                       # squeezed: every two lines of the big one
        g = [big[k][2 * i] | big[k][2 * i + 1] for i in range(8)]
        lost.append(chr(n))
    print('\t{ %s },' % ', '.join('0x%02X' % v for v in g))
print('};')
sys.stderr.write('squeezed: %d %s\n' % (len(lost), ' '.join(lost)))
