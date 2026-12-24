"""О47 o47diag: diagcheck.py <frames> <ref> [--update]: the strip at the foot of the screen."""
import sys
from PIL import Image

out, ref = sys.argv[1], sys.argv[2]
GROUND = (24, 28, 48)
bad = 0


def lines(im):                                  # how many text lines the strip has, from the foot (its ground in the left margin)
    n = 0
    while n < 30 and all(max(abs(a - b) for a, b in zip(im.getpixel((x, 599 - 16 * n - y)), GROUND)) < 3 for x in (1, 5) for y in (0, 8, 15)):
        n += 1
    return n


def check(what, got, want):
    global bad
    ok = got == want
    bad += not ok
    print('%-60s %-8s %-8s %s' % (what, got, want, 'ok' if ok else 'WRONG'))


im = {k: Image.open('%s/%s.png' % (out, k)).convert('RGB') for k in ('good', 'slow', 'long', 'after', 'panic', 'crash')}
check('nothing wrong: no strip', lines(im['good']), 0)
check('a slow start: the strip', lines(im['slow']), 3)
check('a long start that goes on: no strip', lines(im['long']), 0)
check('the slow start over: no strip', lines(im['after']), 0)
check('a panic: the strip', lines(im['panic']), 7)
check('a system task crashed: the strip', lines(im['crash']), 4)
check('the slow start over: the same screen', im['after'].crop((0, 30, 800, 600)).tobytes() == im['good'].crop((0, 30, 800, 600)).tobytes(), True)
for k, n, rows in (('slow', 3, 1), ('panic', 7, 2), ('crash', 4, 1)):
    crop = im[k].crop((0, 600 - 16 * n, 800 if rows == 2 else 260, 600 - 16 * (n - rows)))
    if k == 'panic':
        crop.paste(GROUND, (72, 0, 120, 16))    # "Malvina 0.19.0:": the version changes with every release
    if '--update' in sys.argv:
        crop.save('%s/%s.png' % (ref, k))
    check('%s: its words' % k, crop.tobytes() == Image.open('%s/%s.png' % (ref, k)).convert('RGB').tobytes(), True)
print('o47diag: FAILED' if bad else 'o47diag: all ok')
sys.exit(bad > 0)
