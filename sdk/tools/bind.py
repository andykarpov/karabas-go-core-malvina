#!/usr/bin/env python3
"""О0 prototype of load-time binding (docs/OS-PLAN.md 3.3): what the MVX2 loader will do.
The program is linked with --emit-relocs against import symbols (mklib.py: 0xF0000000 | lib << 20 |
slot << 12 | offset). Each R_68K_32 whose value falls there is an import: the address of the slot in
the library's table (__lib_table) plus the offset goes into the image. Any other kind of reference to an
import (PC-relative, 16 bit) is an error. The output is an .mvx with the program and, after it, the library.
usage: bind.py prog.elf lib.elf out.mvx [--cross m68k-linux-gnu-]"""
import struct, subprocess, sys, tempfile, os

def run(*a):
    return subprocess.run(a, capture_output=True, text=True, check=True).stdout

def syms_of(cross, elf):
    s = {}
    for line in run(cross + 'nm', elf).splitlines():
        p = line.split()
        if len(p) == 3: s[p[2]] = int(p[0], 16)
    return s

def image(cross, elf):
    with tempfile.TemporaryDirectory() as d:
        f = os.path.join(d, 'img.bin')
        subprocess.run([cross + 'objcopy', '-O', 'binary', '-R', '.bss', elf, f], check=True)
        return bytearray(open(f, 'rb').read())

def main():
    cross = sys.argv[sys.argv.index('--cross') + 1] if '--cross' in sys.argv else 'm68k-linux-gnu-'
    if sys.argv[1] == '--libbase':          # where the library goes: after the bss of the program
        end = syms_of(cross, sys.argv[2])['__bss_end']
        print('0x%X' % ((end + 0x1FF) // 0x100 * 0x100))
        return
    prog, lib, out = sys.argv[1:4]
    ps, ls = syms_of(cross, prog), syms_of(cross, lib)
    load = 0x010000
    pimg, limg = image(cross, prog), image(cross, lib)
    lbase = ls['__lib_table']
    nslots = struct.unpack_from('>I', limg, 0)[0]
    # relocations kept by --emit-relocs: "offset info type value name + addend"
    n, errs = 0, []
    sec = None
    for line in run(cross + 'readelf', '-rW', prog).splitlines():
        if line.startswith('Relocation section'):
            sec = line.split("'")[1]
            continue
        p = line.split()
        if len(p) < 5 or not all(c in '0123456789abcdef' for c in p[0]): continue
        off, typ, val = int(p[0], 16), p[2], int(p[3], 16)
        add = int(line.rsplit('+', 1)[1], 16) if '+' in line else 0
        v = (val + add) & 0xFFFFFFFF
        if v < 0xF0000000: continue
        lid, slot, ofs = v >> 20 & 0xFF, v >> 12 & 0xFF, v & 0xFFF
        if typ != 'R_68K_32':
            errs.append(f'{sec} {off:06X}: {typ} to an import (only 32-bit absolute references can be bound)')
            continue
        if lid != 1 or not 1 <= slot <= nslots:
            errs.append(f'{sec} {off:06X}: import lib {lid} slot {slot}: no such slot'); continue
        target = struct.unpack_from('>I', limg, 4 * slot)[0] + ofs
        i = off - load
        if struct.unpack_from('>I', pimg, i)[0] != v:
            errs.append(f'{off:06X}: image holds {struct.unpack_from(">I", pimg, i)[0]:08X}, not {v:08X}'); continue
        struct.pack_into('>I', pimg, i, target)
        n += 1
    if errs:
        for e in errs: print('bind:', e, file=sys.stderr)
        sys.exit(1)
    # the program up to its bss end, then the library at its own address
    pend = ps['__bss_end'] - load
    if lbase - load < pend: sys.exit('bind: the library overlaps the program')
    img = pimg.ljust(lbase - load, b'\0') + limg
    hdr = struct.pack('>4s7I', b'MVX1', load, ps['_start'], len(img), 0, ps['__stack_top'], 0, 0)
    open(out, 'wb').write(hdr + img)
    print(f'bind: {n} import references bound, library at {lbase:06X} ({nslots} slots)')

main()
