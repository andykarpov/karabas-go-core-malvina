"""О46: apps/videotex/vdfont.h from bedstead.c (CC0, bjh21.me.uk/bedstead): the 96 characters of the SAA5050 (UK), 5 x 9.
   mkvdfont.py <bedstead.c> > vdfont.h"""
import re
import sys

UK = {0x23: 0xA3, 0x5B: 0x2190, 0x5C: 0xBD, 0x5D: 0x2192, 0x5E: 0x2191, 0x5F: 0x23, 0x60: 0x2014, 0x7B: 0xBC, 0x7C: 0x2016, 0x7D: 0xBE,
      0x7E: 0xF7, 0x7F: 0x25A0}
g = {}
for m in re.finditer(r'\{"((?:\\[0-7]{2}){9})",\s*(?:U\()?(?:0x)?([0-9a-fA-F]{4})\b', open(sys.argv[1]).read()):
    g.setdefault(int(m[2], 16), [int(x, 8) for x in m[1].split('\\')[1:]])
print('/* apps/videotex/mkvdfont.py: the characters 0x20 .. 0x7F of the SAA5050 (UK), 5 x 9, from Bedstead (CC0, Ben Harris and others) */')
print('static const uint8_t VDFONT[96][9] = {')
for c in range(0x20, 0x80):
    print('\t{ %s },\t/* %02X */' % (', '.join('%2d' % v for v in g[UK.get(c, c)]), c))
print('};\nstatic const char VDUTF[96][4] = {')
for r in range(0x20, 0x80, 16):
    print('\t' + ' '.join('"%s",' % {'"': '\\"', '\\': '\\\\'}.get(chr(UK.get(c, c)), chr(UK.get(c, c))) for c in range(r, r + 16)))
print('};')
