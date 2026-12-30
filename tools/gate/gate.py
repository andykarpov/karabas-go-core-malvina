#!/usr/bin/env python3
"""О59.2: the web gateway of «Норка» (Burrow), for the home network: a modern site as a small plain HTML page.

  gate.py [--port 8059] [--bind 0.0.0.0] [--no-chrome] [--allow-private]

  GET /t?u=ADDRESS[&l=ru][&p=2]  a part of the page: headings, paragraphs, lists, links, forms, pictures by /i; <base> = where it really is.
                              Always 200 (the ZiFi32 shows nothing else); instead of a page a line "GATE code detail":
                              host, private, connect, time, status N, big, direct (not a page: take it yourself), empty
  GET /p?...                  the page as a picture in tiles, by a living Chrome: tiles.py
  GET /v                      "GATE 2 pictures" or "GATE 2 text" (no Chrome): the answer to «Check» in Burrow
  GET /i?u=ADDRESS[&b=1]      a picture: PNG, 256 colours, within 320 x 240 (b=1: 690 wide)
  GET /g/...                  the chats of Telegram for «Телега» (Telega): tg.py; only for a machine paired by a code

Needs python3-lxml, python3-pil; Google Chrome or Chromium for the pages built by scripts (without it: as they are).
It answers only to private addresses, asks only public ones (also after a redirect, and for all that Chrome asks: by a filter
proxy; --allow-private: the tests) and writes no addresses down. Text keeps
no cookies; a page of pictures has its own ones while its session lives (30 minutes idle). The way from the machine to here is plain
HTTP: passwords only in the home network, on pages of pictures (a text page keeps no cookies: a login is of no use there)."""
import argparse
import gzip
import http.client
import http.server
import io
import ipaddress
import os
import re
import select
import signal
import socket
import socketserver
import ssl
import subprocess
import sys
import tempfile
import threading
import time
import traceback
import urllib.parse
import zlib

from lxml import etree, html
from PIL import Image

import chrome

UA = 'Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/140.0.0.0 Safari/537.36'
MAXIN, MAXPIC = 8 << 20, 16 << 20
PART, PARTS = 40000, 20                         # bytes of a part of a page (on the board 35-43 KB/s, but the 68000 lays it out), the most parts
TILL = 40                                       # seconds for an answer: Burrow gives up after 60 of silence
Image.MAX_IMAGE_PIXELS = 40000000
ARGS = argparse.Namespace(allow_private=False, chrome=None, proxy=0, pages=None, telegram=None)
CTX = ssl.create_default_context()


class Gone(Exception):
    '''what comes instead of the page: "GATE code detail"'''


# ---------------------------------------------------------------- the network, public addresses only
def public(host, port):
    """the address to connect to: resolved once and checked, so that a name cannot change in between"""
    try:
        got = socket.getaddrinfo(host.strip('[]'), port, type=socket.SOCK_STREAM)
    except (OSError, UnicodeError):
        raise Gone('host')
    for fam, _, _, _, a in got:
        ip = ipaddress.ip_address(a[0].split('%')[0])
        ip = getattr(ip, 'ipv4_mapped', None) or ip
        if ARGS.allow_private or (ip.is_global and not ip.is_multicast):
            return fam, a
    raise Gone('private')


def connect(host, port, timeout=12):
    fam, a = public(host, port)
    s = socket.socket(fam, socket.SOCK_STREAM)
    s.settimeout(timeout)
    try:
        s.connect(a)
    except socket.timeout:
        s.close()
        raise Gone('time')
    except OSError:
        s.close()
        raise Gone('connect')
    return s


def split(url):
    u = urllib.parse.urlsplit(url)
    if u.scheme not in ('http', 'https') or not u.hostname:
        raise Gone('host')
    try:
        port = u.port or (443 if u.scheme == 'https' else 80)
        host = u.hostname if u.hostname.isascii() else u.hostname.encode('idna').decode()
    except (ValueError, UnicodeError):
        raise Gone('host')
    path = urllib.parse.quote(u.path or '/', safe="/%:@!$&'()*+,;=~-._") + ('?' + urllib.parse.quote(u.query, safe="/%:@!$&'()*+,;=~-._?") if u.query else '')
    return u.scheme, host, port, path


def fetch(url, limit, accept, lang='en', end=0):
    """the address where it ended, its type, its charset, its bytes"""
    end = end or time.time() + TILL
    for _ in range(8):
        scheme, host, port, path = split(url)
        left = end - time.time()
        if left < 1:
            raise Gone('time')
        s = connect(host, port, min(12, left))
        try:
            if scheme == 'https':
                s = CTX.wrap_socket(s, server_hostname=host)
            c = http.client.HTTPConnection(host, port, timeout=12)
            c.sock = s
            c.request('GET', path, headers={'User-Agent': UA, 'Accept': accept, 'Accept-Language': lang + ',en;q=0.7', 'Accept-Encoding': 'gzip, deflate', 'Connection': 'close'})
            r = c.getresponse()
            to = r.getheader('Location')
            if r.status in (301, 302, 303, 307, 308) and to:
                url = urllib.parse.urljoin(url, to)
                continue
            b = b''
            while len(b) <= limit:
                k = r.read1(65536)
                if not k:
                    break
                b += k
                if time.time() > end:
                    raise Gone('time')
            if len(b) > limit:
                raise Gone('big')
            enc = (r.getheader('Content-Encoding') or '').lower()
            if enc in ('gzip', 'x-gzip', 'deflate'):
                d = zlib.decompressobj(47 if 'gzip' in enc else 15 if b[:1] == b'\x78' else -15)
                b = d.decompress(b, limit + 1)
                if len(b) > limit:
                    raise Gone('big')
            m = r.headers
            return url, m.get_content_type().lower() if m.get('Content-Type') else '', m.get_content_charset(), b, r.status
        except (socket.timeout, TimeoutError):
            raise Gone('time')
        except (OSError, http.client.HTTPException, zlib.error):
            raise Gone('connect')
        finally:
            s.close()
    raise Gone('connect')


class Filter(threading.Thread):
    """the proxy of Chrome: what it asks for goes by public() too. HTTP and CONNECT, one request a connection"""
    def __init__(self):
        super().__init__(daemon=True)
        self.s = socket.create_server(('127.0.0.1', 0))
        self.port = self.s.getsockname()[1]

    def run(self):
        while True:
            c, _ = self.s.accept()
            threading.Thread(target=self.one, args=(c,), daemon=True).start()

    def one(self, c):
        out = None
        try:
            c.settimeout(15)
            h = b''
            while b'\r\n\r\n' not in h and len(h) < 65536:
                k = c.recv(8192)
                if not k:
                    return
                h += k
            head, rest = h.split(b'\r\n\r\n', 1)
            ln = head.split(b'\r\n')
            verb, target, _ = ln[0].decode('latin-1').split(' ', 2)
            if verb == 'CONNECT':
                host, _, port = target.rpartition(':')
                out = connect(host, int(port))
                c.sendall(b'HTTP/1.1 200 OK\r\n\r\n')
            else:
                scheme, host, port, path = split(target)
                out = connect(host, port)
                keep = [x for x in ln[1:] if not x.lower().startswith((b'proxy-', b'connection:'))]
                out.sendall(('%s %s HTTP/1.1\r\n' % (verb, path)).encode() + b'\r\n'.join(keep + [b'Connection: close']) + b'\r\n\r\n')
            if rest:
                out.sendall(rest)
            while True:
                ready = select.select([c, out], [], [], 30)[0]
                if not ready:
                    return
                for a in ready:
                    k = a.recv(65536)
                    if not k:
                        return
                    (out if a is c else c).sendall(k)
        except Gone:
            try:
                c.sendall(b'HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n')
            except OSError:
                pass
        except (OSError, ValueError):
            pass
        finally:
            c.close()
            if out:
                out.close()


ONE = threading.Semaphore(1)                    # one Chrome at a time


def dom(url, lang, end):
    """the page after its scripts, or None"""
    if not ARGS.chrome:
        return None
    if not ONE.acquire(timeout=max(0, end - time.time() - 5)):
        return None
    try:
        return dumped(url, lang, end)
    finally:
        ONE.release()


def dumped(url, lang, end):
    with tempfile.TemporaryDirectory(prefix='gate-', ignore_cleanup_errors=True) as d:
        p = chrome.launch([ARGS.chrome, '--headless=new', '--disable-gpu', '--no-first-run', '--disable-extensions', '--disable-sync', '--mute-audio', '--disable-quic',
                           '--disable-background-networking', '--disable-component-update', '--user-data-dir=' + d, '--proxy-server=http://127.0.0.1:%d' % ARGS.proxy,
                           '--proxy-bypass-list=<-loopback>', '--force-webrtc-ip-handling-policy=disable_non_proxied_udp', '--blink-settings=imagesEnabled=false',
                           '--user-agent=' + UA, '--accept-lang=' + lang, '--window-size=1000,2000', '--timeout=15000', '--virtual-time-budget=8000', '--dump-dom', url],
                          stdout=subprocess.PIPE)
        try:
            out = p.communicate(timeout=max(3, end - time.time()))[0]
        except subprocess.TimeoutExpired:
            out = b''
        finally:
            chrome.end(p)                       # its helpers too
        return out if 0 < len(out) <= MAXIN else None


# ---------------------------------------------------------------- the page made small
DROP = {'script', 'style', 'template', 'svg', 'canvas', 'iframe', 'object', 'embed', 'video', 'audio', 'link', 'meta', 'dialog', 'map', 'math'}
SIDE = {'nav', 'aside', 'footer'}
ROLES = {'navigation', 'complementary', 'contentinfo', 'dialog', 'alertdialog', 'menu', 'menubar', 'toolbar', 'tooltip'}
JUNK = re.compile(r'(^|[-_ ])(cookies?|consent|gdpr|popup|modal|overlay|adverts?|ads?|adsense|sponsor(ed)?|promo|share|sharing|social|newsletter|subscribe|breadcrumbs?|skip-?links?|sr-only|visually-hidden|mw-editsection|noprint|interlanguage|navbox)([-_ ]|$)', re.I)
KEEP = {'p', 'h1', 'h2', 'h3', 'h4', 'h5', 'h6', 'ul', 'ol', 'li', 'dl', 'dt', 'dd', 'blockquote', 'pre', 'code', 'tt', 'b', 'strong', 'i', 'em', 'br', 'hr', 'table', 'tr', 'td', 'th',
        'div', 'center', 'form', 'select', 'option', 'textarea', 'input', 'button', 'a', 'img'}
CUTS = {'p', 'h1', 'h2', 'h3', 'h4', 'li', 'dt', 'tr', 'div', 'blockquote', 'pre', 'table', 'ul', 'ol'}       # a new part may begin before these
BLOCK = {'section', 'article', 'main', 'header', 'figure', 'figcaption', 'details', 'summary', 'address', 'fieldset', 'body', 'tbody', 'thead', 'tfoot', 'caption', 'legend', 'hgroup', 'picture', 'search'}
WORDS = {'ru': ('Меню сайта', 'Дальше: часть %d из %d'), 'uk': ('Меню сайту', 'Далі: частина %d з %d'), 'en': ('Site menu', 'Next: part %d of %d')}


# what the machine's fonts have not
SIGNS = {0x2010: '-', 0x2011: '-', 0x2012: '–', 0x2015: '—', 0x2212: '−', 0x00AD: '', 0x200B: '', 0x200C: '', 0x200D: '', 0x2060: '', 0xFEFF: '', 0xFE0F: '', 0x2605: '*', 0x2606: '*', 0x202F: ' ', 0x2009: ' '}


def esc(s):
    return s.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;').replace('"', '&quot;')


def text_of(e):
    return ' '.join(' '.join(e.itertext()).split())


def drop(e):
    p = e.getparent()
    if p is None:
        return
    if e.tail:                                  # the text after it stays
        q = e.getprevious()
        if q is not None:
            q.tail = (q.tail or '') + e.tail
        else:
            p.text = (p.text or '') + e.tail
    p.remove(e)


def scrub(body, scripted):
    """what is not the page's matter goes; -> the menus' links"""
    menu = []
    for e in list(body.iter()):
        if not isinstance(e.tag, str):
            if e is not body:
                drop(e)
            continue
        if e is body or e.getroottree().getroot() is not body.getroottree().getroot():
            continue
        t = e.tag
        style = (e.get('style') or '').replace(' ', '').lower()
        if t in DROP or (t == 'noscript' and scripted) or e.get('hidden') is not None or 'display:none' in style or 'visibility:hidden' in style or (e.get('aria-hidden') == 'true' and t != 'img'):
            drop(e)
            continue
        if t in ('input', 'select', 'button', 'textarea') and next(e.iterancestors('form'), None) is None:      # a script's switch
            lab = next(e.iterancestors('label'), None)
            drop(e if lab is None else lab)
            continue
        if t == 'form' and e.xpath('.//input[translate(@type,"PASWORD","pasword")="password"]'):     # no cookies here: a login works on pages of pictures only
            drop(e)
            continue
        if t in ('html', 'main', 'article', 'form', 'a', 'img', 'input', 'table', 'pre', 'code'):
            continue
        side = t in SIDE or (e.get('role') or '') in ROLES
        names = (e.get('class') or '') + ' ' + (e.get('id') or '')
        if side or (JUNK.search(names) and len(text_of(e)) < 1500):
            if side:
                menu += [(a.get('href'), text_of(a)) for a in e.iter('a')]
            drop(e)
    whole = len(text_of(body))
    for e in list(body.iter('ul', 'ol', 'dl', 'div', 'section')):
        if e.getroottree().getroot() is not body.getroottree().getroot():
            continue
        a = list(e.iter('a'))
        n = len(text_of(e))
        if len(a) < 3 or n == 0 or e.find('.//form') is not None:
            continue
        k = links_of(e)
        if k > n * 0.7 and all((x.get('href') or '#').startswith('#') for x in a):       # the page's own contents: no places in a page here
            drop(e)
        elif len(a) >= 8 and k > n * 0.8 and k / len(a) < 25 and whole - n > 1500:         # many short links and nothing else: a menu
            menu += [(x.get('href'), text_of(x)) for x in a]
            whole -= n
            drop(e)
    return menu


def links_of(e):
    return sum(len(text_of(a)) for a in e.iter('a'))


def heart(body):
    """the element with the page's matter: <main>, <article>, else where the most text in paragraphs is"""
    whole = len(text_of(body))
    best = None
    for x in body.xpath('.//main | .//*[@role="main"] | .//article'):
        n = len(text_of(x))
        if (best is None or n > best[0]) and (n * 2 > whole or n > 1200):
            best = (n, x)
    arts = body.xpath('.//article')
    if best is not None and not (best[1].tag == 'article' and len(arts) > 3):    # many articles: a front page, all of them
        n, e = best
        inner = [x for x in e.iter('article') if x is not e]
        if 0 < len(inner) < 4:                  # a page around one text (GitHub's README)
            x = max(inner, key=lambda x: len(text_of(x)))
            if len(text_of(x)) > max(600, n / 3):
                return x
        return e
    score = {}
    for p in body.iter('p', 'pre', 'li', 'td'):
        n = len(text_of(p)) - 2 * links_of(p)
        if n < 60:
            continue
        q, w = p.getparent(), 1.0
        for _ in range(3):
            if q is None or q is body:
                break
            score[q] = score.get(q, 0) + n * w
            q, w = q.getparent(), w * 0.8
    if score:
        e = max(score, key=score.get)
        if len(text_of(e)) * 2 > whole:
            return e
    return body


class Small:
    def __init__(self, base, me):
        self.base, self.me, self.o, self.n, self.pics, self.cut = base, me, [], 0, 0, False
        self.parts, self.open, self.seen = [], [], set()

    def put(self, s):
        self.o.append(s)
        self.n += len(s.encode())

    def part(self):
        """the part ends here: what is open is closed, and opened again in the next one"""
        self.parts.append(''.join(self.o) + ''.join('</%s>' % x[0] for x in reversed(self.open)))
        self.o, self.n = [], 0
        self.cut = len(self.parts) >= PARTS
        for x in self.open:
            self.put('<%s%s>' % (x[0], ' start=%d' % x[1] if x[0] == 'ol' else ''))

    def text(self, s, pre):
        if s:
            s = s.translate(SIGNS)
            self.put(esc(s if pre else re.sub(r'\s+', ' ', s)))

    def url(self, s):
        try:
            u = urllib.parse.urljoin(self.base, (s or '').strip())
        except ValueError:
            return None
        return u if u.startswith(('http:', 'https:', 'gopher:', 'gemini:', 'mailto:')) and len(u) < 1000 else None

    def picture(self, e):
        src = e.get('data-src') or e.get('data-original') or e.get('data-lazy-src') or e.get('src') or ''
        best = (0, None)
        sets = [e.get('srcset') or e.get('data-srcset') or '']
        if e.getparent() is not None and e.getparent().tag == 'picture':
            sets += [x.get('srcset') or '' for x in e.getparent().iter('source')]
        if not src or src.startswith('data:'):
            for ss in sets:
                for part in ss.split(','):
                    w = part.split()
                    if w and not w[0].startswith('data:'):
                        k = int(re.sub(r'\D', '', w[1]) or 0) if len(w) > 1 else 1
                        if best[1] is None or (k <= 700 and k > best[0]):
                            best = (k, w[0])
            src = best[1] or ''
        u = self.url(src)
        if not u or u in self.seen:             # also the same one again in <noscript>
            return
        def num(v):
            m = re.match(r'\d+', v or '')
            return int(m.group()) if m else 0
        w, h = num(e.get('width')), num(e.get('height'))
        if 0 < w < 24 or 0 < h < 24:            # icons, the counters
            return
        size = ''
        if w and h:
            k = min(1, 320 / w, 240 / h)
            size = ' width=%d height=%d' % (max(1, round(w * k)), max(1, round(h * k)))
        self.pics += 1
        self.seen.add(u)
        self.put('<img src="http://%s/i?u=%s"%s alt="%s">' % (self.me, urllib.parse.quote(u, safe=''), size, esc((e.get('alt') or '')[:80])))

    def walk(self, e, pre=False):
        t = e.tag
        if not isinstance(t, str) or self.cut:
            return
        if t == 'img':
            self.picture(e)
            return
        if t == 'br' or t == 'hr':
            self.put('<%s>' % t)
            return
        name = t if t in KEEP else 'div' if t in BLOCK else ''
        a = ''
        if t == 'a':
            u = self.url(e.get('href'))
            if u and not (e.get('href') or '').startswith('#'):
                a = ' href="%s"' % esc(u)
            else:
                name = ''
        elif t == 'form':
            a = ' action="%s"%s' % (esc(self.url(e.get('action') or '') or self.base), ' method=post' if (e.get('method') or '').lower() == 'post' else '')
        elif t == 'input':
            if (e.get('type') or '').lower() in ('file', 'image', 'reset', 'color', 'range'):
                return
            a = ''.join(' %s="%s"' % (k, esc(e.get(k))) for k in ('type', 'name', 'value', 'size') if e.get(k)) + (' checked' if e.get('checked') is not None else '')
            if not e.get('value') and e.get('placeholder') and (e.get('type') or 'text').lower() in ('text', 'search'):
                self.put(esc(e.get('placeholder')[:60]) + ' ')
            self.put('<input%s>' % a)
            return
        elif t in ('select', 'textarea', 'button', 'option'):
            a = ''.join(' %s="%s"' % (k, esc(e.get(k))) for k in ('name', 'value', 'type') if e.get(k) is not None) + (' selected' if e.get('selected') is not None else '')
        elif t == 'ol' and (e.get('start') or '').isdigit():
            a = ' start=' + e.get('start')
        pre = pre or t == 'pre'
        if name in CUTS and self.n > PART and not any(x[0] in ('form', 'pre', 'a', 'select') for x in self.open):
            self.part()
            if self.cut:
                return
        if name == 'a' and self.o and self.o[-1] == '</a>':      # a menu's links are often apart only by the style sheet
            self.put(' ')
        if name:
            if name == 'li' and self.open and self.open[-1][0] == 'ol':
                self.open[-1][1] += 1
            self.put('<%s%s>' % (name, a))
            self.open.append([name, int(e.get('start')) if ' start=' in a else 1])
        self.text(e.text, pre)
        for c in e:
            self.walk(c, pre)
            if self.cut:
                return
            self.text(c.tail, pre)
        if name:
            self.open.pop()
            self.put('</%s>' % name)


def parse(b, cs):
    if b.startswith((b'\xef\xbb\xbf',)):
        cs = 'utf-8'
    if not cs:                                  # <meta>, else UTF-8 when it is, else lxml's guess
        m = re.search(rb'<meta[^>]{0,200}charset=["\']?([\w-]+)', b[:4096], re.I)
        cs = m.group(1).decode() if m else None
    if not cs:
        try:
            b.decode('utf-8')
            cs = 'utf-8'
        except UnicodeDecodeError:
            pass
    try:
        t = html.document_fromstring(b, parser=html.HTMLParser(encoding=cs) if cs else None)
    except (LookupError, etree.ParserError, ValueError):
        try:
            t = html.document_fromstring(b)
        except (etree.ParserError, ValueError):
            raise Gone('empty')
    return t


def small(url, b, cs, lang, me, scripted):
    t = parse(b, cs)
    title = ' '.join((t.findtext('.//title') or '').split())
    base = t.find('.//base')
    if base is not None and base.get('href'):
        href = urllib.parse.urljoin(url, base.get('href'))
    else:
        href = url
    body = t.find('body')
    if body is None:
        raise Gone('empty')
    menu = scrub(body, scripted)
    e = heart(body)
    s = Small(href, me)
    h1 = e.find('.//h1')
    if h1 is None:
        h = body.find('.//h1')
        s.put('<h1>%s</h1>' % esc(text_of(h) if h is not None and text_of(h) else title or urllib.parse.urlsplit(url).hostname))
    s.walk(e)
    n = len(text_of(e))
    if not s.cut:
        s.parts.append(''.join(s.o))
    seen, items = set(), []
    for u, w in menu:
        u = s.url(u)
        if u and w and len(w) < 60 and u not in seen and u.split('#')[0] != url and len(items) < 60:
            seen.add(u)
            items.append('<li><a href="%s">%s</a>' % (esc(u), esc(w)))
    out = []
    for i, b in enumerate(s.parts):
        if i + 1 < len(s.parts):
            b += '<p><b><a href="http://%s/t?u=%s&amp;l=%s&amp;p=%d">%s</a></b></p>' % (me, urllib.parse.quote(url, safe=''), lang, i + 2, WORDS[lang][1] % (i + 2, len(s.parts)))
        if items:
            b += '<hr><h3>%s</h3><ul>%s</ul>' % (WORDS[lang][0], ''.join(items))
        out.append('<!DOCTYPE html><html><head><meta charset="utf-8"><title>%s</title><base href="%s"></head><body>%s</body></html>' % (esc(title[:200]), esc(url), b))
    return out, n


LATE = {}                                       # the last pages' parts, in the memory only: (address, language, me) -> time, parts
LOCK = threading.Lock()


def page(url, lang, me, p):
    key = (url, lang, me)
    with LOCK:
        got = LATE.get(key)
    if p == 1 or not got or time.time() - got[0] > 1800:        # part 1: always the fresh page
        out, last = make(url, lang, me)
        got = (time.time(), out)
        with LOCK:
            for k in (key, (last, lang, me)):       # the next part's link has the address after the redirects
                LATE.pop(k, None)
                LATE[k] = got
            while len(LATE) > 16:
                LATE.pop(next(iter(LATE)))
    if p > len(got[1]):
        raise Gone('empty')
    return got[1][p - 1].encode()


def make(url, lang, me):
    end = time.time() + TILL
    url, typ, cs, b, st = fetch(url, MAXIN, 'text/html,application/xhtml+xml,*/*;q=0.5', lang, end)
    if typ and typ not in ('text/html', 'application/xhtml+xml'):
        raise Gone('direct')
    if not typ and b'<' not in b[:512]:
        raise Gone('direct')
    out = None
    n = 0
    try:
        out, n = small(url, b, cs, lang, me, False)
    except Gone:
        pass
    if n < 400 and b.lower().count(b'<script') > 0 or st in (403, 503):           # built by scripts, or it wants to see a browser
        print('chrome', 'asked' if ARGS.chrome else 'none', flush=True)
        d = dom(url, lang, end)
        print('chrome gave %d bytes' % len(d or b''), flush=True)
        if d:
            try:
                o2, n2 = small(url, d, 'utf-8', lang, me, True)
                if n2 > n or not out:
                    out, n, st = o2, n2, 200 if n2 > 400 else st
            except Gone:
                pass
    if st >= 400 and n < 200:
        raise Gone('status %d' % st)
    if not out or (n < 1 and '<img' not in out[0]):
        raise Gone('empty')
    return out, url


PICS = None                                     # tiles.Tiles; made at the first /p


def browser():
    if not ARGS.chrome:
        raise Gone('nochrome')
    return chrome.Chrome(ARGS.chrome, ARGS.proxy, UA)


def swept(tiles):
    while True:
        time.sleep(60)
        with tiles.LOCK:
            try:
                PICS.sweep()
            except Exception:                   # the browser is dead already
                PICS.stop()


def tiled(q, lang):
    global PICS
    import tiles
    if q.get('u'):                              # said before Chrome starts
        _, host, port, _ = split(q['u'])
        public(host, port)
    if not tiles.LOCK.acquire(timeout=TILL - 15):
        raise Gone('time')
    try:
        if not PICS:
            PICS = tiles.Tiles(ARGS.pages or browser)
            threading.Thread(target=swept, args=(tiles,), daemon=True).start()
        b = PICS.answer(q, lang)
        if b is None:
            raise Gone('session')
        return b
    except chrome.Dead:
        PICS.stop()
        raise Gone('time')
    except chrome.Download as e:
        raise Gone('direct ' + str(e))
    except chrome.Refused as e:
        raise Gone('direct' if 'ERR_ABORTED' in str(e) else 'time' if 'TIMED_OUT' in str(e) else 'connect')
    finally:
        tiles.LOCK.release()


def picture(url, big):
    _, typ, _, b, st = fetch(url, MAXPIC, 'image/png,image/jpeg,image/gif,image/webp;q=0.9,*/*;q=0.1')
    if st != 200:
        raise Gone('status %d' % st)
    return shrunk(b, big)


def shrunk(b, big):
    try:
        im = Image.open(io.BytesIO(b))
        im.draft('RGB', (690, 2000) if big else (320, 240))
        im.load()
        im = im.convert('RGBA')
    except Exception:                           # any of the many decoders' errors
        raise Gone('empty')
    ground = Image.new('RGBA', im.size, (255, 255, 255, 255))
    ground.alpha_composite(im)
    im = ground.convert('RGB')
    im.thumbnail((690, 2000) if big else (320, 240))
    while True:
        o = io.BytesIO()
        im.quantize(256, dither=Image.Dither.NONE).save(o, 'PNG', optimize=True)
        if big or o.tell() < 60000:             # 64 KB is the most Burrow takes for a picture of a page
            return o.getvalue()
        im = im.resize((im.width * 4 // 5, im.height * 4 // 5))


TG = None                                       # tg.Telega; made at the start, or at the first question
TG_LOCK = threading.Lock()


def wire():
    if ARGS.telegram:
        space = {'__name__': 'fake'}
        with open(ARGS.telegram, encoding='utf-8') as src:
            exec(compile(src.read(), ARGS.telegram, 'exec'), space)
        return space['Wire']()
    import tgnet
    return tgnet.Wire()


def telega():
    global TG
    with TG_LOCK:
        if not TG:
            import tg
            TG = tg.Telega(wire())
        return TG


class Handler(http.server.BaseHTTPRequestHandler):
    server_version, sys_version = 'gate', ''
    timeout = 20

    def near(self):
        ip = ipaddress.ip_address(self.client_address[0])
        ip = getattr(ip, 'ipv4_mapped', None) or ip
        if ip.is_private or ip.is_loopback:
            return True
        self.close_connection = True
        return False

    def chats(self, path, q, body=None):
        t = time.time()
        try:
            r = telega().answer(path, q, body)
            what = '%d bytes' % (r[2] if len(r) > 2 else len(r[0]))
        except ImportError:                     # no Telethon, or not its files
            r, what = (b'TG 1 off\n' if path == '/g/v' else b'TG off\n', 'text/plain; charset=utf-8'), 'no Telethon'
        except Exception as e:
            r = b'TG net\n', 'text/plain; charset=utf-8'
            what = 'error %s line %s' % (type(e).__name__, traceback.extract_tb(e.__traceback__)[-1].lineno)
        print('/g %s %.1f s' % (what, time.time() - t), flush=True)     # not who, not what
        try:
            self.send_response(200)
            self.send_header('Content-Type', r[1])
            self.send_header('Content-Length', str(r[2] if len(r) > 2 else len(r[0])))
            self.send_header('Connection', 'close')
            self.end_headers()
            for b in r[0] if len(r) > 2 else r[:1]:
                self.wfile.write(b)
        except Exception:                       # gone away, or a file cut half way: the length tells
            pass
        finally:
            if len(r) > 2 and hasattr(r[0], 'close'):
                r[0].close()
        self.close_connection = True

    def do_POST(self):
        """a file for a chat; its length is told before"""
        if not self.near():
            return
        import tg
        u = urllib.parse.urlsplit(self.path)
        n = self.headers.get('Content-Length') or ''
        if u.path != '/g/u' or not re.fullmatch('[0-9]{1,9}', n):
            self.close_connection = True
            return
        q = dict(urllib.parse.parse_qsl(u.query, keep_blank_values=True))
        known = tg.Machines().known(q.get('k'))
        body, left = [], int(n)
        try:
            while left:                         # read to the end always: else the machine sees a cut connection, not the answer
                b = self.rfile.read(min(left, 65536))
                if not b:
                    break
                left -= len(b)
                if known and int(n) <= tg.FILE:
                    body.append(b)
        except OSError:
            pass
        if left:
            self.close_connection = True
            return
        self.chats(u.path, q, b''.join(body) if int(n) <= tg.FILE else False)

    def do_GET(self):
        if not self.near():
            return
        u = urllib.parse.urlsplit(self.path)
        q = dict(urllib.parse.parse_qsl(u.query, keep_blank_values=True))
        if u.path.startswith('/g/'):
            return self.chats(u.path, q)
        lang = q.get('l') if q.get('l') in WORDS else 'en'
        me = self.headers.get('Host') or ''
        if not re.fullmatch(r'[\w.:\[\]-]{1,100}', me):       # the ZiFi32 may tell none: then the address asked
            me = '%s:%d' % self.connection.getsockname()[:2]
        elif not re.search(r':\d+$', me) and self.server.server_address[1] != 80:       # or its name without the port
            me += ':%d' % self.server.server_address[1]
        typ = 'text/html; charset=utf-8'
        t = time.time()
        try:
            if u.path == '/t' and q.get('u'):
                b = page(q['u'], lang, me, int(q['p']) if re.fullmatch(r'[1-9]\d?', q.get('p') or '') else 1)
            elif u.path == '/v':                # «Норка» asks if it is there
                b, typ = ('GATE 2 pictures' if ARGS.chrome or ARGS.pages else 'GATE 2 text').encode(), 'text/plain; charset=utf-8'
            elif u.path == '/p':
                b, typ = tiled(q, lang), 'application/x-malvina-tiles'
            elif u.path == '/i' and q.get('u'):
                b, typ = picture(q['u'], q.get('b') == '1'), 'image/png'
            else:
                b = b'<title>gate</title><p>The web gateway of Burrow, Malvina OS: /t?u=ADDRESS'
            what = '%d bytes' % len(b)
        except Gone as e:
            b, typ, what = b'GATE %s\n' % str(e).encode(), 'text/plain; charset=utf-8', ' '.join(w for w in str(e).split() if '//' not in w)
        except Exception as e:                  # a page's oddity: said, the gateway lives on
            b, typ, what = b'GATE empty\n', 'text/plain; charset=utf-8', 'error %s line %s' % (type(e).__name__, traceback.extract_tb(e.__traceback__)[-1].lineno)
        print('%s %s %.1f s' % (u.path[:3], what, time.time() - t), flush=True)          # no addresses on purpose
        try:
            self.send_response(200)
            self.send_header('Content-Type', typ)
            self.send_header('Content-Length', str(len(b)))
            self.send_header('Connection', 'close')
            self.end_headers()
            self.wfile.write(b)
        except OSError:
            pass

    def log_message(self, *a):
        pass


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = os.name != 'nt'       # there it would let two gateways have one port

    def server_bind(self):                      # not http.server's: it looks for this computer's name, half a minute on a Mac
        socketserver.TCPServer.server_bind(self)
        self.server_name, self.server_port = self.server_address[:2]

    def handle_error(self, request, client_address):
        pass


def main():
    a = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    a.add_argument('--port', type=int, default=8059)
    a.add_argument('--bind', default='0.0.0.0')
    a.add_argument('--no-chrome', action='store_true')
    a.add_argument('--chrome', help='the browser\'s program (else found by itself)')
    a.add_argument('--allow-private', action='store_true', help='also addresses of the home network (the tests)')
    a.add_argument('--pages', help='a Python file whose Pages() draws instead of Chrome (the tests)')
    a.add_argument('--telegram', help='a Python file whose Wire() stands for Telegram (the tests)')
    a.add_argument('--telegram-login', action='store_true', help='sign in to Telegram here in the terminal (the gateway stopped), then end')
    a.add_argument('--telegram-code', action='store_true', help='a new code for Telega on Malvina, good for 5 minutes, then end')
    v = a.parse_args()
    ARGS.allow_private, ARGS.telegram = v.allow_private, v.telegram
    if v.telegram_login:
        import tg
        sys.exit(not tg.terminal(wire()))
    if v.telegram_code:
        import tg
        c = tg.Machines().code()
        print('%s %s' % (c[:4], c[4:]))
        return
    if v.pages:
        space = {}
        with open(v.pages, encoding='utf-8') as src:
            exec(compile(src.read(), v.pages, 'exec'), space)
        ARGS.pages = space['Pages']
    ARGS.chrome = None if v.no_chrome else v.chrome or chrome.find()
    run(Server((v.bind, v.port), Handler))


def run(s):
    """till it is stopped: Ctrl+C, a signal, s.shutdown() (app.py)"""
    f = Filter()
    f.start()
    ARGS.proxy = f.port
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))                    # Chrome goes with it
    print('gate: port %d, %s' % (s.server_address[1], 'Chrome for the pages of scripts' if ARGS.chrome else 'no Chrome'), flush=True)
    try:
        s.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        if PICS:
            PICS.stop()


if __name__ == '__main__':
    main()
