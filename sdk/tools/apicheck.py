#!/usr/bin/env python3
"""О0: checks of the OS interface (docs/OS-PLAN.md 3.3) - the headers in os/include/os and the .def files.
 1. ABI rules: fields and prototypes use fixed-width types (no int / long / short / unsigned / enum / bool /
    bitfields); an extensible struct starts with 'uint32_t size;' (else '/* fixed */' on its first line).
 2. Every .def goes through mklib.py (ABI rules of calls, slots) into outdir.
 3. All headers compile with gcc (-std=c11 -pedantic -Werror; picolibc headers need C11 with gcc 13) and vbcc.
 4. The layout of every struct (sizeof, offsetof of each field) is the same under gcc and vbcc: both
    compile a table of them, the bytes of the two objects are compared.
usage: apicheck.py outdir vbcc picolibc-include vbcc-prelude-dir"""
import glob, os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
OS = os.path.join(HERE, '..', 'os')
BAD = re.compile(r'\b(int|long|short|unsigned|signed|enum|bool|_Bool)\b')

def fixed_free(code):
    """the text without the fixed-width type names (so 'int' in 'int32_t' does not count)"""
    return re.sub(r'\bu?int(8|16|32|64)_t\b', '', code)

def structs(text):
    """(name, first line, field names, body) of every 'struct x {' ... '};' (no nesting in these headers)"""
    out = []
    for m in re.finditer(r'(typedef\s+)?struct\s+(\w+)\s*\{([^\n]*)\n(.*?)\n\}', text, re.S):
        name, first, body = m.group(2), m.group(3), m.group(4)
        fields = []
        for line in body.split('\n'):
            code = re.sub(r'/\*.*?\*/', '', line).strip()
            if not code: continue
            code = re.sub(r'\(\s*\*\s*(\w+)\s*\)\s*\(.*\)', r'*\1', code)   # a function pointer: its name
            for part in code.rstrip(';').split(',')[1:] + [code.rstrip(';').split(',')[0]]:
                nm = re.findall(r'(\w+)\s*(\[[^\]]*\])?\s*$', part.strip())
                if nm: fields.append(nm[0][0])
        out.append((name, first, fields, body))
    return out

def main():
    outdir, vbcc, pico, prelude = sys.argv[1:5]
    os.makedirs(outdir, exist_ok=True)
    errs, allstructs = [], []
    headers = sorted(glob.glob(os.path.join(OS, 'include', 'os', '*.h')))
    for h in headers:
        text = open(h).read()
        for name, first, fields, body in structs(text):
            allstructs.append((name, fields))
            for line in body.split('\n'):
                code = fixed_free(re.sub(r'/\*.*?\*/', '', line))
                w = BAD.search(code)
                if w:
                    errs.append(f'{os.path.basename(h)}: struct {name}: "{line.strip()}": {w.group(0)} is not a fixed-width type')
                if re.search(r':\s*\d+\s*;', code):
                    errs.append(f'{os.path.basename(h)}: struct {name}: a bitfield')
            firstfield = next((l.strip() for l in body.split('\n') if re.sub(r'/\*.*?\*/', '', l).strip()), '')
            if 'fixed' not in first and not firstfield.startswith('uint32_t size;'):
                errs.append(f'{os.path.basename(h)}: struct {name}: no "uint32_t size;" first and not marked /* fixed */')
    defs = sorted(glob.glob(os.path.join(OS, 'lib', '*.def')))
    for d in defs:
        for line in open(d):
            code = line.split(' #')[0]
            if re.match(r'^\d+\s', code):
                w = BAD.search(fixed_free(code))
                if w: errs.append(f'{os.path.basename(d)}: "{line.strip()}": {w.group(0)} is not a fixed-width type')
        r = subprocess.run(['python3', os.path.join(HERE, 'mklib.py'), d, outdir], capture_output=True, text=True)
        if r.returncode: errs.append(r.stderr.strip())
    if errs:
        for e in errs: print('apicheck:', e)
        sys.exit(1)
    # 3 + 4: one file that includes everything and tabulates the layouts
    libs = [os.path.splitext(os.path.basename(d))[0] for d in defs]
    c = os.path.join(outdir, 'layout.c')
    with open(c, 'w') as f:
        f.write('#include <stddef.h>\n#include "os/mvx2.h"\n#include "os/sd2svc.h"\n#include "os/sysslot.h"\n')
        for l in libs: f.write(f'#include "{l}.h"\n')
        f.write('unsigned long mv_layout[] = {\n')
        for name, fields in allstructs:
            f.write(f'\tsizeof(struct {name}),\n')
            for fl in fields: f.write(f'\toffsetof(struct {name}, {fl}),\n')
        f.write('\t0x4C41594Ful };\n')
    inc = ['-I' + os.path.join(OS, 'include'), '-I' + outdir]
    g = os.path.join(outdir, 'layout_gcc.o')
    subprocess.run(['m68k-linux-gnu-gcc', '-m68000', '-std=c11', '-pedantic', '-Wall', '-Wextra', '-Werror', '-nostdinc',
                    '-isystem', '/usr/lib/gcc-cross/m68k-linux-gnu/13/include', '-isystem', pico, *inc, '-c', '-o', g, c], check=True)
    # constants that promise to equal picolibc's: checked at compile time
    k = os.path.join(outdir, 'consts.c')
    with open(k, 'w') as f:
        f.write('#include <errno.h>\n#include <fcntl.h>\n#include <stdio.h>\n#include <sys/stat.h>\n'
                '#include "os/types.h"\n#include "os/dos_types.h"\n')
        f.write('#include "os/mvx2.h"\n#include "os/sd2svc.h"\n#include "os/sysslot.h"\n')
        for st, n in (('mvx2_header', 64), ('mvx2_import', 8), ('mvx2_require', 4), ('sd2svc', 512), ('sysstate', 512)):
            f.write(f'_Static_assert(sizeof(struct {st}) == {n}, "struct {st} is not {n} bytes");\n')
        for h in ('types.h', 'dos_types.h'):
            for name in re.findall(r'^#define MV_(E[A-Z]+|O_[A-Z]+|S_IF[A-Z]+|SEEK_[A-Z]+|F_[A-Z]+|FD_CLOEXEC)\s', open(os.path.join(OS, 'include', 'os', h)).read(), re.M):
                want = f'-{name}' if name.startswith('E') else {'O_CLOEXEC': '_FNOINHERIT'}.get(name, name)
                f.write(f'_Static_assert(MV_{name} == {want}, "MV_{name} differs from picolibc {name}");\n')
        f.write('#include <poll.h>\n#include <stddef.h>\n')   # О5.1: libc's poll() passes struct pollfd as it is
        for name in ('IN', 'OUT', 'HUP'):
            f.write(f'_Static_assert(MV_POLL_{name} == POLL{name}, "MV_POLL_{name} differs from picolibc POLL{name}");\n')
        for fld in ('fd', 'events', 'revents'):
            f.write(f'_Static_assert(offsetof(struct mv_pollfd, {fld}) == offsetof(struct pollfd, {fld}), "pollfd.{fld}");\n')
        f.write('_Static_assert(sizeof(struct mv_pollfd) == sizeof(struct pollfd), "pollfd size");\n')
    subprocess.run(['m68k-linux-gnu-gcc', '-m68000', '-std=c11', '-Wall', '-Werror', '-nostdinc',
                    '-isystem', '/usr/lib/gcc-cross/m68k-linux-gnu/13/include', '-isystem', pico, *inc, '-fsyntax-only', k], check=True)
    vs, vo = os.path.join(outdir, 'layout_vbcc.s'), os.path.join(outdir, 'layout_vbcc.o')
    pre = os.path.join(outdir, 'layout_v.c')
    body = open(c).read().replace('unsigned long mv_layout[]', '#undef __offsetof   /* picolibc maps it to offsetof: vbcc needs its own built-in */\nunsigned long mv_layout[]')
    open(pre, 'w').write('#include "vbcc_pre.h"\n' + body)
    r = subprocess.run([vbcc, '-quiet', '-cpu=68000', '-gas', '-elf', '-I' + prelude, '-I' + pico, *inc, pre, '-o=' + vs],
                       capture_output=True, text=True)
    if r.returncode or 'error' in r.stdout + r.stderr:
        print('apicheck: vbcc:', (r.stdout + r.stderr).strip()[:2000]); sys.exit(1)
    subprocess.run(['m68k-linux-gnu-as', '-m68000', '--register-prefix-optional', '-o', vo, vs], check=True)
    def data(o):
        b = os.path.join(outdir, os.path.basename(o) + '.bin')
        subprocess.run(['m68k-linux-gnu-objcopy', '-O', 'binary', '-j', '.data', o, b], check=True)
        return open(b, 'rb').read()
    a, b = data(g), data(vo)
    n = sum(len(f) + 1 for _, f in allstructs)
    if a != b or len(a) != 4 * (n + 1):
        print(f'apicheck: layouts differ between gcc and vbcc ({len(a)} / {len(b)} bytes)')
        i = 0
        for name, fields in allstructs:
            for k, fl in enumerate(['sizeof'] + fields):
                x, y = a[4 * i:4 * i + 4], b[4 * i:4 * i + 4]
                if x != y: print(f'  struct {name} {fl}: gcc {x.hex()} vbcc {y.hex()}')
                i += 1
        sys.exit(1)
    print(f'apicheck: {len(headers)} headers, {len(defs)} libraries, {len(allstructs)} structs, {n} sizes / offsets: gcc = vbcc')

main()
