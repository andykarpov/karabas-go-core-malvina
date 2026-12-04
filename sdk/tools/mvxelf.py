"""О2: ELF reading shared by bind.py (the О0 prototype) and mkmvx2.py (the MVX2 converter): symbols,
relocations of the loaded sections, the image, and the classification of each relocation (relocate)."""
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

def relocate(what, relocs, img, base, imports, errs, offs=None, tls_ok=True):
    """relocate img to base; returns the import sites [(offset, lib, slot)] and the number of words
    relocated (their offsets go to offs, when given)"""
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
                if offs is not None: offs.append(off)
        elif imp:
            errs.append(f'{what} {off:06X}: {typ} to the import {name} (only 32-bit absolute references can be bound)')
        elif typ in ('R_68K_TLS_LE32', 'R_68K_TLS_LDO32') and not tls_ok:
            errs.append(f'{what} {off:06X}: {typ}: TLS data of its own (only the c library has a TLS block)')
        elif typ.startswith('R_68K_PC') or typ in ('R_68K_TLS_LE32', 'R_68K_TLS_LDO32'):
            pass                                  # PC-relative inside the image; TLS: offsets in the task's
                                                  # TLS block, fixed by the static link
        elif ndx not in ('ABS', 'UND'):
            errs.append(f'{what} {off:06X}: {typ} to {name or "?"} cannot be relocated')
    return sites, n

