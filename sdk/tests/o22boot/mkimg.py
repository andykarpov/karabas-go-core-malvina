#!/usr/bin/env python3
"""О22 o22boot: the test's disk: the probes as MVX1 programs, broken ones, Files, the fonts.
  mkimg.py <image, new> <dir of probe_{A,B,H}.elf> <files.mvx> <fonts dir> <cross>"""
import glob, os, struct, subprocess, sys, tempfile

img, d, files, fonts, cross = sys.argv[1:6]
env = dict(os.environ, MTOOLS_SKIP_CHECK='1')
run = lambda *a: subprocess.run(a, check=True, env=env, stdout=subprocess.DEVNULL)


def mvx(name):
    elf = '%s/probe_%s.elf' % (d, name)
    nm = subprocess.run([cross + 'nm', elf], capture_output=True, text=True, check=True).stdout
    syms = {p[2]: int(p[0], 16) for p in (l.split() for l in nm.splitlines()) if len(p) == 3}
    with tempfile.NamedTemporaryFile() as f:
        run(cross + 'objcopy', '-O', 'binary', '-R', '.bss', elf, f.name)
        b = open(f.name, 'rb').read()
    load = syms['_start']
    return [0x4D565831, load, load, len(b), syms['__bss_end'] - syms['__bss_start'], syms['__stack_top'], 0, 0], b


pack = lambda h, b: struct.pack('>8I', *h) + b
h, b = mvx('B')
out = {'zbare.mvx': pack(h, b), 'bare.mvx': pack(h, b), 'short.mvx': pack(h, b[:-1]), 'text.mvx': b'a text, no program\n' * 9,
       'stack.mvx': pack(h[:5] + [0x400004] + h[6:], b), 'low.mvx': pack([h[0], 0x8000, 0x8000] + h[3:], b),
       'AUTORUN.MVX': pack(*mvx('A')), 'high.mvx': pack(*mvx('H'))}
with open(img, 'wb') as f:              # an empty 32 MB file, whatever was there
    f.truncate(32 << 20)
run('mkfs.fat', '-F', '16', img)
run('mmd', '-i', img, '::System', '::System/Fonts', '::Programs')
for f in glob.glob(fonts + '/*.mvf'):
    run('mcopy', '-i', img, f, '::System/Fonts/')
run('mcopy', '-i', img, files, '::Programs/Files.mvx')
for n, data in out.items():
    with tempfile.NamedTemporaryFile() as f:
        f.write(data)
        f.flush()
        run('mcopy', '-i', img, f.name, '::' + n)
