#!/usr/bin/env python3
"""О0 prototype of the MVX2 loader (os/include/os/mvx2.h, docs/OS-PLAN.md 3.3): relocation + load-time
binding, done on the PC so the result runs in the emulator.
The program and the library are linked at address 0 with --emit-relocs. For every relocation of the
loaded image:
  R_68K_32 to an import symbol (mklib.py .imp list)  -> an import: the word keeps the addend; bound to
                                                        the address in the library's slot + the addend
  R_68K_32 to an absolute symbol (e.g. __stack_top)  -> left as it is
  R_68K_32 to an undefined weak symbol (0)           -> left as it is (the code tests it for 0)
  R_68K_32 to anything else                          -> relocated: word += base
  R_68K_PC* inside the image                         -> nothing to do
  R_68K_TLS_LE32 / LDO32 (picolibc with TLS)         -> nothing to do: offsets in the TLS block
  anything else (PC-relative to an import, 8 / 16-bit absolute inside the image) -> an error
The output is an MVX1 file (what the emulator loads) with the program at --base and the library after it.
usage: bind.py prog.elf lib.elf lib.imp out.mvx --base 0x10000 [--cross m68k-linux-gnu-]"""
import struct, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from mvxelf import run, arg, elf_info, relocate

def main():
    prog, lib, impf, out = sys.argv[1:5]
    cross, base = arg('--cross', 'm68k-linux-gnu-'), int(arg('--base'), 0)
    imports = {}
    for line in open(impf):
        name, lid, slot = line.split()
        imports[name] = (int(lid), int(slot))
    ps, pr, pimg = elf_info(cross, prog)
    ls, lr, limg = elf_info(cross, lib)
    lbase = (base + ps['__bss_end'][0] + 0x1FF) // 0x100 * 0x100
    errs = []
    sites, pn = relocate('program', pr, pimg, base, imports, errs)
    lsites, ln = relocate('library', lr, limg, lbase, {}, errs)
    t = ls['__lib_table'][0]
    nslots = struct.unpack_from('>I', limg, t)[0]
    for off, lid, slot in sites:
        if not 1 <= slot <= nslots:
            errs.append(f'program {off:06X}: library {lid} slot {slot}: the library has {nslots}'); continue
        target = struct.unpack_from('>I', limg, t + 4 * slot)[0]
        if target == 0:
            errs.append(f'program {off:06X}: library {lid} slot {slot} is empty'); continue
        struct.pack_into('>I', pimg, off, (target + struct.unpack_from('>i', pimg, off)[0]) & 0xFFFFFFFF)
    if errs:
        for e in errs: print('bind:', e, file=sys.stderr)
        sys.exit(1)
    img = pimg.ljust(lbase - base, b'\0') + limg
    entry = base + ps['_start'][0]
    hdr = struct.pack('>4s7I', b'MVX1', base, entry, len(img), 0, ps['__stack_top'][0], 0, 0)
    open(out, 'wb').write(hdr + img)
    print(f'bind: program at {base:06X} ({pn} relocations), library at {lbase:06X} ({ln} relocations, {nslots} slots), {len(sites)} imports bound')

main()
