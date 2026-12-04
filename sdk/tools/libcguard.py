#!/usr/bin/env python3
"""Malvina OS (О2): the guard of the c library. The c library is ONE copy for every program (an OS
library), so writable data outside TLS is shared by all processes. Every such symbol of the linked
module must be in ALLOW below, with the reason it may be shared; anything else (a picolibc file
pulled in by a new slot: nano-malloc's free list, the atexit array, getopt's optind ...) fails the
build. stdin / stdout / stderr must not exist at all (stdio.h makes them __mv_stdio() under
__MALVINA_OS: a reference that went around the macro is a bug).
usage: libcguard.py c.elf [--cross PREFIX]"""
import subprocess, sys

ALLOW = {
    # name: why it may be one for the whole system
}
FORBIDDEN = {'stdin', 'stdout', 'stderr'}


def main():
    elf = sys.argv[1]
    cross = sys.argv[sys.argv.index('--cross') + 1] if '--cross' in sys.argv else 'm68k-linux-gnu-'
    secs = {}
    for l in subprocess.run([cross + 'readelf', '-SW', elf], capture_output=True, text=True, check=True).stdout.splitlines():
        l = l.replace('[ ', '[')
        if not l.strip().startswith('['):
            continue
        f = l.split()
        try:
            idx = int(f[0].strip('[]'))
        except ValueError:
            continue
        flags = f[7] if len(f) > 7 and not f[7].isdigit() else ''
        secs[idx] = (f[1], flags)
    bad, seen = [], set()
    for l in subprocess.run([cross + 'readelf', '-sW', elf], capture_output=True, text=True, check=True).stdout.splitlines():
        f = l.split()
        if len(f) < 8 or not f[0].endswith(':') or f[6] in ('UND', 'ABS', 'Ndx'):
            continue
        name, typ, ndx = f[7], f[3], int(f[6])
        if name in FORBIDDEN:
            bad.append('%s: defined (stdio.h of __MALVINA_OS makes it __mv_stdio())' % name)
            continue
        sname, flags = secs.get(ndx, ('?', ''))
        if 'W' not in flags or 'T' in flags or typ in ('SECTION', 'FILE', 'TLS', 'FUNC'):
            continue
        if int(f[2]) == 0 and typ != 'OBJECT':
            continue                       # linker symbols (__bss_start ...)
        seen.add(name)
        if name not in ALLOW:
            bad.append('%s (%s, %s bytes): writable, not TLS: one for all processes' % (name, sname, f[2]))
    for b in bad:
        print('libcguard: ' + b, file=sys.stderr)
    if bad:
        print('libcguard: %s: %d symbol(s) not allowed (tools/libcguard.py ALLOW)' % (elf, len(bad)), file=sys.stderr)
        sys.exit(1)
    print('libcguard: %d shared writable symbols, all allowed' % len(seen))


main()
