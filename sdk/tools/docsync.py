#!/usr/bin/env python3
"""docs/SDK.md: its code is the checked files. A line `<!-- file: sdk/examples/hello/hello.c -->` is followed
by a fenced block that must equal that file (sdk make check builds and runs the examples, so the code in the
document compiles and does what the text says).
usage: docsync.py docs/SDK.md [--root REPO]  check: exit 1 and the names of the blocks that differ
       docsync.py docs/SDK.md --update   rewrite the blocks from the files"""
import os, re, sys

MARK = re.compile(r'^<!-- file: (\S+) -->$')
LANG = {'.c': 'c', '.h': 'c', '.S': 'asm', '.mk': 'make', '': 'make', '.sh': 'bash', '.ld': 'ld', '.lua': 'lua', '.bas': 'basic'}

def main():
    doc = sys.argv[1]
    update = '--update' in sys.argv
    # the repository: --root DIR, else the first dir up from the document with docs/ and sdk/
    root = sys.argv[sys.argv.index('--root') + 1] if '--root' in sys.argv else os.path.dirname(os.path.abspath(doc))
    while not (os.path.isdir(os.path.join(root, 'docs')) and os.path.isdir(os.path.join(root, 'sdk'))):
        if os.path.dirname(root) == root:
            print(f'{doc}: no repository (docs/ and sdk/) above it; --root')
            return 1
        root = os.path.dirname(root)
    lines = open(doc, encoding='utf-8').read().split('\n')
    out, bad, i = [], [], 0
    while i < len(lines):
        out.append(lines[i])
        m = MARK.match(lines[i])
        i += 1
        if not m:
            continue
        path = m.group(1)
        text = open(os.path.join(root, path), encoding='utf-8').read().rstrip('\n')
        ext = os.path.splitext(path)[1]
        want = ['```' + LANG.get(ext, ''), *text.split('\n'), '```']
        # the block that is there now: from ``` to the closing ```, or nothing
        have = []
        if i < len(lines) and lines[i].startswith('```'):
            j = i + 1
            while j < len(lines) and lines[j] != '```':
                j += 1
            have = lines[i:j + 1]
            i = j + 1
        if have != want:
            bad.append(path)
        out.extend(want)
    if update:
        open(doc, 'w', encoding='utf-8').write('\n'.join(out))
        print(f'{doc}: {len(bad)} blocks rewritten')
        return 0
    for p in bad:
        print(f'{doc}: the block of {p} differs from the file (docsync.py --update)')
    return 1 if bad else 0

if __name__ == '__main__':
    sys.exit(main())
