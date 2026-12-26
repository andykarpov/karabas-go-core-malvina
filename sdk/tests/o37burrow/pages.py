"""О59.3: pages for tools/gate/gate.py --pages in the tests, instead of Chrome: the same pictures on any computer (no fonts).
Each deed is told to the tests' server: GET /pic/<deed> of the page's host."""
import urllib.parse
import urllib.request

from PIL import Image, ImageDraw

H = 1500
KINDS = {1: (40, 80, 160), 2: (255, 255, 255), 3: (200, 200, 200), 4: (230, 240, 200)}
# x, y, w, h, kind, what a press does
PLACES = {'/app': [(20, 20, 100, 30, 1, 'go /two'), (140, 20, 100, 30, 1, 'at 1000'), (260, 20, 100, 30, 1, 'paint'), (380, 20, 100, 30, 1, 'file /demo.zip'), (500, 20, 100, 30, 1, 'late'),
                   (20, 80, 300, 30, 2, ''), (20, 130, 300, 30, 3, ''), (340, 80, 100, 30, 4, ''), (20, 1100, 200, 30, 1, 'go /two')],
          '/two': [(20, 300, 200, 40, 1, 'go /app')], '/tall': []}


class Pages:
    def open(self, w, h, lang):
        return Page(w, h)

    def close(self):
        pass


class Page:
    def __init__(self, w, h):
        self.w, self.h, self.at, self.url, self.color, self.typed, self.left = w, h, 0, '', 0, '', -1
        self.zoom = 100

    def say(self, what):
        try:
            urllib.request.urlopen(urllib.parse.urljoin(self.url, '/pic/' + what), timeout=5).close()
        except OSError:
            pass

    def path(self):
        p = urllib.parse.urlsplit(self.url).path
        return p if p in PLACES else '/app'

    def size(self, w, h, zoom=100):
        self.w, self.h, self.zoom = w, h, zoom
        self.say('size/%d-%d' % (w, zoom))

    def go(self, url):
        self.url, self.at, self.color, self.typed, self.left = url, 0, 0, '', -1
        self.say('go' + self.path())

    def info(self):
        return {'title': 'Страница ' + self.path(), 'url': self.url, 'h': {'/app': H, '/two': 600, '/tall': 12000}[self.path()], 'o': [list(p[:5]) for p in PLACES[self.path()]]}

    def shot(self, y0, y1):
        self.say('shot/%d-%d' % (y0, y1))
        if self.left > 0:                       # "late": something comes by itself a little after
            self.left -= 1
            if not self.left:
                self.color = 2
        im = Image.new('RGB', (self.w, y1 - y0), (245, 245, 240) if self.path() == '/app' else (220, 235, 250))
        d = ImageDraw.Draw(im)
        for y in range(y0 // 100 * 100, y1, 100):                       # a ruler: a bar as long as the hundred's number
            d.rectangle((self.w - 20 - y // 100 * 10, y - y0 + 40, self.w - 20, y - y0 + 50), fill=(180, 60, 40))
        for x, y, w, h, k, _ in PLACES[self.path()]:
            d.rectangle((x, y - y0, x + w - 1, y - y0 + h - 1), fill=KINDS[k], outline=(0, 0, 0))
        if self.path() == '/tall':                                      # no two tiles the same
            for y in range(y0 // 128 * 128, y1, 128):
                for x in range(0, self.w, 128):
                    d.rectangle((x + 10, y - y0 + 10, x + 14 + x // 128 * 8, y - y0 + 14 + y // 128), fill=(0, 90, 160))
        if self.zoom != 100:
            d.rectangle((640, 60 - y0, 645, 60 + self.zoom - y0), fill=(200, 0, 200))
        if self.color:
            d.rectangle((400, 200 - y0, 600, 320 - y0), fill=((250, 200, 0), (0, 160, 90))[self.color - 1])
        for i in range(len(self.typed.encode())):
            d.rectangle((26 + 5 * i, 86 - y0, 28 + 5 * i, 104 - y0), fill=(0, 0, 0))
        if self.path() == '/app' and y1 > 180:                          # many colours: a photograph
            for i in range(200):
                for j in range(100):
                    if 0 <= 200 + j - y0 < im.height:
                        im.putpixel((50 + i, 200 + j - y0), (i, 2 * j, (i * j) // 80))
        return im

    def covered(self, x, y):
        return False

    def click(self, x, y):
        self.say('click/%d-%d' % (x, y))
        self.at = 0
        for px, py, w, h, k, do in PLACES[self.path()]:
            if px <= x < px + w and py <= y < py + h and do:
                do, arg = (do + ' ').split(' ')[:2]
                if do == 'go':
                    self.url, self.color, self.typed = urllib.parse.urljoin(self.url, arg), 0, ''
                    return True
                if do == 'at':
                    self.at = int(arg)
                elif do == 'file':
                    import chrome
                    raise chrome.Download(urllib.parse.urljoin(self.url, arg))
                elif do == 'late':
                    self.left = 2
                else:
                    self.color = 1
        return False

    def text(self, s):
        self.say('text/' + urllib.parse.quote(s))
        self.typed = s
        return False

    def close(self):
        pass
