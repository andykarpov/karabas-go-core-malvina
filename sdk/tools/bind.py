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
import struct, subprocess, sys, tempfile, os

def run(*a):
    return subprocess.run(a, capture_output=True, text=True, check=True).stdout

def arg(name, default=None):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default

def elf_info(cross, elf):
    """symbols {name: (value, ndx)}, relocations [(offset, type, symbol name, addend)], image bytes"""
    # symbols by name (globals: _start, __bss_end ...) and by index (relocations: local names repeat,
    # vbcc's .l<n> labels are absolute in one object and code in another)
    syms, byidx, tab = {}, {}, None
    for line in run(cross + 'readelf', '-sW', elf).splitlines():
        if line.startswith('Symbol table'):
            tab = line.split("'")[1]
            continue
        p = line.split()
        if tab == '.symtab' and len(p) >= 7 and p[0].endswith(':') and p[0][:-1].isdigit():
            name = p[7] if len(p) >= 8 else ''
            byidx[int(p[0][:-1])] = (name, int(p[1], 16), p[6])
            if p[4] == 'GLOBAL' or name not in syms:
                syms[name] = (int(p[1], 16), p[6])
    relocs, loaded = [], False
    for line in run(cross + 'readelf', '-rW', elf).splitlines():
        if line.startswith('Relocation section'):
            sec = line.split("'")[1]              # .rela.text: only those of loaded sections count
            loaded = not sec.startswith(('.rela.debug', '.rela.comment', '.rela.note', '.rela.eh_frame'))
            continue
        p = line.split()
        if not loaded or len(p) < 4 or not all(c in '0123456789abcdef' for c in p[0]) or not p[2].startswith('R_68K'):
            continue
        add = 0
        rest = line.split(None, 4)[4] if len(line.split(None, 4)) > 4 else ''
        if ' + ' in rest: add = int(rest.rsplit(' + ', 1)[1], 16)
        elif ' - ' in rest: add = -int(rest.rsplit(' - ', 1)[1], 16)
        name, _, ndx = byidx.get(int(p[1], 16) >> 8, ('', 0, ''))
        relocs.append((int(p[0], 16), p[2], name, ndx, add))
    with tempfile.TemporaryDirectory() as d:
        f = os.path.join(d, 'img.bin')
        subprocess.run([cross + 'objcopy', '-O', 'binary', '-R', '.bss', elf, f], check=True)
        img = bytearray(open(f, 'rb').read())
    return syms, relocs, img

def relocate(what, relocs, img, base, imports, errs):
    """relocate img to base; returns the import sites [(offset, lib, slot)]"""
    sites, n = [], 0
    for off, typ, name, ndx, add in relocs:
        if off >= len(img):
            continue                              # a relocation of .bss or of debug sections: not loaded
        imp = imports.get(name)
        if typ == 'R_68K_32' and off & 1:
            errs.append(f'{what} {off:06X}: a 32-bit word at an odd offset (MVX2 needs even ones)')
        elif typ == 'R_68K_32':
            if imp:
                if struct.unpack_from('>i', img, off)[0] != add:
                    errs.append(f'{what} {off:06X}: import {name}: the word is not the addend {add}')
                sites.append((off, imp[0], imp[1]))
            elif ndx in ('ABS', 'UND'):
                pass                              # an absolute value, or a weak symbol nobody defined (0)
            else:
                struct.pack_into('>I', img, off, (struct.unpack_from('>I', img, off)[0] + base) & 0xFFFFFFFF)
                n += 1
        elif imp:
            errs.append(f'{what} {off:06X}: {typ} to the import {name} (only 32-bit absolute references can be bound)')
        elif typ.startswith('R_68K_PC') or typ in ('R_68K_TLS_LE32', 'R_68K_TLS_LDO32'):
            pass                                  # PC-relative inside the image; TLS: offsets in the task's
                                                  # TLS block, fixed by the static link
        elif ndx not in ('ABS', 'UND'):
            errs.append(f'{what} {off:06X}: {typ} to {name or "?"} cannot be relocated')
    return sites, n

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
