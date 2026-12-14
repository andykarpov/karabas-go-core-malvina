#!/usr/bin/env python3
"""Н3.3 n33audius: a made-up Audius API for the emulator's ZiFi32 (it dials this PC; https:// is plain HTTP here).
The tracks, the artists and the covers are invented (no captured data): /v1/tracks/trending (week: 37, month / all
time: 20 others; genre=: that genre's), /v1/tracks/search?query= (a word of the title or the artist), /v1/users/{id}/
tracks, /v1/tracks?id= (one, with its stream: any URL plays in the emulator's model), /content/<key>/150x150.jpg (a
cover: a gradient, circles, a band, as the sketch's); the month's list 1.5 s late. Every request logged to <log> ("GET <path>").
  srv.py <port file> <log>: serves until killed; the port it got written to <port file>."""
import io
import json
import sys
import threading
import time
import urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import numpy as np
from PIL import Image, ImageDraw

ARTISTS = [('U1', 'Lumen Tide', 2140, 37), ('U2', 'Arcadia Grid', 880, 12), ('U3', 'Тихая гавань', 15400, 21),
           ('U4', 'Kepler Kids', 512, 9), ('U5', 'Mira Vale', 31000, 44), ('U6', 'Okto', 76, 5),
           ('U7', 'Полярный круг', 1200, 14)]
TITLES = ['Северный ветер', 'Night Drive 84', 'Огни над рекой', 'Low Orbit', 'Paper Planes (VIP)', 'Медленный дождь',
          'Glass Garden', 'Signal', 'Dots & Lines', 'Tundra', 'Туман', 'Station 9', 'Утро', 'Ice Lake', 'North Wind',
          'Ветер северный', 'Северный ветер (live)', 'Полдень', 'Copper Sky', 'Маяк', 'Long Way Home', 'Neon Rain',
          'Снег', 'Delta', 'Холодный чай', 'Satellites', 'Песок', 'Afterglow', 'Звёзды', 'Harbor Lights', 'Город',
          'Echoes', 'Рассвет', 'Velvet', 'Полёт', 'Moth', 'Берег', 'Quiet Storm', 'Лес', 'Overpass', 'Река',
          'Last Train', 'Пыль', 'Mirage', 'Осень', 'Static', 'Метель', 'Blue Hour', 'Окна', 'Drift', 'Ночь', 'Coda']
GENRES = ['Electronic', 'Synthwave', 'Alternative', 'Hip-Hop/Rap', 'House', 'Lo-Fi', 'Ambient', 'Folk', 'Electronic',
          'Techno', 'Ambient', 'Electronic', 'Lo-Fi', 'Electronic']
HOST = ''


def track(i):
    a = ARTISTS[i % len(ARTISTS)] if i else ARTISTS[0]
    if i in (5, 10, 11, 12, 13):                # Lumen Tide's (the sketch's D)
        a = ARTISTS[0]
    t = {'id': 'T%d' % i, 'title': TITLES[i % len(TITLES)], 'genre': GENRES[i % len(GENRES)],
         'duration': 130 + (i * 37) % 300, 'play_count': max(48000 - i * 1300, 120) if i < 30 else 860 + i,
         'is_streamable': True, 'access': {'stream': True, 'download': False},
         'user': {'id': a[0], 'name': a[1], 'handle': a[1].lower().replace(' ', '_'), 'follower_count': a[2],
                  'track_count': a[3]}}
    if i % 9 != 8:                               # some without a cover: the grey place
        t['artwork'] = {'150x150': HOST + '/content/a%d/150x150.jpg' % i, '480x480': HOST + '/content/a%d/480x480.jpg' % i,
                        'mirrors': []}
    t['user']['profile_picture'] = {'150x150': HOST + '/content/u%s/150x150.jpg' % a[0], 'mirrors': []}
    return t


def cover(key, n=150):
    seed = sum(ord(c) * (k + 1) for k, c in enumerate(key))
    rng = np.random.default_rng(seed * 7 + 3)
    c1, c2 = rng.integers(30, 230, 3), rng.integers(30, 230, 3)
    t = np.linspace(0, 1, n)
    g = (c1[None, None, :] * (1 - t[:, None, None]) + c2[None, None, :] * t[None, :, None] * 0.6
         + c2[None, None, :] * t[:, None, None] * 0.4)
    im = Image.fromarray(g.clip(0, 255).astype(np.uint8))
    d = ImageDraw.Draw(im)
    for _ in range(3):
        r = int(rng.integers(n // 8, n // 3))
        x, y = int(rng.integers(0, n)), int(rng.integers(0, n))
        d.ellipse((x - r, y - r, x + r, y + r), fill=tuple(int(v) for v in rng.integers(60, 255, 3)))
    y0 = int(rng.integers(n // 2, n - n // 6))
    d.rectangle((0, y0, n, y0 + n // 12), fill=(250, 245, 235))
    b = io.BytesIO()
    im.save(b, 'JPEG', quality=85)
    return b.getvalue()


def page(ids, q):
    off, lim = int(q.get('offset', ['0'])[0]), int(q.get('limit', ['20'])[0])
    return {'data': [track(i) for i in ids[off:off + lim]]}


class H(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.0'

    def log_message(self, *a):
        pass

    def send(self, code, body, ctype):
        self.send_response(code)
        self.send_header('Content-Type', ctype)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        with LOCK:
            LOG.write('GET %s\n' % self.path)
            LOG.flush()
        u = urllib.parse.urlsplit(self.path)
        q = urllib.parse.parse_qs(u.query)
        p = u.path
        if p.startswith('/content/') and p.endswith('/150x150.jpg'):
            self.send(200, cover(p.split('/')[2]), 'image/jpeg')
            return
        if p == '/v1/tracks/trending':
            per = q.get('time', ['week'])[0]
            if per == 'month':
                time.sleep(1.5)             # in flight while the week and the search are asked (Audius' jl[] per list)
            g = q.get('genre', [None])[0]
            ids = list(range(37)) if per == 'week' else list(range(37, 52)) + list(range(5)) if per == 'month' else list(range(20, 40))
            if g:
                ids = [i for i in range(52) if GENRES[i % len(GENRES)] == g] or []
            r = page(ids, q)
        elif p == '/v1/tracks/search':
            w = q.get('query', [''])[0].lower()
            ids = [i for i in range(52) if w and (w in TITLES[i % len(TITLES)].lower() or w in track(i)['user']['name'].lower())]
            r = page(ids, q)
        elif p.startswith('/v1/users/') and p.endswith('/tracks'):
            uid = p.split('/')[3]
            r = page([i for i in range(52) if track(i)['user']['id'] == uid], q)
        elif p == '/v1/tracks':
            i = int(q.get('id', ['T0'])[0][1:])
            t = track(i)
            t['stream'] = {'url': 'https://stream.audius.test/v1/tracks/T%d/stream?signature=x%d' % (i, i), 'mirrors': []}
            r = {'data': [t]}
        else:
            self.send(404, b'{}', 'application/json')
            return
        self.send(200, json.dumps(r, ensure_ascii=False).encode(), 'application/json')


LOCK = threading.Lock()
LOG = open(sys.argv[2], 'w')
srv = ThreadingHTTPServer(('127.0.0.1', 0), H)
HOST = 'http://127.0.0.1:%d' % srv.server_address[1]
open(sys.argv[1], 'w').write('%d\n' % srv.server_address[1])
srv.serve_forever()
