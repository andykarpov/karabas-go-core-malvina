#!/usr/bin/env python3
"""A text typed on the emulator's keyboard: the lines of a --script file (src/emu/main.c), one key every 4 frames.
usage: typekeys.py FRAME TEXT [--no-enter]   (TEXT: ASCII letters, digits, space and . / - _ :; Enter at the end)"""
import sys

SHIFT = 225
KEYS = {' ': 44, '-': 45, '.': 55, '/': 56, ';': 51, '\n': 40}
for i, c in enumerate('abcdefghijklmnopqrstuvwxyz'):
    KEYS[c] = 4 + i
for i, c in enumerate('1234567890'):
    KEYS[c] = 30 + i
SHIFTED = {'_': 45, ':': 51}


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    f = int(sys.argv[1])
    text = sys.argv[2] + ('' if '--no-enter' in sys.argv else '\n')
    for c in text:
        shift = c.isupper() or c in SHIFTED
        k = SHIFTED.get(c) or KEYS.get(c.lower())
        if k is None:
            sys.exit(f'typekeys: no key for {c!r}')
        if shift:
            print(f'{f} key down {SHIFT}')
        print(f'{f} key down {k}')
        print(f'{f + 1} key up {k}')
        if shift:
            print(f'{f + 1} key up {SHIFT}')
        f += 4


if __name__ == '__main__':
    main()
