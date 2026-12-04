#!/usr/bin/env python3
"""О3 o3cut: the image after a power cut, read on the host (mtools, fsck.fat).
   cutcheck.py <image> <last step done (0-7)>
The steps of tests/o3fs/cutmain.c; byte i of file k = (i * 7 + k) & 0xFF. A finished step's result is
there and whole; the step being done when the power went is either not there yet or partly (a correct
beginning); fsck finds nothing worse than clusters no file owns, a chain longer than its file, the second
FAT behind the first. The files of the image from before (tests/o3fs/mkimg.sh) are untouched."""
import os, re, subprocess, sys

img, done = sys.argv[1], int(sys.argv[2])
env = dict(os.environ, MTOOLS_SKIP_CHECK='1')
bad = []

def get(path):
    r = subprocess.run(['mtype', '-i', img, '::' + path], env=env, capture_output=True)
    return r.stdout if r.returncode == 0 else None

def want(k, start, n):
    return bytes(((start + i) * 7 + k) & 0xFF for i in range(n))

def whole(path, k, n):
    b = get(path)
    if b != want(k, 0, n):
        bad.append(f'{path}: {"missing" if b is None else f"{len(b)} bytes, not the {n} written"}')

def part(path, k, n, old=None):     # in progress: absent, the old one, or a correct beginning of up to n bytes
    b = get(path)
    if b is None or b == old:
        return
    if len(b) > n or b != want(k, 0, len(b)):
        bad.append(f'{path}: {len(b)} bytes, not a beginning of what was being written')

def absent(path):
    if get(path) is not None:
        bad.append(f'{path}: still there')

# fsck: only the harmless findings
r = subprocess.run(['fsck.fat', '-n', img], capture_output=True, text=True)
ok_lines = [r'fsck\.fat ', r'FATs differ but appear to be intact', r'\s*Using first FAT', r'Reclaimed \d+ unused clusters? ',
            r'/\S+$', r'\s*File size is \d+ bytes, cluster chain length is > \d+ bytes', r'\s*Truncating file to \d+ bytes',
            r'Leaving filesystem unchanged', r'\S+: \d+ files, \d+/\d+ clusters', r'$']
for line in r.stdout.splitlines() + r.stderr.splitlines():
    if not any(re.match(p, line) for p in ok_lines):
        bad.append('fsck: ' + line)

# the image's own files
if get('hello.txt') != b'hello from the fs task :)\n':
    bad.append('hello.txt changed')
x, b = 1, bytearray()
for i in range(100000):
    x = (x * 1103515245 + 12345) & 0xFFFFFFFF
    b.append((x >> 16) & 0xFF)
if get('big.bin') != bytes(b):
    bad.append('big.bin changed')

# the steps
s = done + 1                        # the one in progress (8: none)
if done >= 4: whole('w1.bin', 1, 5000)
elif done >= 1:
    if s == 4: part('w1.bin', 1, 5000, want(1, 0, 3000))   # the old 3000 or a correct beginning of the 5000
    else: whole('w1.bin', 1, 3000)
elif s == 1: part('w1.bin', 1, 3000)
if done >= 5:
    whole('w2r.bin', 2, 20000); absent('w2.bin')
elif done >= 2:
    if s == 5:                      # the rename: one of the two names, whole
        a, c = get('w2.bin'), get('w2r.bin')
        if (a is None) == (c is None) or (a or c) != want(2, 0, 20000):
            bad.append(f'the rename: w2.bin {a is not None}, w2r.bin {c is not None}')
    else: whole('w2.bin', 2, 20000)
elif s == 2: part('w2.bin', 2, 20000)
if done >= 6: absent('d/w3.bin')
elif done >= 3:
    if s == 6: part('d/w3.bin', 3, 7000, want(3, 0, 7000))
    else: whole('d/w3.bin', 3, 7000)
elif s == 3: part('d/w3.bin', 3, 7000)
if done >= 7: whole('w4.bin', 4, 4000)
elif s == 7: part('w4.bin', 4, 10000)

for m in bad:
    print('o3cut:', m)
sys.exit(1 if bad else 0)
