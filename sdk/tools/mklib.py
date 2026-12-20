#!/usr/bin/env python3
"""О0 prototype: an OS library from its definition file (docs/OS-PLAN.md 3.3).
A .def file: 'lib <name> <id>', then one line per slot: '<slot> <C declaration>' (a function),
'<slot> data <C declaration>' (an object), '<slot> = <name>' (a name only: a library whose header is not
made here, as c: picolibc's headers declare it, tools/libcsort.py checks the ABI rules) or
'<slot> reserved' (a slot left empty: 0 in the table).
'luamod <module>' (О11.2, OS-API 86): the library is the Lua module's (require "<module>" loads it, the searcher of
lib lua, tools/luamods.py): its slot 1 must be 'int luaopen_<module>(lua_State *L)'.
Slots 1..65535. Slots never change: <name>.lock keeps the published lines; a lock line must stay the
same, new slots only after the last one.
Programs reach the library through load-time binding: the program links against import symbols of
value 0 (<name>_imports.ld) with --emit-relocs; every 32-bit reference to one becomes an import (site,
library, slot) and the word at the site keeps the addend (bind.py, the MVX2 loader). The import is
known by its symbol, so any addend works. The same symbols serve gcc and vbcc objects, calls are plain
jsr, data works too. <name>.imp lists them for bind.py: "<symbol> <library id> <slot>".
ABI rules checked here: no struct by value (arguments, results); callbacks return no pointer and no struct.
usage: mklib.py lib.def outdir [--update-lock] [--partial] [--lock file.lock]   -> <name>.h, <name>_table.S, <name>_imports.ld, <name>.imp"""
import os, re, sys

# in the files a program is built with
NOTICE = '/* Malvina SDK: GPL-3.0 with the program exception (a program built with it: any licence), sdk/LICENSE-EXCEPTION.txt */\n'

def split_top(s):
    out, depth, cur = [], 0, ''
    for c in s:
        if c in '([': depth += 1
        if c in ')]': depth -= 1
        if c == ',' and depth == 0:
            out.append(cur.strip()); cur = ''
        else:
            cur += c
    if cur.strip(): out.append(cur.strip())
    return out

def by_value_struct(t):
    return re.search(r'\b(struct|union)\b', t) and '*' not in t

def check_decl(slot, decl, kind, errs):
    if kind == 'data':
        m = re.match(r'^(.*?)\b(\w+)\s*(\[.*\])?$', decl)
        if not m: errs.append(f'slot {slot}: cannot read "{decl}"'); return None
        return m.group(2)
    m = re.match(r'^(.*?)\b(\w+)\s*\((.*)\)$', decl)
    if not m: errs.append(f'slot {slot}: cannot read "{decl}"'); return None
    ret, name, args = m.group(1).strip(), m.group(2), m.group(3)
    if by_value_struct(ret): errs.append(f'slot {slot} {name}: a struct result by value (rule 2)')
    for a in split_top(args):
        fp = re.match(r'^(.*?)\(\s*\*\s*\w*\s*\)\s*\((.*)\)$', a)
        if fp:
            cret = fp.group(1).strip()
            if '*' in cret or by_value_struct(cret):
                errs.append(f'slot {slot} {name}: callback "{a}" returns a pointer or a struct (rule 3)')
            for ca in split_top(fp.group(2)):
                if by_value_struct(ca): errs.append(f'slot {slot} {name}: callback argument "{ca}" is a struct by value (rule 2)')
        elif by_value_struct(a):
            errs.append(f'slot {slot} {name}: argument "{a}" is a struct by value (rule 2)')
    return name

def main():
    src, outdir = sys.argv[1], sys.argv[2]
    update = '--update-lock' in sys.argv
    # the header keeps the order of the file: '# text' lines become comments (the specification),
    # 'include <x>' an #include, '<slot> <declaration>  # text' a declaration with its comment
    lib = None
    luamod = None
    slots, errs, items = [], [], []
    for raw in open(src):
        l = raw.rstrip('\n')
        st = l.strip()
        if not st:
            items.append(('blank', None)); continue
        if st.startswith('#'):
            items.append(('doc', st[1:][1:] if st[1:].startswith(' ') else st[1:])); continue
        if lib is None:
            m = re.match(r'^lib\s+(\w+)\s+(\d+)$', st)
            if not m: sys.exit(f'{src}: first line must be "lib <name> <id>"')
            lib, lid = m.group(1), int(m.group(2))
            if not 1 <= lid <= 255: sys.exit(f'{src}: id 1..255')
            continue
        m = re.match(r'^include\s+(\S+)$', st)
        if m:
            items.append(('include', m.group(1))); continue
        m = re.match(r'^luamod\s+(\w+)$', st)
        if m:
            luamod = m.group(1); continue
        code, _, note = st.partition(' #')
        r = re.match(r'^(\d+)\s+reserved$', code.strip())
        if r:
            slot = int(r.group(1))
            if slot != len(slots) + 1: errs.append(f'slot {slot}: slots go 1, 2, 3 ... without gaps')
            slots.append((slot, 'reserved', '', None))
            continue
        r = re.match(r'^(\d+)\s+=\s+(\w+)$', code.strip())
        if r:
            slot = int(r.group(1))
            if slot != len(slots) + 1: errs.append(f'slot {slot}: slots go 1, 2, 3 ... without gaps')
            slots.append((slot, 'name', r.group(2), r.group(2)))
            items.append(('slot', (slot, 'name', r.group(2), note.strip())))
            continue
        m = re.match(r'^(\d+)\s+(data\s+)?(.+?);?$', code.strip())
        if not m: errs.append(f'cannot read "{st}"'); continue
        slot, kind, decl = int(m.group(1)), 'data' if m.group(2) else 'func', m.group(3).strip()
        if slot != len(slots) + 1: errs.append(f'slot {slot}: slots go 1, 2, 3 ... without gaps')
        if slot > 65535: errs.append(f'slot {slot}: at most 65535')
        name = check_decl(slot, decl, kind, errs)
        slots.append((slot, kind, decl, name))
        items.append(('slot', (slot, kind, decl, note.strip())))
    if lib is None: sys.exit(f'{src}: no "lib <name> <id>" line')
    if luamod and (not slots or slots[0][1] != 'func' or slots[0][3] != f'luaopen_{luamod}'
                   or not re.match(rf'^int\s+luaopen_{luamod}\s*\(\s*lua_State\s*\*\s*L\s*\)$', slots[0][2])):
        errs.append(f'luamod {luamod}: slot 1 must be "int luaopen_{luamod}(lua_State *L)"')
    lock = sys.argv[sys.argv.index('--lock') + 1] if '--lock' in sys.argv else os.path.splitext(src)[0] + '.lock'
    published = [l.rstrip('\n') for l in open(lock)] if os.path.exists(lock) else []
    now = [f'{s} {k} {d}'.rstrip() for s, k, d, n in slots]
    for i, l in enumerate(published):
        if i >= len(now) or now[i] != l:
            errs.append(f'{os.path.basename(lock)}: published slot changed or removed: "{l}"')
    if errs:
        for e in errs: print(f'{src}: {e}', file=sys.stderr)
        sys.exit(1)
    if update:
        open(lock, 'w').write(''.join(l + '\n' for l in now))
    os.makedirs(outdir, exist_ok=True)
    g = lib.upper()
    with open(os.path.join(outdir, f'{lib}.h'), 'w') as f:
        f.write(f'/* {lib}: library id {lid}, generated by mklib.py from {os.path.basename(src)} - edit that file */\n')
        f.write(NOTICE)
        f.write(f'#ifndef {g}_H\n#define {g}_H\n')
        f.write(f'#define {g}_NSLOTS {len(slots)}\n')
        doc = []
        def flush():
            if doc:
                f.write('/* ' + '\n * '.join(doc) + ' */\n' if len(doc) > 1 else f'/* {doc[0]} */\n')
                doc.clear()
        for kind, v in items:
            if kind == 'doc':
                doc.append(v.replace('*/', '* /')); continue
            flush()
            if kind == 'blank': f.write('\n')
            elif kind == 'include': f.write(f'#include {v}\n')
            else:
                s_, k, d, note = v
                if k == 'name':
                    f.write(f'#define {g}_SLOT_{d} {s_}\n'); continue
                f.write(f'{"extern " if k == "data" else ""}{d};\t/* {s_}{": " + note if note else ""} */\n')
        flush()
        f.write(f'#endif\n')
    with open(os.path.join(outdir, f'{lib}_table.S'), 'w') as f:
        f.write(f'| {lib}: the slot table (the library side), generated by mklib.py\n')
        # __lib_table_<lib>: several tables in one image (the kernel's exec and dos); __lib_table (weak):
        # what mkmvx2.py looks for in a library file. --partial: the functions not written yet are weak
        # (an empty slot, 0): the loader refuses a program that imports one.
        f.write(f'\t.section .lib.table,"a"\n\t.global __lib_table_{lib}\n\t.weak __lib_table\n'
                f'\t.set __lib_table, __lib_table_{lib}\n__lib_table_{lib}:\n')
        if '--partial' in sys.argv:
            for s, k, d, n in slots:
                if n: f.write(f'\t.weak\t{n}\n')
        f.write(f'\t.long\t{len(slots)}\t\t| slot 0: the number of slots\n')
        for s, k, d, n in slots:
            f.write(f'\t.long\t{n or 0}\t\t| {s}\n')
    with open(os.path.join(outdir, f'{lib}_imports.ld'), 'w') as f:
        f.write(f'/* {lib}: import symbols of programs (load-time binding, bind.py), generated by mklib.py */\n')
        f.write(NOTICE)
        for s, k, d, n in slots:
            if n: f.write(f'{n} = 0;\t/* library {lid} slot {s} */\n')
    with open(os.path.join(outdir, f'{lib}.imp'), 'w') as f:
        for s, k, d, n in slots:
            if n: f.write(f'{n} {lid} {s}\n')
    print(f'{lib}: {len(slots)} slots, id {lid}')

main()
