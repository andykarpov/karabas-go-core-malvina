#!/usr/bin/env python3
"""О13: the book (docs/book/<lang>/NN-*.md) is whole and its two languages agree.
  - ru and en have the same chapters (file names by their NN- number), each with its book.yaml;
  - a chapter of en has as many headings of each level, tables and code blocks as its ru;
  - links and pictures to files exist (http links and #anchors are not checked);
  - code under `<!-- file: path -->` equals the file (sdk/tools/docsync.py);
  - a table under `<!-- hw: SECTION [#k] -->` is the k-th table (1 by default) of the docs/HW.md section whose `## `
    heading starts with SECTION: in ru the same lines, in en the same rows by their first cell, unless it is Russian words (the register tables
    of the book follow the hardware contract);
  - the API reference (a chapter NN-api.md, both languages) has a block `<!-- api: LIB -->` for every
    sdk/os/lib/LIB.def: its lines that are a code span alone (`...`) are the .def's signatures in slot order,
    each followed by its description (a `:   ` line, not TODO); `--update` writes the signatures from the .def and
    keeps the descriptions and the **group** lines by the function they stand at.
usage: bookcheck.py [book dir]      exit 1 and what is wrong
       bookcheck.py --update        rewrite the ru tables under `<!-- hw: … -->` from docs/HW.md
       bookcheck.py --selftest      each kind of damage to a copy of the book is caught"""
import os, re, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
LANGS = ('ru', 'en')
LINK = re.compile(r'!?\[[^\]]*\]\(([^)\s]+)(?:\s+"[^"]*")?\)')
LIB_ROW = re.compile(r'^\| \d+ \| `(\w+)` \| (\d+) \|')
API_MARK = re.compile(r'^<!-- api: (\w+) -->$')
SIG = re.compile(r'^`(.+)`$')
LIB = os.path.join(HERE, '..', 'os', 'lib')


def def_slots(lib):
    """[(name, signature)] of sdk/os/lib/<lib>.def in slot order; every slot line must parse"""
    out, n = [], 0
    for ln in open(os.path.join(LIB, lib + '.def'), encoding='utf-8'):
        if not re.match(r'^\d+ ', ln):
            continue
        n += 1
        m = re.match(r'^(\d+)\s+([^#]*?\b(\w+)\s*\([^#]*\))\s*(#.*)?$', ln.rstrip('\n'))
        if not m or int(m.group(1)) != n:
            raise SystemExit(f'bookcheck: {lib}.def: a slot line it cannot read: {ln.strip()}')
        out.append((m.group(3), m.group(2).strip()))
    return out


def api_libs():
    return sorted(f[:-4] for f in os.listdir(LIB) if f.endswith('.def'))


def api_block(lines, i):
    """the end of the api block starting after line i: the first line that is not blank, a signature, a
    description (`:   ` and its 4-space continuation) or a **group** line (the prose after it stays the author's);
    trailing blank lines are left outside"""
    j, end = i, i
    while j < len(lines):
        ln = lines[j]
        if ln == '':
            j += 1
            continue
        if SIG.match(ln) or ln.startswith(':   ') or ln.startswith('    ') or ln.startswith('**'):
            j += 1
            end = j
            continue
        break
    return end


def api_blocks(text, update=False):
    """(complaints, the libraries with a block, text with the blocks rewritten when update)"""
    lines, bad, seen, i = text.split('\n'), [], [], 0
    while i < len(lines):
        m = API_MARK.match(lines[i])
        i += 1
        if not m:
            continue
        lib = m.group(1)
        seen.append(lib)
        if lib not in api_libs():
            bad.append(f'api: {lib}: no sdk/os/lib/{lib}.def')
            continue
        want = def_slots(lib)
        j = api_block(lines, i)
        block = lines[i:j]
        sigs, desc, group, pend = [], {}, {}, []
        k = 0
        while k < len(block):
            ln = block[k]
            sm = SIG.match(ln)
            if sm:
                name = re.search(r'\b(\w+)\s*\(', sm.group(1))
                name = name.group(1) if name else sm.group(1)
                sigs.append((name, sm.group(1)))
                d = []
                k += 1
                while k < len(block) and (block[k].startswith(':   ') or (d and block[k].startswith('    '))):
                    d.append(block[k])
                    k += 1
                desc[name] = d
                if pend:
                    group[name] = pend
                    pend = []
                continue
            if ln.startswith('**'):
                pend.append(ln)
            k += 1
        if update:
            out = ['']
            for name, sig in want:
                if name in group:
                    out += group[name] + ['']
                out += ['`' + sig + '`'] + (desc.get(name) or [':   TODO']) + ['']
            out.pop()                    # the blank after the block is the text's own
            lines[i:j] = out
            i = i + len(out)
            continue
        if sigs != want:
            have = {n for n, _ in sigs}
            miss = [n for n, _ in want if n not in have]
            diff = [n for (n, s) in want if n in have and s != dict(sigs)[n]]
            more = [n for n, _ in sigs if n not in dict(want)]
            bad.append(f'api: {lib}: not the .def\'s signatures in order'
                       + (f'; missing {", ".join(miss)}' if miss else '')
                       + (f'; differ {", ".join(diff)}' if diff else '')
                       + (f'; not in the .def {", ".join(more)}' if more else ''))
        for name, _ in sigs:
            d = desc.get(name)
            if not d or d[0].strip() in (':', ': TODO', ':   TODO') or 'TODO' in d[0]:
                bad.append(f'api: {lib}: {name} has no description')
    return bad, seen, '\n'.join(lines)


HW_MARK = re.compile(r'^<!-- hw: (.+?)(?: #(\d+))? -->$')


def hw_table(section, k):
    """the k-th table of the docs/HW.md section `## SECTION…` (its lines), or None"""
    lines = open(os.path.join(REPO, 'docs', 'HW.md'), encoding='utf-8').read().split('\n')
    start = next((i for i, ln in enumerate(lines) if ln.startswith('## ' + section)), None)
    if start is None:
        return None
    tables, cur = [], None
    for ln in lines[start + 1:]:
        if ln.startswith('## '):
            break
        if ln.startswith('|'):
            if cur is None:
                cur = []
                tables.append(cur)
            cur.append(ln)
        else:
            cur = None
    return tables[k - 1] if k <= len(tables) else None


def first_cells(table):
    return [ln.split('|')[1].strip() for ln in table[2:]]


def hw_tables(text, lang, update=False):
    """(complaints, text with the ru tables rewritten when update)"""
    lines, bad, i = text.split('\n'), [], 0
    while i < len(lines):
        m = HW_MARK.match(lines[i])
        i += 1
        if not m:
            continue
        want = hw_table(m.group(1), int(m.group(2) or 1))
        if want is None:
            bad.append(f'hw: {m.group(1)}: no such table in docs/HW.md')
            continue
        j = i
        while j < len(lines) and lines[j] == '':
            j += 1
        k = j
        while k < len(lines) and lines[k].startswith('|'):
            k += 1
        have = lines[j:k]
        if lang == 'ru' and update:
            lines[i:k] = [''] + want + ([''] if k < len(lines) and lines[k] != '' else [])
            continue
        if lang == 'ru' and have != want:
            bad.append(f'hw: {m.group(1)}: the table differs from docs/HW.md')
        if lang == 'en' and (len(have) != len(want) or any(
                a != b for a, b in zip(first_cells(have), first_cells(want)) if not re.search('[а-яё]', b, re.I))):
            bad.append(f'hw: {m.group(1)}: the rows differ from docs/HW.md')
    return bad, '\n'.join(lines)


def chapters(d):
    return sorted(f for f in os.listdir(d) if re.match(r'\d\d-.*\.md$', f)) if os.path.isdir(d) else []


def shape(text):
    """headings per level, tables, code blocks - outside code blocks"""
    h, tables, code, inside, prev_table = {}, 0, 0, False, False
    for ln in text.split('\n'):
        if ln.startswith('```'):
            if not inside:
                code += 1
            inside = not inside
            continue
        if inside:
            continue
        m = re.match(r'(#+) ', ln)
        if m:
            h[len(m.group(1))] = h.get(len(m.group(1)), 0) + 1
        is_table = ln.startswith('|')
        if is_table and not prev_table:
            tables += 1
        prev_table = is_table
    return h, tables, code


def check(book):
    bad = []
    names = {L: chapters(os.path.join(book, L)) for L in LANGS}
    num = {L: {f[:2]: f for f in names[L]} for L in LANGS}
    if not names['ru']:
        bad.append('no chapters in ru')
    for L in LANGS:
        if not os.path.isfile(os.path.join(book, L, 'book.yaml')):
            bad.append(f'{L}/book.yaml: missing')
    for n in sorted(set(num['ru']) | set(num['en'])):
        if n not in num['ru'] or n not in num['en']:
            have = 'ru' if n in num['ru'] else 'en'
            bad.append(f'chapter {n} ({num[have][n]}): only in {have}')
            continue
        texts = {L: open(os.path.join(book, L, num[L][n]), encoding='utf-8').read() for L in LANGS}
        sr, se = shape(texts['ru']), shape(texts['en'])
        for what, a, b in (('headings', sr[0], se[0]), ('tables', sr[1], se[1]), ('code blocks', sr[2], se[2])):
            if a != b:
                bad.append(f'chapter {n}: {what} ru {a} != en {b}')
    for L in LANGS:
        for f in names[L]:
            path = os.path.join(book, L, f)
            text = open(path, encoding='utf-8').read()
            body = re.sub(r'```.*?```', '', text, flags=re.S)
            for target in LINK.findall(body):
                if re.match(r'[a-z]+:', target) or target.startswith('#'):
                    continue
                if not os.path.exists(os.path.join(book, L, target.split('#')[0])):
                    bad.append(f'{L}/{f}: no file {target}')
            bad += [f'{L}/{f}: {b}' for b in hw_tables(text, L)[0]]
            if '<!-- file: ' in text:
                r = subprocess.run([sys.executable, os.path.join(HERE, 'docsync.py'), path, '--root', REPO],
                                   capture_output=True, text=True)
                if r.returncode:
                    bad.append(r.stdout.strip())
    # the slots of every .def parse (a line it cannot read stops the check)
    total = sum(len(def_slots(lib)) for lib in api_libs())
    lines = sum(1 for lib in api_libs() for ln in open(os.path.join(LIB, lib + '.def'), encoding='utf-8')
                if re.match(r'^\d+ ', ln))
    if total != lines:
        bad.append(f'api: {total} slots read of {lines}')
    # a library table row "| number | `lib` | functions |": the count of a lib with a .def is its slots
    counts = {lib: len(def_slots(lib)) for lib in api_libs()}
    for L in LANGS:
        for f in names[L]:
            for ln in open(os.path.join(book, L, f), encoding='utf-8'):
                m = LIB_ROW.match(ln)
                if m and m.group(1) in counts and int(m.group(2)) != counts[m.group(1)]:
                    bad.append(f'{L}/{f}: {m.group(1)}: {m.group(2)} functions, its .def has {counts[m.group(1)]}')
    for L in LANGS:
        api = [f for f in names[L] if f.endswith('-api.md')]
        if not api:
            continue
        b, seen, _ = api_blocks(open(os.path.join(book, L, api[0]), encoding='utf-8').read())
        bad += [f'{L}/{api[0]}: {x}' for x in b]
        for lib in api_libs():
            if lib not in seen:
                bad.append(f'{L}/{api[0]}: api: no block for {lib}.def')
    return bad


def selftest(book):
    """each damage must give a complaint; the book as it is - none"""
    def damaged(fn):
        t = tempfile.mkdtemp()
        try:
            c = os.path.join(t, 'book')
            shutil.copytree(book, c)
            fn(c)
            return check(c)
        finally:
            shutil.rmtree(t)

    def edit(path, old, new):
        s = open(path, encoding='utf-8').read()
        assert old in s, (path, old)
        open(path, 'w', encoding='utf-8').write(s.replace(old, new, 1))

    def drop_table(path):
        s = open(path, encoding='utf-8').read()
        open(path, 'w', encoding='utf-8').write(re.sub(r'\n(\|[^\n]*\n)+', '\n', s, count=1))

    def hw_damage(d):                    # the last row of the first table under a hw mark goes
        for f in chapters(d):
            p = os.path.join(d, f)
            s = open(p, encoding='utf-8').read()
            m = re.search(r'<!-- hw: [^\n]*-->\n\n(\|[^\n]*\n)+', s)
            if m:
                last = m.group(1)
                open(p, 'w', encoding='utf-8').write(s[:m.end() - len(last)] + s[m.end():])
                return

    def api_damage(d, how):              # in the API chapter: a signature dropped or changed
        f = [f for f in chapters(d) if f.endswith('-api.md')]
        if not f:
            return
        p = os.path.join(d, f[0])
        s = open(p, encoding='utf-8').read()
        if how == 'drop':
            s = re.sub(r'\n`[^`\n]*mv_open\([^\n]*`\n:[^\n]*\n', '\n', s, count=1)
        elif how == 'change':
            s = s.replace('`int32_t mv_open(const char *path', '`int32_t mv_open(const char *name', 1)
        else:
            s = re.sub(r'(\n`[^`\n]*mv_close\([^\n]*`\n):[^\n]*\n', r'\1:   TODO\n', s, count=1)
        open(p, 'w', encoding='utf-8').write(s)

    first = chapters(os.path.join(book, 'en'))[0]
    cases = {
        'a slot dropped from the ru API': lambda c: api_damage(os.path.join(c, 'ru'), 'drop'),
        'a signature changed in the en API': lambda c: api_damage(os.path.join(c, 'en'), 'change'),
        'a function with no description': lambda c: api_damage(os.path.join(c, 'ru'), 'todo'),
        'a function count differs from its .def': lambda c: edit(
            os.path.join(c, 'en', [f for f in chapters(os.path.join(c, 'en')) if f.startswith('05')][0]),
            '| `dos` | 43 |', '| `dos` | 44 |'),
        'a chapter only in ru': lambda c: os.remove(os.path.join(c, 'en', first)),
        'en book.yaml missing': lambda c: os.remove(os.path.join(c, 'en', 'book.yaml')),
        'a heading lost in en': lambda c: edit(os.path.join(c, 'en', first), '\n## ', '\n'),
        'a table lost in en': lambda c: drop_table(os.path.join(c, 'en', first)),
        'a code block more in en': lambda c: edit(os.path.join(c, 'en', first), '\n## ', '\n```\nx\n```\n\n## '),
        'a missing picture': lambda c: edit(os.path.join(c, 'ru', first), '\n## ', '\n![x](../img/none.png)\n\n## '),
        'a register table differs from HW.md': lambda c: hw_damage(os.path.join(c, 'ru')),
        'an en register table lost a row': lambda c: hw_damage(os.path.join(c, 'en')),
        'code differs from its file': lambda c: edit(os.path.join(c, 'ru', first), '\n## ',
                                                     '\n<!-- file: sdk/tools/mkbook.sh -->\n```bash\nx\n```\n\n## '),
    }
    fails = 0
    base = check(book)
    if base:
        print('selftest: the book itself is not clean:', *base, sep='\n  ')
        fails += 1
    for name, fn in cases.items():
        if not damaged(fn):
            print(f'selftest: {name}: NOT CAUGHT')
            fails += 1
    # --update rewrites only the signatures: a paragraph right after a block stays, the book stays the same
    for L in LANGS:
        for f in [f for f in chapters(os.path.join(book, L)) if f.endswith('-api.md')]:
            text = open(os.path.join(book, L, f), encoding='utf-8').read()
            if api_blocks(text, update=True)[2] != text:
                print(f'selftest: --update changes {L}/{f}')
                fails += 1
            ln = text.split('\n')
            i = next(k for k, x in enumerate(ln) if API_MARK.match(x)) + 1
            j = api_block(ln, i)
            ln[j:j] = ['', 'PROSE-AFTER-BLOCK']
            if 'PROSE-AFTER-BLOCK' not in api_blocks('\n'.join(ln), update=True)[2]:
                print(f'selftest: --update loses the text after an API block ({L}/{f})')
                fails += 1
    if not fails:
        print(f'bookcheck selftest: {len(cases)} kinds of damage caught, --update keeps the text')
    return fails


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    book = args[0] if args else os.path.join(HERE, '..', '..', 'docs', 'book')
    if '--update' in sys.argv:
        d = os.path.join(book, 'ru')
        for f in chapters(d):
            p = os.path.join(d, f)
            text = open(p, encoding='utf-8').read()
            new = hw_tables(text, 'ru', update=True)[1]
            if new != text:
                open(p, 'w', encoding='utf-8').write(new)
                print(f'bookcheck: {p}: tables rewritten from docs/HW.md')
        for L in LANGS:
            d = os.path.join(book, L)
            for f in chapters(d):
                p = os.path.join(d, f)
                text = open(p, encoding='utf-8').read()
                new = api_blocks(text, update=True)[2]
                if new != text:
                    open(p, 'w', encoding='utf-8').write(new)
                    print(f'bookcheck: {p}: the API signatures written from sdk/os/lib/*.def')
    if '--selftest' in sys.argv:
        return 1 if selftest(book) else 0
    bad = check(book)
    for b in bad:
        print('bookcheck:', b)
    if not bad:
        n = len(chapters(os.path.join(book, 'ru')))
        print(f'docs/book: {n} chapters, ru = en, links and code ok')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
