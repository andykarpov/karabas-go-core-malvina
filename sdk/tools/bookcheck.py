#!/usr/bin/env python3
"""О13: the book (docs/book/<lang>/NN-*.md) is whole and its two languages agree.
  - ru and en have the same chapters (file names by their NN- number), each with its book.yaml;
  - a chapter of en has as many headings of each level, tables and code blocks as its ru;
  - links and pictures to files exist (http links and #anchors are not checked);
  - code under `<!-- file: path -->` equals the file (sdk/tools/docsync.py);
  - the API reference (a chapter NN-api.md) names every slot of every sdk/os/lib/*.def.
usage: bookcheck.py [book dir]      exit 1 and what is wrong
       bookcheck.py --selftest      each kind of damage to a copy of the book is caught"""
import os, re, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
LANGS = ('ru', 'en')
LINK = re.compile(r'!?\[[^\]]*\]\(([^)\s]+)(?:\s+"[^"]*")?\)')
DEF_SLOT = re.compile(r'^\d+\s+.*?\b(\w+)\s*\(')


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
            if '<!-- file: ' in text:
                r = subprocess.run([sys.executable, os.path.join(HERE, 'docsync.py'), path, '--root', REPO],
                                   capture_output=True, text=True)
                if r.returncode:
                    bad.append(r.stdout.strip())
    lib = os.path.join(HERE, '..', 'os', 'lib')
    for L in LANGS:
        api = [f for f in names[L] if f.endswith('-api.md')]
        if not api:
            continue
        text = open(os.path.join(book, L, api[0]), encoding='utf-8').read()
        for d in sorted(os.listdir(lib)):
            if not d.endswith('.def'):
                continue
            for ln in open(os.path.join(lib, d), encoding='utf-8'):
                m = DEF_SLOT.match(ln)
                if m and not re.search(r'\b' + m.group(1) + r'\b', text):
                    bad.append(f'{L}/{api[0]}: no {m.group(1)} ({d})')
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

    first = chapters(os.path.join(book, 'en'))[0]
    cases = {
        'a chapter only in ru': lambda c: os.remove(os.path.join(c, 'en', first)),
        'en book.yaml missing': lambda c: os.remove(os.path.join(c, 'en', 'book.yaml')),
        'a heading lost in en': lambda c: edit(os.path.join(c, 'en', first), '\n## ', '\n'),
        'a table lost in en': lambda c: drop_table(os.path.join(c, 'en', first)),
        'a code block more in en': lambda c: edit(os.path.join(c, 'en', first), '\n## ', '\n```\nx\n```\n\n## '),
        'a missing picture': lambda c: edit(os.path.join(c, 'ru', first), '\n## ', '\n![x](../img/none.png)\n\n## '),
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
    if not fails:
        print(f'bookcheck selftest: {len(cases)} kinds of damage caught')
    return fails


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    book = args[0] if args else os.path.join(HERE, '..', '..', 'docs', 'book')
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
