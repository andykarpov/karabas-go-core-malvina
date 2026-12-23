#!/usr/bin/env python3
"""О2: ELF (linked at 0 with --emit-relocs, ld/os_mvx2.ld) -> MVX2 (os/include/os/mvx2.h).
Every relocation of the image is classified as bind.py does (mvxelf.relocate): a 32-bit word to an
import symbol of an OS library (the .imp files of mklib.py) -> an import (site, library, slot; the word
keeps the addend); to an absolute or undefined weak symbol -> left; to the image -> a relocation
(word += base); anything else -> an error. 'requires' lists every library an import uses, with the
highest slot of it that is used (О28, OS-API 96): so a program starts on every system that has what it calls.
usage: mkmvx2.py in.elf out.mvx [--imp lib.imp ...] [--lib ID] [--stack BYTES] [--os MAJ.MIN]
                 [--name TEXT] [--version TEXT] [--opens TEXT] [--gui] [--resident] [--tls] [--icon PICTURE] [--group GROUP] [--cross m68k-linux-gnu-]
--opens: the files it opens (OS-API 61 р), the third string: "txt md:open lua sh:run" (extensions:verb groups;
verbs open / show / run).
--icon: the program's icon (correction 52) from one picture: 48 x 48 and 40 x 40 ARGB4444 (each channel >> 4)
after the strings; a picture of another size is scaled (Lanczos).
--group: the program's group in the sign's menu (OS-API 101): internet, media or utilities; none: in the list itself.
--tls: the file may have TLS data (the c library: its template is the TLS block of every task).
A library (--lib ID): its slot table is __lib_table, its init (if any) __lib_init; a program: _start."""
import struct, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mvxelf import arg, elf_info, relocate

def args(name):
    return [sys.argv[i + 1] for i, a in enumerate(sys.argv) if a == name]

def icon_bytes(path):
    from PIL import Image
    im = Image.open(path).convert('RGBA')
    out = b''
    for n in (48, 40):
        a = im if im.size == (n, n) else im.resize((n, n), Image.LANCZOS)
        out += b''.join(struct.pack('>H', (A >> 4) << 12 | (r >> 4) << 8 | (g >> 4) << 4 | b >> 4) for r, g, b, A in a.getdata())
    assert len(out) == 48 * 48 * 2 + 40 * 40 * 2
    return out

def main():
    src, out = sys.argv[1:3]
    cross = arg('--cross', 'm68k-linux-gnu-')
    lib_id = int(arg('--lib', '0'))
    imports = {}
    for f in args('--imp'):
        for line in open(f):
            name, lid, slot = line.split()
            imports[name] = (int(lid), int(slot))
    syms, relocs, img = elf_info(cross, src)
    errs, offs = [], []
    def sym(name, need=True):
        if name in syms and syms[name][1] not in ('UND',): return syms[name][0]
        if need: errs.append(f'no symbol {name}')
        return 0
    tls_ok = '--tls' in sys.argv                 # the c library only: its block is every task's TLS
    sites, n = relocate(os.path.basename(src), relocs, img, 0, imports, errs, offs, tls_ok)
    if not tls_ok and sym('__tls_size', False):
        errs.append(f'a TLS template of {sym("__tls_size", False)} bytes (__thread data): only the c library (--tls) may have one')
    bss_start, bss_end = sym('__bss_start'), sym('__bss_end')
    if len(img) < bss_start < len(img) + 16:     # an aligned bss (vbcc: 16): the gap goes into the image
        img = img + bytes(bss_start - len(img))
    if bss_start != len(img):
        errs.append(f'the bss starts at {bss_start:X}, the image ends at {len(img):X} (ld/os_mvx2.ld?)')
    if lib_id:
        entry, table = sym('__lib_init', False), sym('__lib_table')
        if not 1 <= lib_id <= 255: errs.append('--lib: 1..255')
    else:
        entry, table = sym('_start'), 0
    if errs:
        for e in errs: print('mkmvx2:', e, file=sys.stderr)
        sys.exit(1)
    flags = (1 if lib_id else 0) | (2 if '--gui' in sys.argv else 0) | (4 if '--resident' in sys.argv else 0)
    maj, mnr = (int(x) for x in arg('--os', '0.1').split('.'))
    strings = (arg('--name', os.path.splitext(os.path.basename(out))[0]).encode() + b'\0'
               + arg('--version', '').encode() + b'\0')
    opens = arg('--opens', '')
    if opens:
        for g in opens.split(':')[1:]:
            v = g.split()[0] if g.split() else ''
            if v not in ('open', 'show', 'run'):
                print('mkmvx2: --opens: verbs are open / show / run:', repr(opens), file=sys.stderr); sys.exit(1)
        if len(opens.encode()) > 255:
            print('mkmvx2: --opens: at most 255 bytes', file=sys.stderr); sys.exit(1)
        strings += opens.encode() + b'\0'
    groups = {'': 0, 'internet': 1, 'media': 2, 'utilities': 3}      # MVX2_G_*
    group = arg('--group', '')
    if group not in groups or (group and lib_id):
        print('mkmvx2: --group: internet, media or utilities, of a program:', repr(group), file=sys.stderr); sys.exit(1)
    strings = strings.ljust((len(strings) + 3) & ~3, b'\0')
    img = bytes(img).ljust((len(img) + 3) & ~3, b'\0')    # the relocations after it stay aligned
    top = {}                                     # О28 (OS-API 96): the highest slot it uses, not the library's last
    for _, lid, slot in sites: top[lid] = max(top.get(lid, 0), slot)
    req = sorted(top)
    icon = icon_bytes(arg('--icon', '')) if arg('--icon', '') else b''
    icon_at = 64 + len(img) + 4 * len(offs) + 8 * len(sites) + 4 * len(req) + len(strings) if icon else 0
    hdr = struct.pack('>IHHIIIIIIIIIHBBII2I', 0x4D565832, 1, flags, 64, len(img), bss_end - bss_start,
                      int(arg('--stack', '0'), 0), entry, len(offs), len(sites), len(req), len(strings),
                      maj << 8 | mnr, lib_id, groups[group], table, 0, icon_at, 0)
    assert len(hdr) == 64
    body = b''.join(struct.pack('>I', o) for o in sorted(offs))
    body += b''.join(struct.pack('>IBBH', s, lid, 0, slot) for s, lid, slot in sorted(sites))
    body += b''.join(struct.pack('>BBH', lid, 0, top[lid]) for lid in req)
    open(out, 'wb').write(hdr + img + body + strings + icon)
    print(f'mkmvx2: {out}: {len(img)} bytes + bss {bss_end - bss_start}, {len(offs)} relocations, '
          f'{len(sites)} imports from {len(req)} libraries')

main()
