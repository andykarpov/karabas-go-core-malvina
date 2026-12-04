#!/usr/bin/env python3
"""Malvina OS (О2): the guard of the c library. The c library is ONE copy for every program (an OS
library), so writable data outside TLS is shared by all processes. Every such symbol of the linked
module must be in ALLOW below, with the reason it may be shared; anything else (a picolibc file
pulled in by a new slot: nano-malloc's free list, the atexit array, getopt's optind ...) fails the
build. Labels of assembler data have no size: so the bytes of every writable section outside TLS
must also add up to the sizes of its allowed symbols (anything else there is data nobody named).
stdin / stdout / stderr must not exist at all (stdio.h makes them __mv_stdio() under
__MALVINA_OS: a reference that went around the macro is a bug).
usage: libcguard.py c.elf [--cross PREFIX]"""
import subprocess, sys

ALLOW = {
    # name: (why it may be one for the whole system, the functions that must not be in c for that)
    '__global_locale': ('the locale of the system: C; only setlocale writes it', ['setlocale']),
    '__tzinfo': ('the time zone of the system (docs/OS-PLAN.md): tzset writes it under __LIBC_LOCK (forbid)', []),
    '__tzname_std': ('the time zone of the system: its names, tzset under __LIBC_LOCK', []),
    '__tzname_dst': ('the time zone of the system: its names, tzset under __LIBC_LOCK', []),
    'timezone': ('the time zone of the system (time.h: programs read it), tzset under __LIBC_LOCK', []),
    'daylight': ('the time zone of the system (time.h: programs read it), tzset under __LIBC_LOCK', []),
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
        size = int(f[5], 16) if len(f) > 5 else 0
        secs[idx] = (f[1], flags, size)
    bad, seen, named, funcs = [], set(), {}, set()
    for l in subprocess.run([cross + 'readelf', '-sW', elf], capture_output=True, text=True, check=True).stdout.splitlines():
        f = l.split()
        if len(f) < 8 or not f[0].endswith(':') or f[6] in ('UND', 'ABS', 'Ndx'):
            continue
        name, typ, ndx = f[7], f[3], int(f[6])
        if typ == 'FUNC': funcs.add(name)
        if name in FORBIDDEN:
            bad.append('%s: defined (stdio.h of __MALVINA_OS makes it __mv_stdio())' % name)
            continue
        sname, flags, _ = secs.get(ndx, ('?', '', 0))
        if 'W' not in flags or 'T' in flags or typ in ('SECTION', 'FILE', 'TLS', 'FUNC'):
            continue
        if int(f[2]) == 0 and typ != 'OBJECT':
            continue                       # linker symbols (__bss_start ...)
        if name in seen:
            continue
        seen.add(name)
        if name not in ALLOW:
            bad.append('%s (%s, %s bytes): writable, not TLS: one for all processes' % (name, sname, f[2]))
        else:
            named[ndx] = named.get(ndx, 0) + int(f[2])
    for ndx, (sname, flags, size) in secs.items():
        if 'W' in flags and 'T' not in flags and 'A' in flags and size > named.get(ndx, 0) and sname not in ('.got', '.got.plt'):
            bad.append('%s: %d bytes, %d of them allowed symbols: data with no name' % (sname, size, named.get(ndx, 0)))
    for name in seen:
        for f in ALLOW[name][1] if name in ALLOW else []:
            if f in funcs: bad.append('%s: allowed only while %s is not in c, and it is' % (name, f))
    for b in bad:
        print('libcguard: ' + b, file=sys.stderr)
    if bad:
        print('libcguard: %s: %d symbol(s) not allowed (tools/libcguard.py ALLOW)' % (elf, len(bad)), file=sys.stderr)
        sys.exit(1)
    print('libcguard: %d shared writable symbols, all allowed' % len(seen))


if __name__ == '__main__':
    main()
