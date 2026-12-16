#!/usr/bin/env python3
"""О11.2: micromod with its state in a structure (os/script/mmod.c, mmod.h) for the library script: a library has no
writable data (OS-API 86), so micromod's file-scope variables become the fields of struct mm and every function
takes it first (struct mm *M). Made from third_party/micromod-20260303/micromod.c, which stays unchanged (apps/play
links it as it is). The names: micromod_* -> mm_*. Run again after an update of micromod:
    mkmmod.py <micromod.c> <mmod.c> <mmod.h>"""
import re
import sys

src, out_c, out_h = sys.argv[1:4]
s = open(src).read()

# the types and the state: from "struct note" to the first function
types_at = s.index('struct note {')
types_end = s.index('static const unsigned short fine_tuning')
types = s[types_at:types_end]
state_at = s.index('static signed char *module_data;')
state_end = s.index('#if defined( __m68k__ )', state_at)
state = s[state_at:state_end]
k_at = s.index('static short vol_table')
k_end = s.index('#endif', k_at)
kstate = s[k_at:k_end]

decl = re.compile(r'static ([^;]*?)\s*([*\w][^;]*);')
fields, names = [], []
for line in (state + kstate).splitlines():
    line = line.strip()
    if not line.startswith('static '):
        continue
    body = line[len('static '):].rstrip(';')
    m = re.match(r'((?:unsigned |signed )?\w+(?: \w+)?)\s+(.*)', body)
    base, rest = m.group(1), m.group(2)
    for v in [x.strip() for x in rest.split(',')]:
        name = re.match(r'\**\s*(\w+)', v).group(1)
        names.append(name)
    fields.append('\t' + line[len('static '):])

head = s[:types_at]
code = s[types_at:].replace(types, '').replace(state, '').replace(kstate, '')

# functions: their definitions at the start of a line
fdef = re.compile(r'^((?:static )?(?:inline )?(?:const )?[\w ]+?\**\s*\**)(\w+)\(\s*([^)]*)\)\s*\{', re.M)
funcs = [m.group(2) for m in fdef.finditer(code) if m.group(2) not in ('mul16', 'mulu_16_32')]

def add_param(m):
    name = m.group(2)
    if name in ('mul16', 'mulu_16_32'):
        return m.group(0)
    p = m.group(3).strip()
    p = '@MM@' if p in ('', 'void') else '@MM@, ' + p
    return '%s%s@DEF@( %s ) {' % (m.group(1), name, p)
code = fdef.sub(add_param, code)
for f in funcs:   # the calls (the definitions are marked @DEF@ until now)
    code = re.sub(r'(?<![\w])%s\((\s*)(\)?)' % f, lambda m: '%s( M )' % f if m.group(2) else '%s( M, ' % f, code)
code = code.replace('@DEF@', '').replace('@MM@', 'struct mm *M')

# a function's local of a state's name (calculate_num_patterns' num_patterns, pattern): l_<name> in that function
parts = re.split(r'(?m)(?=^(?:static |const |long |void |short ).*\) \{$)', code)
local = re.compile(r'(?m)^\s+(?:unsigned |signed )?(?:long|short|char|int)\s+([^;(]+);')
for i, part in enumerate(parts):
    shadow = set()
    for m in local.finditer(part):
        for v in m.group(1).split(','):
            n = re.match(r'\s*\**\s*(\w+)', v).group(1)
            if n in names:
                shadow.add(n)
    for n in shadow:
        part = re.sub(r'(?<![\w.>])%s\b' % n, 'l_' + n, part)
    parts[i] = part
code = ''.join(parts)
code = code.replace('micromod_', 'mm_')

protos = '\n'.join(m.group(0)[:-2].rstrip() + ';' for m in re.finditer(r'(?m)^(?!static)(?:const )?[\w]+\*? ?\*?mm_\w+\( [^)]*\) \{$', code))
macros = ''.join('#define %s (M->%s)\n' % (n, n) for n in names)
hdr = '''/* Malvina OS: micromod with its state in a structure (О11.2, made by tools/mkmmod.py from
 * third_party/micromod-20260303/micromod.c: karabas: the file's variables are struct mm's fields; every function takes
 * it first; micromod_* are mm_*). (C) Martin Cameron, BSD 3-clause (third_party/micromod-20260303/licence.txt). */
#ifndef OS_SCRIPT_MMOD_H
#define OS_SCRIPT_MMOD_H
#define MAX_CHANNELS 16

%s
struct mm {
%s
};

%s
#endif
''' % (types.strip() + '\n', '\n'.join(fields), protos)
head = head.replace('#include "micromod.h"', '#include "mmod.h"').replace('#define MAX_CHANNELS 16\n', '')
c = ('/* Malvina OS: micromod with its state in struct mm (О11.2): made by tools/mkmmod.py from\n'
     ' * third_party/micromod-20260303/micromod.c - do not edit, run the tool. */\n'
     + head + '/* karabas: the state of the player: struct mm (mmod.h), the caller\'s */\n' + macros + code)
open(out_c, 'w').write(c)
open(out_h, 'w').write(hdr)
print('mkmmod: %d fields, %d functions' % (len(names), len(funcs)))
