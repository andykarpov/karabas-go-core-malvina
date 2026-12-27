"""О68: the letters corehost sent, read by Python's email: sent.py <dir> "sum <n>" """
import email
import email.policy
import sys

import letters

d, s = sys.argv[1:3]


def want(what, got, w):
    if got != w:
        print('%s\n  got  %r\n  want %r' % (what, got, w))
        sys.exit(1)


h = 5381
for c in letters.BIN:
    h = (h * 33 + c) & 0xFFFFFFFF
want('the file fetched', s, 'sum %d' % h)
raw = open(d + '/sent.eml', 'rb').read()
want('lines end by CR LF', raw.count(b'\n'), raw.count(b'\r\n'))
want('lines are short', max(map(len, raw.split(b'\r\n'))) < 100, True)
want('ASCII only', raw.isascii(), True)
m = email.message_from_bytes(raw, policy=email.policy.default)
want('no defects', [m.defects] + [p.defects for p in m.iter_parts()], [[], [], [], []])
want('to', [(a.display_name, a.addr_spec) for a in m['to'].addresses], [('Иванов, Пётр', 'p@example.org'), ('', 'ann@example.org')])
want('from', m['from'].addresses[0].addr_spec, 'malina@example.org')
want('subject', m['subject'], 'Ответ: длинная тема, в которой больше сорока двух байт')
want('date', m['date'], 'Sun, 27 Dec 2026 11:20:05 +0300')
want('answer to', m['in-reply-to'], '<train.2@example.org>')
want('references', m['references'].split(), ['<train.1@example.org>', '<train.0@example.org>', '<train.2@example.org>'])
p = list(m.iter_parts())
want('text', p[0].get_content().replace('\r\n', '\n'), 'Привет!\n.точка\nКонец')
want('files', [x.get_filename() for x in p[1:]], ['a.txt', 'Счёт за декабрь две тысячи.bin'])
want('file 1', p[1].get_payload(decode=True), open(d + '/a.txt', 'rb').read())
want('file 2', p[2].get_payload(decode=True), open(d + '/b.bin', 'rb').read())
m = email.message_from_bytes(open(d + '/smtp.eml', 'rb').read(), policy=email.policy.default)
want('SMTP: whom to', m['x-rcpt'], 'p@example.org ann@example.org')
want('SMTP: the dots', m.get_content().replace('\r\n', '\n'), '.dot\n..\nlast\n')
want('SMTP: the zone', m['date'], 'Sun, 27 Dec 2026 06:50:05 -0130')
