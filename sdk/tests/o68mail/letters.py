"""О68: the letters of mailsrv.py's box (invented), and the same letters taken apart as an IMAP server does it."""
import base64
import email
import random


def crlf(s):
    return s.replace('\n', '\r\n')


def w(s, cs='utf-8'):
    return '=?%s?B?%s?=' % (cs, base64.b64encode(s.encode(cs)).decode())


def b64(b):
    return base64.encodebytes(b).decode()


PNG = base64.b64decode('iVBORw0KGgoAAAANSUhEUgAAABAAAAAQCAIAAACQkWg2AAAAIElEQVR42mNkaPjPQApgIkn1qIZRDaMaRjWMahhqGgDcuQEfoQZzTAAAAABJRU5ErkJggg==')
BIN = random.Random(5).randbytes(50001)


def box():
    r = []
    for k in range(1, 61):
        r.append(('Date: Mon, %d Nov 2026 10:%02d:00 +0300\nFrom: list%d@example.org\nTo: malina@example.org\nSubject: Letter %d\n\nText %d\n' % (k % 28 + 1, k % 60, k, k, k), True))
    raw = w('Встреча в субботу: программа').split('?')
    d = base64.b64decode(raw[3])
    split = '=?utf-8?B?%s?=\n =?utf-8?B?%s?=' % (base64.b64encode(d[:15]).decode(), base64.b64encode(d[15:]).decode())     # cut inside a letter
    r.append(('Date: Thu, 24 Dec 2026 09:10:00 +0000\nFrom: =?koi8-r?Q?=F0=C1=D7=C5=CC?= <pavel@example.org>\nTo: malina@example.org\nSubject: ' + w('Схема блока питания', 'koi8-r') +
              '\nContent-Type: text/plain; charset=koi8-r\nContent-Transfer-Encoding: quoted-printable\n\n' +
              '=F0=D2=C9=D7=C5=D4!\n=F3=C8=C5=CD=C1 =DA=C1=D7=\n=D4=D2=C1. 2+2=3D4\n', True))
    r.append(('Date: Fri, 25 Dec 2026 12:00:00 +0300\nFrom: Библиотека <lib@example.org>\nTo: malina@example.org\nSubject: Срок книги подходит к концу\n'
              'Content-Type: text/plain; charset=windows-1251\nContent-Transfer-Encoding: 8bit\n\nКнигу пора вернуть до 30 декабря.\n', True, 'cp1251'))
    r.append(('Date: Sat, 26 Dec 2026 15:30:00 +0300\nFrom: "=?utf-8?Q?=D0=9C=D0=B0=D1=81=D1=82=D0=B5=D1=80=D1=81=D0=BA=D0=B0=D1=8F?=" <shop@example.org>\nTo: malina@example.org\nSubject: ' + w('Счёт № 118') +
              '\nMIME-Version: 1.0\nContent-Type: multipart/mixed; boundary="AA"\n\npreamble\n--AA\nContent-Type: multipart/alternative; boundary=BB\n\n--BB\n'
              'Content-Type: text/plain; charset=utf-8\nContent-Transfer-Encoding: base64\n\n' + b64('Счёт на 1250 рублей.\nОплатить до 10 января.\n'.encode()) +
              '\n--BB\nContent-Type: text/html; charset=utf-8\nContent-Transfer-Encoding: base64\n\n' +
              b64('<html><body><h2>Счёт № 118</h2><p>На <b>1250</b> рублей.</p><p><a href="https://example.org/pay">Оплатить</a> до 10 января.</p></body></html>'.encode()) +
              '\n--BB--\n\n--AA\nContent-Type: application/octet-stream\nContent-Transfer-Encoding: base64\nContent-Disposition: attachment;\n filename*0*=utf-8\'\'%D0%A1%D1%87;\n filename*1*=%D1%91%D1%82.bin\n\n' +
              b64(BIN) + '\n--AA--\n', True))
    r.append(('Date: Sun, 27 Dec 2026 11:20:00 +0300\nFrom: ' + w('Мария') + ' <maria@example.org>\nReply-To: maria.home@example.org\nTo: malina@example.org\nMessage-ID: <train.2@example.org>\nReferences: <train.1@example.org>\nSubject: Re: ' +
              w('Во сколько поезд?') + '\nContent-Type: text/plain; charset=utf-8\nContent-Transfer-Encoding: base64\n\n' +
              b64('Привет!\n\nПоезд в 9:40, встречаемся у главного входа.\nВозьми, пожалуйста, книгу и зарядку. Карта: https://example.org/map?a=1&b=2.\n\n> Напомни, во сколько мы выезжаем\n> и откуда?\n'.encode()), True))
    r.append(('Date: Sun, 27 Dec 2026 14:05:00 +0300\nFrom: ' + w('Форум zx-pk') + ' <forum@example.org>\nTo: malina@example.org\nSubject: ' + w('Новый ответ в теме «Своя ОС»', 'windows-1251') +
              '\nContent-Type: text/html; charset=windows-1251\nContent-Transfer-Encoding: 8bit\n\n<html><head><style>p { color: red }</style></head><body><p>Здравствуйте!</p>'
              '<p>В теме <a href="https://example.org/t/7">«Своя ОС»</a> новый ответ:</p><blockquote>А почта там <i>уже</i> есть?</blockquote><ul><li>ответить</li><li>отписаться</li></ul>'
              '<img src="https://example.org/spy.gif" width=1 height=1></body></html>\n', False, 'cp1251'))
    r.append(('Date: Sun, 27 Dec 2026 16:40:00 +0300\nFrom: ' + w('Клуб «Ретро»') + ' <club@example.org>\nTo: malina@example.org\nSubject: ' + split +
              '\nMIME-Version: 1.0\nContent-Type: multipart/mixed;\n boundary="CC"\n\n--CC\nContent-Type: text/plain; charset=utf-8\nContent-Transfer-Encoding: base64\n\n' +
              b64('Здравствуйте!\n\nЖдём всех в субботу в 12:00. Программа и схема проезда — в файлах.\n'.encode()) +
              '\n--CC\nContent-Type: image/png; name="' + w('Проезд.png') + '"\nContent-Transfer-Encoding: base64\nContent-Disposition: attachment; filename="' + w('Проезд.png') + '"\n\n' + b64(PNG) +
              '\n--CC\nContent-Type: application/pdf; name="plan (1).pdf"\nContent-Transfer-Encoding: base64\nContent-Disposition: attachment; filename="plan (1).pdf"\n\n' + b64(BIN[:9000]) +
              '\n--CC\nContent-Type: message/rfc822\n\nFrom: x@example.org\nSubject: inside\nContent-Type: multipart/mixed; boundary=DD\n\n--DD\n\nin\n--DD--\n\n--CC--\n', False))
    r.append(('Date: Sun, 27 Dec 2026 17:52:00 +0300\nFrom: ' + w('Мария') + ' <maria@example.org>\nTo: malina@example.org\nSubject: ' + w('Фото с выставки') + '\n\n' +
              ''.join('Row %d of a long letter.\n' % k for k in range(1, 1500)), False))
    return [(crlf(x[0]).encode(x[2] if len(x) > 2 else 'utf-8'), x[1]) for x in r]


# ---- as an IMAP server: BODYSTRUCTURE, a part's bytes
def q(s):
    if s is None:
        return 'NIL'
    return '"%s"' % str(s).replace('\\', '\\\\').replace('"', '\\"')


def raw_params(head, name):
    """a header's parameters as they are written (email joins RFC 2231's)"""
    v = ' '.join(str(head.get(name, '')).split())
    out, rest = [], v.partition(';')[2]
    while rest.strip():
        k, _, rest = rest.strip().partition('=')
        if rest.startswith('"'):
            x, _, rest = rest[1:].partition('"')
            rest = rest.partition(';')[2]
        else:
            x, _, rest = rest.partition(';')
        out += [k.strip().upper(), x.strip()]
    return '(%s)' % ' '.join(q(x) for x in out) if out else 'NIL'


def payload(p):
    return p._payload.encode('utf-8', 'surrogateescape') if isinstance(p._payload, str) else p.get_payload()[0].as_bytes().replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')


def structure(p):
    if p.get_content_maintype() == 'multipart':
        return '(%s "%s" %s NIL NIL)' % (''.join(structure(x) for x in p.get_payload()), p.get_content_subtype().upper(), raw_params(p, 'Content-Type'))
    b = payload(p)
    ct = raw_params(p, 'Content-Type')
    s = '(%s %s %s NIL NIL %s %d' % (q(p.get_content_maintype().upper()), q(p.get_content_subtype().upper()), ct, q(p.get('Content-Transfer-Encoding', '7BIT').upper()), len(b))
    if p.get_content_type() == 'message/rfc822':
        s += ' (NIL "inside" ((NIL NIL "x" "example.org")) NIL NIL NIL NIL NIL NIL NIL) %s 9' % structure(p.get_payload()[0])
    elif p.get_content_maintype() == 'text':
        s += ' %d' % b.count(b'\n')
    d = p.get('Content-Disposition')
    return s + ' NIL %s NIL NIL)' % ('(%s %s)' % (q(d.partition(';')[0].strip().upper()), raw_params(p, 'Content-Disposition')) if d else 'NIL')


def part(msg, ident):
    for k in ident.split('.'):
        if msg.get_content_maintype() == 'multipart':
            msg = msg.get_payload()[int(k) - 1]
    return payload(msg)


def parsed(b):
    return email.message_from_string(b.decode('utf-8', 'surrogateescape'))
