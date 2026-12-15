#!/usr/bin/env python3
"""Н3.2 n32audius: made-up answers of the Audius API (the shape of /v1/tracks/trending, /tracks/search,
/users/{id}/tracks, /tracks?id=: {"data": [track, ...]}; no captured data) and what aucore.c must make of them.
  mkjson.py <dir>: <dir>/*.json, <dir>/cases.txt ("<file> list|stream|bad" a line), <dir>/expect.txt (the dumps of
  auhost.c for list / stream cases, in the order of cases.txt).
The model: a string is cut to 511 bytes where a character starts (the scanner), then to the field's size - 1 (copy);
a picture's URL only when its whole value fits (< 256 bytes); a mirror < 64 bytes; the stream's URL (the long buffer)
to 1023 bytes (more: cut, not played), \\u escapes of non-ASCII there = '?'."""
import json
import os
import random
import sys

D = sys.argv[1]
R = random.Random(32)
WORDS = ['Северный', 'ветер', 'Night', 'Drive', '84', 'Огни', 'над', 'рекой', 'Low', 'Orbit', '🎧', '🔥', 'é', 'Ж',
         '日本', 'a\\b', 'quote"d', 'tab\there', 'line\nnext', '/slash/', '{brace}', '[x]', 'a,b', 'ÿ', '\u0001']
HOSTS = ['https://art-a.test', 'https://art-b.test', 'https://cdn.c.test', 'http://plain.test:8080',
         'https://m' + 'x' * 70 + '.test', 'nopath']
SIZES = {'id': 24, 'title': 256, 'genre': 64, 'user_id': 24, 'artist': 128, 'handle': 64}


def cutb(s, n):
    """at most n bytes of UTF-8, ending where a character starts"""
    b = s.encode()
    if len(b) <= n:
        return s
    while n and (b[n] & 0xC0) == 0x80:
        n -= 1
    return b[:n].decode()


def field(s, size):
    return cutb(cutb(s, 511), size - 1)


def text(lo, hi):
    return ' '.join(R.choice(WORDS) for _ in range(R.randint(lo, hi)))


def host_of(u):
    n = 0
    for i, c in enumerate(u):
        if c == '/':
            n += 1
            if n == 3:
                return u[:i]
    return u


def ok_host(u):
    h = host_of(u)
    return 0 < len(h.encode()) < 64


def junk(depth):
    """values to be skipped: nested, strings with the delimiters inside"""
    k = R.randint(0, 3)
    if depth > 4 or k == 0:
        return R.choice([R.randint(-5, 10**9), 3.25e-3, True, False, None, text(0, 6), '}]",\\'])
    if k == 1:
        return [junk(depth + 1) for _ in range(R.randint(0, 4))]
    return {('k%d' % i) if R.random() < 0.8 else 'very_long_key_name_' + 'q' * 40: junk(depth + 1)
            for i in range(R.randint(0, 4))}


def pic(prefix):
    h = R.choice(HOSTS)
    p = {'150x150': h + '/content/%s/150x150.jpg' % prefix, '480x480': h + '/content/%s/480x480.jpg' % prefix,
         '1000x1000': h + '/content/%s/1000x1000.jpg' % prefix}
    r = R.random()
    if r < 0.1:
        p['150x150'] = h + '/' + 'p' * 300 + '.jpg'                # too long: none
    elif r < 0.15:
        p['150x150'] = None
    elif r < 0.2:
        del p['150x150']
    p['mirrors'] = R.sample(HOSTS, R.randint(0, 5))
    if R.random() < 0.1:
        p['mirrors'].insert(1, 7)                                  # not a string: not counted
    return p


def track(i, stream):
    t = {}
    keys = ['id', 'title', 'genre', 'duration', 'play_count', 'is_streamable', 'is_delete', 'is_available',
            'user', 'artwork', 'access', 'stream', 'description', 'remix_of', 'tags', 'junk1', 'junk2']
    R.shuffle(keys)
    for k in keys:
        if k == 'id':
            if R.random() > 0.03:
                t['id'] = R.choice(['T%d' % i, 'T%d' % i, 'Tid' + 'z' * 30, 'Ж%d' % i])
        elif k == 'title':
            t['title'] = text(1, 8) if R.random() > 0.1 else text(60, 120)
        elif k == 'genre':
            t['genre'] = R.choice(['Electronic', 'Drum & Bass', 'R&B/Soul', 'Lo-Fi', '', text(1, 3)])
        elif k == 'duration':
            t['duration'] = R.choice([R.randint(0, 7200), 215.7, '300'])
        elif k == 'play_count':
            t['play_count'] = R.randint(0, 4 * 10**9)
        elif k == 'is_streamable':
            t[k] = R.random() > 0.08
        elif k == 'is_delete':
            if R.random() > 0.3:
                t[k] = R.random() < 0.06
        elif k == 'is_available':
            if R.random() > 0.3:
                t[k] = R.random() > 0.06
        elif k == 'user':
            u = {'id': R.choice(['U%d' % R.randint(1, 9), 'u' * 40]), 'name': text(1, 4), 'handle': text(1, 2),
                 'follower_count': R.randint(0, 3 * 10**6), 'track_count': R.randint(0, 900),
                 'bio': text(0, 30), 'cover_photo': pic('c%d' % i), 'artist_pick': junk(0), 'spl': junk(1)}
            if R.random() > 0.15:
                u['profile_picture'] = pic('u%d' % i)
            ks = list(u)
            R.shuffle(ks)
            t['user'] = {k2: u[k2] for k2 in ks}
        elif k == 'artwork':
            if R.random() > 0.05:
                t['artwork'] = pic('a%d' % i)
        elif k == 'access':
            if R.random() > 0.04:
                t['access'] = {'stream': R.random() > 0.08, 'download': False}
        elif k == 'stream':
            if stream:
                path = '/tracks/cidstream/%d?signature=' % i + ''.join(R.choice('0123456789abcdef') for _ in range(R.choice([400, 480, 1100])))
                t['stream'] = {'url': R.choice(HOSTS[:4]) + path, 'mirrors': R.sample(HOSTS, R.randint(0, 5))}
        else:
            t[k] = junk(0)
    return t


def passes(t):
    a = t.get('access')
    return (isinstance(a, dict) and a.get('stream') is True and t.get('is_streamable') is True
            and t.get('is_delete') is not True and t.get('is_available') is not False
            and isinstance(t.get('id'), str) and t['id'] != '')


def num(v):
    if isinstance(v, bool) or not isinstance(v, (int, float)):
        return 0
    return int(str(v).split('.')[0].split('e')[0]) & 0xFFFFFFFF


def pic_model(p):
    """the URL (or ''), the hosts: its own, then the mirrors (strings, < 64 bytes; the first 3), when it has a path"""
    if not isinstance(p, dict):
        return '', []
    u = p.get('150x150')
    u = u if isinstance(u, str) and len(u.encode()) < 256 else ''
    if not u:
        return '', []
    m = [x for x in p.get('mirrors', []) if isinstance(x, str) and len(x.encode()) < 64][:3]
    if host_of(u) == u:                                            # no path
        return u, []
    hs = [host_of(u)] + [host_of(x) for x in m]
    return u, [h for h in hs if 0 < len(h.encode()) < 64]


def dump_track(t):
    u = t.get('user', {})
    s = lambda v, n: field(v, n) if isinstance(v, str) else ''
    au, ah = pic_model(t.get('artwork'))
    vu, vh = pic_model(u.get('profile_picture'))
    flags = (1 if au else 0) | (2 if vu else 0)
    return 'T %s|%s|%s|%d|%d|%d|%s|%s|%s|%s|%s|%d|%d|%s|%s' % (
        s(t.get('id'), 24), s(t.get('title'), 256), s(t.get('genre'), 64), num(t.get('duration')),
        num(t.get('play_count')), flags, au, ','.join(ah), s(u.get('id'), 24), s(u.get('name'), 128),
        s(u.get('handle'), 64), num(u.get('follower_count')), num(u.get('track_count')), vu, ','.join(vh))


def esc(line):
    return line.replace('\\', '\\\\').replace('\n', '\\n').replace('\t', '\\t').replace('\x01', '\\1')


def write(name, obj, style):
    if style == 'ascii':
        s = json.dumps(obj, ensure_ascii=True)
    elif style == 'slash':
        s = json.dumps(obj, ensure_ascii=False).replace('/', '\\/')
    elif style == 'pretty':
        s = json.dumps(obj, ensure_ascii=False, indent='\t')
    else:
        s = json.dumps(obj, ensure_ascii=False, separators=(',', ':'))
    with open(os.path.join(D, name), 'wb') as f:
        f.write(s.encode())


cases, expect = [], []
seen_ids = set()
for n, (mode, style, count) in enumerate([('list', 'raw', 12), ('list', 'ascii', 12), ('list', 'slash', 8),
                                          ('list', 'pretty', 6), ('list', 'raw', 20), ('stream', 'raw', 1),
                                          ('stream', 'ascii', 3), ('stream', 'raw', 1), ('list', 'raw', 0)]):
    name = 'a%d.json' % n
    ts = [track(100 * n + i, mode == 'stream') for i in range(count)]
    if n == 4:                                                     # page 2 of list 0: some of its tracks again
        ts[3:3] = [t for t in json.loads(open(os.path.join(D, 'a0.json'), 'rb').read())['data'][:4]]
    if n == 7:                                                     # the stream URL of 1100: cut
        ts[0]['stream']['url'] = 'https://art-a.test/' + 's' * 1100
        ts[0]['access'] = {'stream': True}
        ts[0]['is_streamable'] = True
        ts[0]['id'] = 'S1'
        ts[0].pop('is_delete', None)
        ts[0].pop('is_available', None)
    root = {'data': ts, 'latest_chain_block': R.randint(1, 10**8), 'version': {'service': 'x', 'v': [1, {'a': None}]}}
    if n == 1:
        root = {'version': junk(0), 'data': ts}
    write(name, root, style)
    cases.append('%s %s' % (name, 'more' if n == 4 else mode))   # more: into the list of the case before
    seen = len(ts)
    out = []
    if n != 4:
        seen_ids = set()
    added = 0
    for t in ts:
        if passes(t) and field(t['id'], 24) not in seen_ids:
            seen_ids.add(field(t['id'], 24))
            if mode == 'list':
                out.append(dump_track(t))
            added += 1
    expect.append('R %s 0 %d %d' % (name, added, seen))
    if mode == 'stream':
        last = [t for t in ts if passes(t)]
        st = last[-1].get('stream', {}) if last else {}
        u = st.get('url', '')
        cut = len(u.encode()) > 1023
        m = [x for x in st.get('mirrors', []) if isinstance(x, str) and len(x.encode()) < 64][:3]
        out.append('S %s|%d|%s' % (u[:1023], cut, ','.join(m)))
    expect += [esc(x) for x in out]

# malformed: each must end in -1 (and leave no record half made)
BAD = ['{"data":[{"id":"x"}', '{"data":[{"id":"x",}]', '{"data": [1, 2', '{"data":"no list"}', '{"other":[]}',
       '{"data":[{"title":"\\uZZZZ"}]}', '{"data":[{"title":"\\udc00"}]}', '{"data":[' + '[' * 12 + ']' * 12 + ']}',
       '{"data":[]}]', '"data"', '']
for i, b in enumerate(BAD):
    name = 'bad%d.json' % i
    with open(os.path.join(D, name), 'wb') as f:
        f.write(b.encode())
    cases.append('%s bad' % name)

with open(os.path.join(D, 'cases.txt'), 'w') as f:
    f.write('\n'.join(cases) + '\n')
with open(os.path.join(D, 'expect.txt'), 'w') as f:
    f.write('\n'.join(expect) + '\n')
