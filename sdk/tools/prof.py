#!/usr/bin/env python3
"""Emulator profile (malvina-emu --prof out.txt) per function of an ELF: the share of executed instructions.
usage: prof.py prog.elf out.txt [rows] [--cross m68k-linux-gnu-]"""
import bisect, subprocess, sys

def main():
    elf, prof = sys.argv[1], sys.argv[2]
    rows = int(sys.argv[3]) if len(sys.argv) > 3 and not sys.argv[3].startswith('-') else 30
    cross = sys.argv[sys.argv.index('--cross') + 1] if '--cross' in sys.argv else 'm68k-linux-gnu-'
    syms = []
    for line in subprocess.run([cross + 'nm', '-n', elf], capture_output=True, text=True, check=True).stdout.splitlines():
        p = line.split()
        if len(p) == 3 and p[1] in 'tTwW':
            syms.append((int(p[0], 16), p[2]))
    addrs = [a for a, _ in syms]
    per, total = {}, 0
    for line in open(prof):
        a, n = line.split()
        a, n = int(a, 16), int(n)
        i = bisect.bisect_right(addrs, a) - 1
        name = syms[i][1] if i >= 0 else '?'
        per[name] = per.get(name, 0) + n
        total += n
    print('%d instructions' % total)
    for name, n in sorted(per.items(), key=lambda x: -x[1])[:rows]:
        print('%6.2f %%  %12d  %s' % (100.0 * n / total, n, name))

main()
