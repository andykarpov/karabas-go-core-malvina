#!/usr/bin/env python3
"""Malvina OS (О2): the table of the c library, made from picolibc itself.
The names: every symbol a program reaches through picolibc's headers (-aux-info of all of them, under
four sets of feature macros; the symbol a reference really links to, so asm names count: string.h's
GNU basename is __gnu_basename) and every public function of libc.a. Each lands in exactly one bin:
  table   a slot of c: its link alone (as ld does it: os/libc first, then the exec / dos imports,
          libc.a, libgcc) needs nothing missing and no writable data outside TLS beyond the guard's
          ALLOW (tools/libcguard.py), and its prototype keeps the ABI rules (no struct by value,
          callbacks return no pointer and no struct; checked by gcc on the real types, typedefs too)
  static  defined by libcstatic.a: linked into the program (its data is the program's, one per process)
  helpers every function of --helpers (libgcc, vbcc's os/libc/vbcc_rt.S): what compilers call by
          themselves; a slot each, so programs link no copy (an error when one cannot be in c)
  out     a rule of os/libc/table.txt says why; or it is defined nowhere (a call of an OS), needs such a
          call, pulls shared writable data, or no header declares it
Data a program reaches directly ('data' lines of table.txt) is a slot too (constant, or allowed).
Writes the c.def (mklib.py, name-only slots: '<slot> = <name>'), grouped by header in the order of
the headers; with c.lock the published slots keep their numbers, new ones come after. The report
(every name and its bin) goes to <def>.txt.
usage: libcsort.py --def out.def --lock c.lock --rules table.txt --libc libc.a --libgcc libgcc.a
       --own obj... --static libcstatic.a --imp x_imports.ld... --ld os_mvx2.ld --inc picolibc/include
       [--cross PREFIX] [--why name]"""
import os, re, subprocess, sys, tempfile
from collections import defaultdict

sys.dont_write_bytecode = True          # no __pycache__ in the tree
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
DATA = set('BbDdCGgSsVv')
SKIP_HDR = re.compile(r'^(sys/|machine/|bits/|ssp/|regdef|picotls|newlib|stdio-bufio|stdio-posix|stdnoreturn|utmp)')
SYS_HDR = ['sys/stat.h', 'sys/time.h', 'sys/times.h', 'sys/types.h', 'sys/wait.h', 'sys/select.h',
           'sys/resource.h', 'sys/utsname.h', 'sys/file.h', 'sys/auxv.h']


def opts():
    a, opt, multi = sys.argv[1:], {}, ('--own', '--imp', '--ld', '--why', '--helpers')
    for m in multi: opt[m] = []
    key = None
    for x in a:
        if x.startswith('--'): key = x; continue
        if key in multi: opt[key].append(x)
        else: opt[key] = x
    return opt


def members(path, cross):
    """{member: [defined, undefined, writable data outside TLS, functions]} of an archive or an object"""
    m = defaultdict(lambda: [set(), set(), set(), set()])
    tls, cur = defaultdict(set), path
    for l in subprocess.run([cross + 'readelf', '-sW', path], capture_output=True, text=True).stdout.splitlines():
        h = re.match(r'^File: .*\((.*)\)$', l)
        if h: cur = h.group(1); continue
        f = l.split()
        if len(f) >= 8 and f[3] == 'TLS': tls[cur].add(f[7])
    for l in subprocess.run([cross + 'nm', '-A', path], capture_output=True, text=True).stdout.splitlines():
        head, _, rest = l.rpartition(':')
        f = rest.split()
        if len(f) < 2: continue
        typ, name = f[-2], f[-1]
        mem = head.rsplit(':', 1)[-1] if ':' in head else path
        e = m[mem]
        if typ == 'U': e[1].add(name)
        elif typ in 'vw': pass                 # weak undefined: 0 when nobody gives it
        else:
            if typ.isupper(): e[0].add(name)
            if typ in 'TW': e[3].add(name)
            if typ in DATA and name not in tls[mem]: e[2].add(name)
    for e in m.values(): e[1] -= e[0]
    return m


# what a program may define before the headers: each set shows other declarations, and a few names
# reach another symbol (string.h's GNU basename is __gnu_basename, strerror_r of POSIX __xpg_strerror_r)
FEATURES = [[], ['-D_GNU_SOURCE'], ['-D_POSIX_C_SOURCE=200809L'], ['-D_BSD_SOURCE']]
COMMON = ['-D__MALVINA_OS', '-D__STDC_WANT_LIB_EXT1__=1', '-D__STDC_WANT_IEC_60559_BFP_EXT__']


def gcc(src, inc, cross, feat, extra=()):
    gccinc = subprocess.run([cross + 'gcc', '-print-file-name=include'], capture_output=True, text=True).stdout.strip()
    return subprocess.run([cross + 'gcc', '-m68000', '-nostdinc', '-isystem', inc, '-isystem', gccinc] + COMMON + feat +
                          ['-fmax-errors=0', '-fno-diagnostics-show-caret', '-c'] + list(extra) + [src],
                          capture_output=True, text=True, env=dict(os.environ, LC_ALL='C'))


def headers(inc, cross, tmp, feat):
    """under one set of feature macros: {name: (header, line, declaration)} of every function the
    headers declare (-aux-info), and {name: the symbol a program's reference to it links to}"""
    hs = []
    for d, _, fs in os.walk(inc):
        for f in fs:
            h = os.path.relpath(os.path.join(d, f), inc)
            if h.endswith('.h') and not SKIP_HDR.match(h): hs.append(h)
    hs = sorted(hs) + [h for h in SYS_HDR if os.path.exists(os.path.join(inc, h))]
    src = os.path.join(tmp, 'all.c')
    open(src, 'w').write(''.join('#include <%s>\n' % h for h in hs))
    if gcc(src, inc, cross, feat, ['-o', os.devnull]).returncode:   # a header this set cannot use (rpc/xdr.h
        ok = []                                                    # wants BSD's u_int): left out of it
        for h in hs:
            open(src, 'w').write('#include <%s>\n' % h)
            if not gcc(src, inc, cross, feat, ['-o', os.devnull]).returncode: ok.append(h)
        hs = ok
        open(src, 'w').write(''.join('#include <%s>\n' % h for h in hs))
    aux = os.path.join(tmp, 'aux.txt')
    r = gcc(src, inc, cross, feat, ['-o', os.devnull, '-aux-info', aux])
    if r.returncode: sys.exit('libcsort: the headers do not compile (%s):\n%s' % (' '.join(feat), r.stderr[-2000:]))
    decl = {}
    for l in open(aux):
        m = re.match(r'^/\* (.*?):(\d+):\w+ \*/ extern (.*?);( /\*.*\*/)?$', l.strip())   # NF: an inline definition
        if not m: continue
        n = re.search(r'\b(\w+) \(', m.group(3))
        if n and n.group(1) not in decl:
            decl[n.group(1)] = (os.path.relpath(m.group(1), inc), int(m.group(2)), m.group(3))
    # each name referenced from a variable of its own section: the relocation there names the symbol
    names = sorted(decl)
    with open(src, 'w') as f:
        f.write(''.join('#include <%s>\n' % h for h in hs))
        for i, n in enumerate(names): f.write('void *__ref_%d = (void *)(%s);\n' % (i, n))
    obj = os.path.join(tmp, 'refs.o')
    r = gcc(src, inc, cross, feat, ['-fdata-sections', '-w', '-o', obj])
    if r.returncode: sys.exit('libcsort: the reference probe does not compile:\n' + r.stderr[-2000:])
    link, cur = {}, None
    for l in subprocess.run([cross + 'readelf', '-rW', obj], capture_output=True, text=True).stdout.splitlines():
        m = re.match(r"^Relocation section '\.rela\.data\.__ref_(\d+)'", l)
        if m: cur = names[int(m.group(1))]; continue
        f = l.split()
        if cur and len(f) >= 5 and re.match(r'^[0-9a-f]{8}$', f[0]):
            link[cur] = f[4]; cur = None
    for n in names: link.setdefault(n, n)     # inline in the header for gcc: vbcc still calls the name
    return decl, link, hs


def split_top(s):
    out, depth, cur = [], 0, ''
    for c in s:
        if c in '([': depth += 1
        if c in ')]': depth -= 1
        if c == ',' and depth == 0: out.append(cur.strip()); cur = ''
        else: cur += c
    if cur.strip(): out.append(cur.strip())
    return out


def by_value(t):
    return re.search(r'\b(struct|union)\b', t) and '*' not in t


def fnptr(t):
    """'R (*)(A)' -> (R, A) or None"""
    m = re.match(r'^(.*?)\s*\(\*\)\s*\((.*)\)$', t)
    return (m.group(1), m.group(2)) if m and m.group(2).count('(') == m.group(2).count(')') else None


def abi(names, hs, inc, cross, tmp, struct8, feat):
    """the ABI rules on the types as gcc sees them (typedefs too): {name: error}. gcc names the type of
    each function (assigning it to a struct fails), then classifies every result, argument and
    callback result (__builtin_classify_type: 5 pointer, 9 complex, 12 struct, 13 union)"""
    inc_lines = ''.join('#include <%s>\n' % h for h in hs)
    src = os.path.join(tmp, 'abi.c')
    with open(src, 'w') as f:
        f.write(inc_lines + 'struct __abi_probe { int x; };\nvoid __abi(void)\n{\n\tstruct __abi_probe p;\n')
        for n in names: f.write('#line 1 "%s"\n\tp = %s;\n' % (n, n))
        f.write('}\n')
    types, errs, checks = {}, {}, []
    for l in gcc(src, inc, cross, feat, ['-o', os.devnull]).stderr.splitlines():
        m = re.match(r"^(\w+):\d+:\d+: error: incompatible types when assigning to type 'struct __abi_probe' from type '(.*?)'( \{aka '(.*)'\})?$", l)
        if m: types[m.group(1)] = m.group(4) or m.group(2)
    for n in names:
        t = types.get(n)
        if t is None: errs[n] = 'gcc gave no type'; continue
        fp = fnptr(t)
        if not fp: errs[n] = 'cannot read its type "%s" (returns a function?)' % t; continue
        ret, args = fp
        ret = re.sub(r'__attribute__\(\(.*?\)\)\s*', '', ret).strip()
        if n not in struct8: checks.append((n, 'a struct result by value (rule 2)', ret, (9, 12, 13)))
        for a in split_top(args):
            cb = fnptr(a)
            if cb:
                checks.append((n, 'a callback returns a pointer or a struct (rule 3)', cb[0], (5, 9, 12, 13)))
                for x in split_top(cb[1]): checks.append((n, 'a callback takes a struct by value (rule 2)', x, (9, 12, 13)))
            else: checks.append((n, 'a struct argument by value (rule 2)', a, (9, 12, 13)))
    with open(src, 'w') as f:
        f.write(inc_lines)
        for i, (n, what, t, bad) in enumerate(checks):
            if t in ('void', '...', ''): continue
            cond = ' && '.join('__builtin_classify_type(*(__typeof__(%s) *)0) != %d' % (t, b) for b in bad)
            f.write('#line 1 "%d"\n_Static_assert(%s, "");\n' % (i, cond))
    for l in gcc(src, inc, cross, feat, ['-o', os.devnull]).stderr.splitlines():
        m = re.match(r'^(\d+):\d+:\d+: error: (.*)$', l)
        if m:
            n, what, t, _ = checks[int(m.group(1))]
            errs[n] = '%s: %s' % (what, t) if 'static assertion' in m.group(2) else 'gcc: %s (%s)' % (m.group(2), t)
    return errs


def main():
    o = opts()
    cross = o.get('--cross', 'm68k-linux-gnu-')
    tmpd = tempfile.TemporaryDirectory(prefix='libcsort')
    tmp = tmpd.name
    import libcguard
    allow = libcguard.ALLOW
    # the rules
    out_rules, data, struct8 = [], [], set()
    for l in open(o['--rules']):
        l = l.strip()
        if not l or l.startswith('#'): continue
        k, _, rest = l.partition(' ')
        if k == 'out':
            pat, _, why = rest.strip().partition(' ')
            out_rules.append((pat, why.strip(), [0]))
        elif k == 'data': data += rest.split()
        elif k == 'struct8': struct8 |= set(rest.split())
        else: sys.exit('libcsort: %s: cannot read "%s"' % (o['--rules'], l))
    # every symbol a program can reach through the headers, under each set of feature macros; its
    # declaration (the first set that shows it) for the ABI check and the order of the slots
    decl, seen_as, sets = {}, defaultdict(set), []
    for feat in FEATURES:
        d, link, hs = headers(o['--inc'], cross, tmp, feat)
        sets.append((feat, d, link, hs))
        for n, sym in link.items():
            seen_as[sym].add(n)
            decl.setdefault(sym, d[n])
    imports = set()
    for f in o['--imp']: imports |= set(re.findall(r'^(\w+) = 0;', open(f).read(), re.M))
    for f in o['--ld']: imports |= set(re.findall(r'^\s*(\w+)\s*=', open(f).read(), re.M))
    allm, order = {}, []
    for p in o['--own']:
        for k, v in members(p, cross).items(): allm[p] = v; order.append(p)
    st = members(o['--static'], cross)
    static = set().union(*(v[0] for v in st.values()))
    for pre, path in (('libc:', o['--libc']), ('libgcc:', o['--libgcc'])):
        for k, v in members(path, cross).items(): allm[pre + k] = v; order.append(pre + k)
    prov = {}
    for key in order:
        for s in allm[key][0]: prov.setdefault(s, key)

    def closure(sym):
        need, seen, miss, wdata = [sym], set(), set(), defaultdict(set)
        while need:
            s = need.pop()
            if s in imports: continue
            key = prov.get(s)
            if key is None: miss.add(s); continue
            if key in seen: continue
            seen.add(key)
            for d in allm[key][2]:
                if d not in allow: wdata[d].add(key)
            need.extend(allm[key][1])
        return seen, miss, wdata

    if o['--why']:
        for w in o['--why']:
            seen, miss, wd = closure(w)
            print(w, 'by', prov.get(w), '\n  missing:', sorted(miss), '\n  data:', {d: sorted(k) for d, k in wd.items()},
                  '\n  members:', sorted(seen))
        return

    def rule(n):
        for r in out_rules:
            pat, why, used = r
            hit = (pat.startswith('/') and re.search(pat.strip('/'), n)) or \
                  (pat.startswith('decl:') and n in decl and pat[5:].replace('_', ' ') in decl[n][2]) or pat == n
            if hit: used[0] += 1; return why
        return None

    # the helpers compilers call (libgcc's __mulsi3, __adddf3 ...; vbcc's _divs ... in os/libc/vbcc_rt.S):
    # every function of theirs is a slot, after the functions of the headers (no prototype: no ABI
    # check; a program links no copy of them)
    helpers, herr = {}, []
    for p in o['--helpers']:
        g = re.sub(r'^libc_', '', os.path.splitext(os.path.basename(p))[0])
        for v in members(p, cross).values():
            for n in sorted(v[3]):
                if rule(n): continue               # a label inside, a hook libgcc calls: not for programs
                if prov.get(n, '').startswith('libc:'): herr.append('%s (%s): libc.a defines it too' % (n, g))
                helpers.setdefault(n, g)
    for n in helpers:
        if n not in prov: herr.append('%s (%s): not in c (its object is not --own / --libgcc)' % (n, helpers[n]))
        else:
            seen, miss, wd = closure(n)
            if miss: herr.append('%s (%s): needs %s' % (n, helpers[n], ' '.join(sorted(miss))))
            if wd: herr.append('%s (%s): writable data shared by processes: %s' % (n, helpers[n], ' '.join(sorted(wd))))
    for e in herr: print('libcsort: helper ' + e, file=sys.stderr)
    if herr: sys.exit(1)

    pub = {s_ for k, v in allm.items() if k.startswith('libc:') for s_ in v[3] if not s_.startswith('_')}
    names = sorted((set(decl) | pub) - imports - set(helpers))
    bins = {}
    for n in names:
        why = rule(n)
        if why: bins[n] = ('out', why)
        elif n not in decl: bins[n] = ('out', 'declared in no header (picolibc inside, or a header of no program)')
        elif n not in prov and n not in static: bins[n] = ('out', 'nobody defines it (a call of an OS: О3 or later)')
        elif n in static: bins[n] = ('static', '')
        else:
            seen, miss, wd = closure(n)
            if miss: bins[n] = ('out', 'needs ' + ' '.join(sorted(miss)) + ' (no such call in the OS yet)')
            elif wd: bins[n] = ('out', 'writable data shared by processes: ' + ' '.join(sorted(wd)))
            else: bins[n] = ('table', '')
    for d in data:
        if d not in prov: sys.exit('libcsort: data %s: nobody defines it' % d)
    table = [n for n in names if bins[n][0] == 'table']
    errs = {}
    for feat, d, link, hs in sets:                # the declaration each set gives, for its symbol
        vis = sorted(n for n in d if link[n] in table)
        for n, e in abi(vis, hs, o['--inc'], cross, tmp, struct8, feat).items():
            errs.setdefault(link[n], e if link[n] == n else '%s (as %s)' % (e, n))
    for n, e in sorted(errs.items()): print('libcsort: %s: %s (os/libc/table.txt: out, or a rule)' % (n, e), file=sys.stderr)
    unused = [p for p, w, u in out_rules if not u[0]]
    for p in unused: print('libcsort: rule "out %s" matches nothing' % p, file=sys.stderr)
    if errs or unused: sys.exit(1)
    # the slots: the published ones first (c.lock), the rest grouped by header, in the header's order
    lock = [l.split()[2] for l in open(o['--lock'])] if os.path.exists(o.get('--lock', '')) else []
    gone = [n for n in lock if n not in table and n not in data and n not in helpers]
    if gone: sys.exit('libcsort: published slots not in the table any more: ' + ' '.join(gone))
    rest = sorted((n for n in table if n not in lock), key=lambda n: (decl[n][0], decl[n][1]))
    rest += [d for d in data if d not in lock]
    rest += [n for n in helpers if n not in lock]
    slots = lock + rest
    with open(o['--def'], 'w') as f:
        f.write('# generated by tools/libcsort.py from picolibc and os/libc/table.txt: edit those\nlib c 7\n')
        hdr = None
        for i, n in enumerate(slots, 1):
            h = decl[n][0] if n in decl else 'helpers: ' + helpers[n] if n in helpers else 'data'
            if h != hdr and n not in lock: f.write('# %s\n' % h); hdr = h
            f.write('%d = %s\n' % (i, n))
    with open(o['--def'] + '.txt', 'w') as f:
        for k in ('table', 'static', 'out'):
            ns = [n for n in names if bins[n][0] == k]
            f.write('== %s %d\n' % (k, len(ns)))
            for n in ns: f.write('%s%s\n' % (n, ': ' + bins[n][1] if bins[n][1] else ''))
        f.write('== helpers %d\n' % len(helpers))
        for n in helpers: f.write('%s: %s\n' % (n, helpers[n]))
    c = defaultdict(int)
    for n in names: c[bins[n][0]] += 1
    hc = defaultdict(int)
    for g in helpers.values(): hc[g] += 1
    print('libcsort: %d functions of the headers: %d slots, %d static, %d out; %d data slots; helpers: %s' %
          (len(names), c['table'], c['static'], c['out'], len(data), ', '.join('%d of %s' % (k, g) for g, k in hc.items())))


main()
