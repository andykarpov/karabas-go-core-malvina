#!/usr/bin/env python3
"""ELF (linked by ld/mvx.ld) -> .mvx program of Malvina.
Header, 32 bytes, big-endian: 'MVX1', load address, entry, image size, bss size, stack top, flags, 0;
flags: 1 (MVX_F_BOOTPIC, О8) when the program defines __mvx_bootpic: it takes the loader's boot screen over
(the OS kernel, include/mv/hw.h MV_BOOT_PIC);
then the image (text, rodata, data) to copy at the load address. The loader copies the image and jumps
to the entry; crt0 clears the bss itself.
usage: mkmvx.py prog.elf prog.mvx [--cross m68k-linux-gnu-]"""
import struct, subprocess, sys, tempfile, os

def main():
    elf, out = sys.argv[1], sys.argv[2]
    cross = 'm68k-linux-gnu-'
    if '--cross' in sys.argv:
        cross = sys.argv[sys.argv.index('--cross') + 1]
    syms = {}
    for line in subprocess.run([cross + 'nm', elf], capture_output=True, text=True, check=True).stdout.splitlines():
        p = line.split()
        if len(p) == 3:
            syms[p[2]] = int(p[0], 16)
    with tempfile.TemporaryDirectory() as d:
        img = os.path.join(d, 'img.bin')
        subprocess.run([cross + 'objcopy', '-O', 'binary', '-R', '.bss', elf, img], check=True)
        data = open(img, 'rb').read()
    load, entry = syms.get('__start_at', 0x010000), syms['_start']   # __start_at: О31, the starter lies high (ld/start.ld)
    bss = syms['__bss_end'] - syms['__bss_start']
    if syms['__bss_start'] != load + len(data):
        # padding between data and bss (alignment): keep the image up to the bss
        data = data.ljust(syms['__bss_start'] - load, b'\0')
    flags = 1 if '__mvx_bootpic' in syms else 0
    hdr = struct.pack('>4s7I', b'MVX1', load, entry, len(data), bss, syms['__stack_top'], flags, 0)
    open(out, 'wb').write(hdr + data)
    print('%s: %d bytes at %06X, entry %06X, bss %d' % (out, len(data), load, entry, bss))

main()
