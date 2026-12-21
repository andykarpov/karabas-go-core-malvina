#!/usr/bin/env python3
"""Malvina OS (OS-API 61, О6.3): a program's catalog checked against its code (os/include/l10n.h).
  catcheck.py <lang> <catalog.cat> <source.c>... [--update]
The code's texts: T(n, "…"), TS(n, "…"), P(n, k, "one", "other") (n one, n + 1 other, and for ru / uk / be n + 2 many).
Checked: a number has one English text in the code; T / P numbers do not overlap; each code number is in the catalog
(none missing), each catalog number is in the code (none unused); over each catalog line its English as a remark
("# Open"), the same as the code's now (none stale); the printf conversions of a translation the same, in order, as
the English's; blanks at the ends the same. --update: the catalog written again in the code's order, the translations
kept, the missing ones as "#TODO <n> <English>" remarks (still errors)."""
import re
import sys

SLAVIC = ('ru', 'uk', 'be', 'ol', 'zm')


def c_unescape(body):
    out, i, b = bytearray(), 0, body.encode('utf-8')
    simple = {ord('n'): 10, ord('t'): 9, ord('r'): 13, ord('\\'): 92, ord('"'): 34, ord("'"): 39, ord('0'): 0,
              ord('a'): 7, ord('b'): 8, ord('f'): 12, ord('v'): 11, ord('?'): 63}
    while i < len(b):
        c = b[i]
        if c != 92:
            out.append(c)
            i += 1
            continue
        i += 1
        c = b[i]
        if c == ord('x'):
            j = i + 1
            while j < len(b) and chr(b[j]) in '0123456789abcdefABCDEF':
                j += 1
            out.append(int(b[i + 1:j], 16) & 255)
            i = j
        elif chr(c) in '01234567' and not (c == ord('0') and (i + 1 >= len(b) or chr(b[i + 1]) not in '01234567')):
            j = i
            while j < len(b) and j < i + 3 and chr(b[j]) in '01234567':
                j += 1
            out.append(int(b[i:j], 8) & 255)
            i = j
        else:
            out.append(simple[c])
            i += 1
    return bytes(out)


STR = r'((?:"(?:[^"\\\n]|\\.)*"\s*)+)'
RE_T = re.compile(r'\b(T|TS)\(\s*(\d+)\s*,\s*' + STR + r'\)')
RE_P = re.compile(r'\bP\(\s*(\d+)\s*,[^,"]+,\s*' + STR + r',\s*' + STR + r'\)')
RE_ANY = re.compile(r'\b(T|TS|P)\(\s*(\d+)')


def lit(s):
    """adjacent literals joined as the compiler joins them: the bytes first ("\\xC2\\xA0" "B")"""
    return b''.join(c_unescape(m) for m in re.findall(r'"((?:[^"\\\n]|\\.)*)"', s)).decode('utf-8')


def strip_comments(s):
    """the comments blanked (the lines kept), not inside strings and characters"""
    tok = re.compile(r'"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)*\'|/\*.*?\*/|//[^\n]*', re.S)
    return tok.sub(lambda m: m.group(0) if m.group(0)[0] in '"\'' else re.sub(r'[^\n]', ' ', m.group(0)), s)


def code_texts(lang, sources, err):
    texts, where, kinds = {}, {}, {}

    def put(n, t, w, kind):
        if n in texts and texts[n] != t:
            err('%s: %d is "%s" here, "%s" at %s' % (w, n, t, texts[n], where[n]))
        if n in kinds and kinds[n] != kind:
            err('%s: %d used by T and by P' % (w, n))
        texts.setdefault(n, t)
        where.setdefault(n, w)
        kinds[n] = kind
    for src in sources:
        s = strip_comments(open(src, encoding='utf-8').read())
        found = set()
        for m in re.finditer(r'\\x[0-9A-Fa-f]{3,}', s):   # "\xA0B": one escape in C, not \xA0 and B
            err('%s:%d: a hex escape of 3+ digits (split the literal: "\\xC2\\xA0" "B")' % (src, s.count('\n', 0, m.start()) + 1))
        for m in RE_T.finditer(s):
            w = '%s:%d' % (src, s.count('\n', 0, m.start()) + 1)
            put(int(m.group(2)), lit(m.group(3)), w, 'T')
            found.add(m.start())
        for m in RE_P.finditer(s):
            w = '%s:%d' % (src, s.count('\n', 0, m.start()) + 1)
            n, one, other = int(m.group(1)), lit(m.group(2)), lit(m.group(3))
            put(n, one, w, 'P')
            put(n + 1, other, w, 'P')
            if lang in SLAVIC:
                put(n + 2, other, w, 'P')
            found.add(m.start())
        for m in RE_ANY.finditer(s):
            if m.start() not in found:
                err('%s:%d: %s(%s, …) without a plain string' % (src, s.count('\n', 0, m.start()) + 1, m.group(1), m.group(2)))
    return texts


def cat_escape(t):
    e = t.replace('\\', '\\\\').replace('\n', '\\n').replace('\t', '\\t')
    lead = len(e) - len(e.lstrip(' '))
    trail = len(e) - len(e.rstrip(' '))
    core = e.strip(' ')
    return '\\s' * lead + core + '\\s' * trail if core or not e else '\\s' * len(e)


def cat_unescape(t):
    out, i = [], 0
    while i < len(t):
        if t[i] != '\\':
            out.append(t[i])
            i += 1
            continue
        if i + 1 >= len(t) or t[i + 1] not in 'nts\\':
            return None
        out.append({'n': '\n', 't': '\t', 's': ' ', '\\': '\\'}[t[i + 1]])
        i += 2
    return ''.join(out)


def read_cat(path, err):
    """{n: (translation, the English remark over it or None)} as locale.c reads it"""
    ent, prev = {}, None
    for no, raw in enumerate(open(path, encoding='utf-8').read().split('\n'), 1):
        line = raw.rstrip('\r').lstrip(' \t')
        if not line:
            prev = None
            continue
        if line.startswith('#'):
            prev = line[1:].strip(' ') if line.startswith('# ') or line == '#' else None
            continue
        m = re.match(r'(\d+)[ \t]+(.*?)[ \t]*$', line)
        t = cat_unescape(m.group(2)) if m and m.group(2) else None
        if not m or t is None or int(m.group(1)) > 9999999:
            err('%s:%d: a bad line (locale skips it)' % (path, no))
        elif int(m.group(1)) in ent:
            err('%s:%d: %s twice' % (path, no, m.group(1)))
        else:
            ent[int(m.group(1))] = (t, prev)
        prev = None
    return ent


FMT = re.compile(r'%(?:%|[-+ #0]*(?:\d+|\*)?(?:\.(?:\d+|\*))?(?:hh|h|ll|l|z|j|t|L)?[diouxXeEfgGcspn])')


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    update = '--update' in sys.argv
    lang, cat, sources = args[0], args[1], args[2:]
    errs = []
    err = errs.append
    texts = code_texts(lang, sources, err)
    ent = {} if update and not __import__('os').path.exists(cat) else read_cat(cat, err)
    if update:
        out = ['# Malvina OS: %s texts in "%s" (tools/catcheck.py --update; over each line its English)' %
               (cat.split('/')[-2] if '/' in cat else 'the program\'s', lang)]
        for n in sorted(texts):
            out.append('# ' + cat_escape(texts[n]))
            if n in ent:
                out.append('%d %s' % (n, cat_escape(ent[n][0])))
            else:
                out.append('#TODO %d %s' % (n, cat_escape(texts[n])))
        open(cat, 'w', encoding='utf-8').write('\n'.join(out) + '\n')
        ent = read_cat(cat, err)
    for n in sorted(texts):
        if n not in ent:
            err('%s: %d missing ("%s")' % (cat, n, texts[n]))
            continue
        t, rem = ent[n]
        en = texts[n]
        if rem is None:
            err('%s: %d has no English remark over it' % (cat, n))
        elif cat_unescape(rem) != en:
            err('%s: %d stale: the remark "%s", the code "%s"' % (cat, n, rem, cat_escape(en)))
        if FMT.findall(t) != FMT.findall(en):
            err('%s: %d: the conversions %s, the English %s' % (cat, n, FMT.findall(t), FMT.findall(en)))
        for side, f in (('leading', lambda x: len(x) - len(x.lstrip(' \n'))), ('trailing', lambda x: len(x) - len(x.rstrip(' \n')))):
            if f(t) != f(en):
                err('%s: %d: %s blanks differ from the English' % (cat, n, side))
    for n in sorted(set(ent) - set(texts)):
        err('%s: %d unused (not in the code)' % (cat, n))
    for e in errs:
        print('catcheck: ' + e)
    if errs:
        sys.exit(1)
    print('catcheck: %s: %d texts, all translated, none stale' % (cat, len(texts)))


if __name__ == '__main__':
    main()
