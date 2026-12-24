"""О54: napfont.h: Terminus Bold, the characters of NAPLPS's primary and supplementary sets, from the console fonts of the package
   console-setup-linux: mknapfont.py <dir of *.psf.gz> > napfont.h"""
import gzip
import struct
import sys

SIZES = ((8, 16, 'Uni2-TerminusBold16'), (12, 24, 'Uni2-TerminusBold24x12'), (14, 28, 'Uni2-TerminusBold28x14'), (16, 32, 'Uni2-TerminusBold32x16'))
SUPP = {}                                       # Figure 8 of the standard, columns 2, 3, 5 - 7
for col, s in ((2, ' ¡¢£$¥#§¤‘“«←↑→↓'), (3, '°±²³×µ¶·÷’”»¼½¾¿'), (5, '—¹®©™♪          '), (6, 'ΩÆĐªĦ ĲĿŁØŒºÞŦŊŉ'), (7, 'ĸæđðħıĳŀłøœßþŧŋ ')):
    for k, c in enumerate(s):
        if c != ' ':
            SUPP[col * 16 + k] = c
ACC = {1: '`', 2: '´', 3: '^', 4: '~', 5: '¯', 6: '˘', 7: '˙', 8: '¨', 10: '°', 11: '¸', 13: '˝', 14: '˛', 15: 'ˇ'}   # column 4: over the next letter
NFD = {1: 0x300, 2: 0x301, 3: 0x302, 4: 0x303, 5: 0x304, 6: 0x306, 7: 0x307, 8: 0x308, 10: 0x30A, 11: 0x327, 13: 0x30B, 14: 0x328, 15: 0x30C}


def psf(p):
    d = gzip.open(p).read()
    if d[:2] == b'\x36\x04':
        n, h, w, at, size, v2 = 512 if d[2] & 1 else 256, d[3], 8, 4, d[3], 0
    else:
        at, _, n, size, h, w = struct.unpack('<6I', d[8:32])
        v2 = 1
    t, m, k = d[at + n * size:], {}, 0
    if v2:
        for g, u in enumerate(t.split(b'\xff')[:n]):
            for c in u.split(b'\xfe')[0].decode('utf-8', 'ignore'):
                m.setdefault(c, g)
    else:
        w16 = struct.unpack('<%dH' % (len(t) // 2), t)
        seq = 0
        for c in w16:
            if c == 0xFFFF:
                k += 1
                seq = 0
            elif c == 0xFFFE:
                seq = 1
            elif not seq:
                m.setdefault(chr(c), k)
    return w, h, m, [d[at + size * g:at + size * g + size] for g in range(n)]


def main():
    import unicodedata
    fonts = [psf('%s/%s.psf.gz' % (sys.argv[1], n)) for _, _, n in SIZES]
    has = set.intersection(*(set(f[2]) for f in fonts))
    chars = [chr(c) for c in range(33, 127)]
    alt = {'ĳ': 'i', 'Ĳ': 'I', 'ŀ': 'l', 'Ŀ': 'L', 'ŉ': 'n', 'ĸ': 'k', '⅛': '?', 'ı': 'i', '♪': '*', '™': '*', '—': '-', '˝': '"', '¯': '-', '˘': '~', '˙': '.', '˛': ',', 'ˇ': '^',
           'Ω': 'O', 'Ħ': 'H', 'ħ': 'h', 'Ŧ': 'T', 'ŧ': 't', 'Ŋ': 'N', 'ŋ': 'n', '³': '3', '¹': '1', '¾': '?', '×': 'x', '¸': ','}
    lost = []

    def index(c):
        if c not in has:
            lost.append(c)
            c = alt.get(c, '?')
        if c not in chars:
            chars.append(c)
        return chars.index(c)
    supp = [index(SUPP[k]) + 1 if k in SUPP else 0 for k in range(32, 128)]
    acc = [index(ACC[k]) + 1 if k in ACC else 0 for k in range(16)]
    pair = []
    for k, u in NFD.items():
        for b in 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz':
            c = unicodedata.normalize('NFC', b + chr(u))
            if len(c) == 1 and c in has and ord(c) < 0x100:
                pair.append((k, ord(b), index(c)))
    print('''/* О54, by apps/bbs/mknapfont.py: the letters of NAPLPS (nap.c): Terminus Font Bold, Copyright (c) 2010 Dimitar Toshkov Zhekov,
 * with Reserved Font Name "Terminus Font", SIL Open Font License 1.1 (OFL-Terminus.txt); from the package console-setup-linux.
 * Not in it, something like it instead: %s */''' % ' '.join(sorted(set(lost))))
    print('#define NAP_GLYPHS %d' % len(chars))
    for (w, h, _), f in zip(SIZES, fonts):
        bw = (w + 7) // 8
        assert f[:2] == (w, h)
        print('static const uint8_t nap_%dx%d[NAP_GLYPHS * %d] = {' % (w, h, h * bw))
        for c in chars:
            print('\t' + ','.join('%d' % v for v in f[3][f[2][c]]) + ',')
        print('};')
    print('static const uint8_t nap_supp[96] = {     /* the glyph + 1 of a place of the supplementary set; 0: none */\n\t%s\n};' % ','.join(map(str, supp)))
    print('static const uint8_t nap_acc[16] = {      /* its column 4, over the next letter */\n\t%s\n};' % ','.join(map(str, acc)))
    print('static const uint8_t nap_pair[][3] = {    /* an accent, a letter: the glyph of both */')
    for i in range(0, len(pair), 12):
        print('\t' + ' '.join('{ %d,%d,%d },' % p for p in pair[i:i + 12]))
    print('};')


if __name__ == '__main__':
    main()
