"""О59.3: a living Chrome for the gateway's pictures: DevTools over a pipe (no port anybody could connect to), one browser,
an own store of cookies for each session. All of it by one thread at a time (tiles.py's lock)."""
import base64
import io
import json
import os
import queue
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time

from PIL import Image

MAXH = 30000                                    # a page is cut there: pixels
# a new window opens in the same one; what can be pressed
INJECT = """(()=>{window.open=u=>{if(u)location.href=u;return null};
addEventListener('click',e=>{const a=e.target.closest&&e.target.closest('a[target],form[target]');if(a)a.target='_self'},true);
addEventListener('submit',e=>{e.target.target='_self'},true)})()"""
INFO = """(()=>{const o=[],X=scrollX,Y=scrollY,T='a[href],button,input,textarea,select,summary,label,[role=button],[role=link],[role=tab],[role=menuitem],[role=checkbox],[onclick],[contenteditable=""],[contenteditable=true]';
for(const e of document.querySelectorAll(T)){if(o.length>=2500)break;if(e.disabled||e.type=='hidden')continue;
const s=getComputedStyle(e);if(s.visibility!='visible'||s.pointerEvents=='none')continue;
let k=1;if(e.tagName=='SELECT')k=4;else if(e.isContentEditable||e.tagName=='TEXTAREA')k=2;
else if(e.tagName=='INPUT'){const t=e.type;if(t=='password')k=3;else if(t=='file')continue;else if(!/^(button|submit|reset|image|checkbox|radio|range|color)$/.test(t))k=2}
for(const r of e.getClientRects()){if(r.width<4||r.height<4)continue;o.push([Math.round(r.left+X),Math.round(r.top+Y),Math.round(r.width),Math.round(r.height),k]);if(o.length>=2500)break}}
const d=document.documentElement,b=document.body;
return {title:document.title,url:location.href,h:Math.max(d?d.scrollHeight:0,b?b.scrollHeight:0,1),o}})()"""
FOCUS = """(()=>{const e=document.activeElement;if(!e||e===document.body)return 0;
if(e.tagName=='INPUT'||e.tagName=='TEXTAREA'){if(e.select)e.select();const f=e.form;
if(e.type=='search'||e.enterKeyHint=='search'||e.getAttribute('role')=='searchbox'||e.name=='q'||(!f&&e.tagName=='INPUT'))return 1;if(!f||e.tagName=='TEXTAREA')return 2;
return [...f.querySelectorAll('input:not([type]),input[type=text],input[type=search],input[type=email],input[type=url],input[type=tel],input[type=password],textarea')].filter(x=>x.offsetParent).length<2?1:2}
if(e.isContentEditable){getSelection().selectAllChildren(e);return 2}return 0})()"""
SELECT = """((x,y)=>{const e=document.elementFromPoint(x,y),s=e&&e.closest('select');if(!s||!s.options.length)return false;
let i=s.selectedIndex;for(let n=0;n<s.options.length;n++){i=(i+1)%s.options.length;if(!s.options[i].disabled)break}
s.selectedIndex=i;s.dispatchEvent(new Event('input',{bubbles:true}));s.dispatchEvent(new Event('change',{bubbles:true}));return true})"""

# what stays in its place while the page is scrolled: not seen; what sticks: where it is in the page
HIDE = """(()=>{const l=window.__gate||(window.__gate=[]),was=new Set(l.map(x=>x[0]));for(const e of document.querySelectorAll('body *')){
const p=getComputedStyle(e).position;if(p!='fixed'&&p!='sticky'||was.has(e)&&p!='sticky')continue;if(!was.has(e))l.push([e,e.getAttribute('style')]);
for(const [k,v] of p=='fixed'?[['transition','none'],['opacity','0']]:[['position','relative'],['inset','auto']])e.style.setProperty(k,v,'important')}})()"""
UNHIDE = """(()=>{for(const [e,s] of window.__gate||[])if(s===null)e.removeAttribute('style');else e.setAttribute('style',s);delete window.__gate})()"""


WIN = sys.platform == 'win32'


def find():
    """the program of Chrome, of Chromium, or of Edge (the same inside, and each Windows has it); None"""
    if WIN:
        for app in (r'Google\Chrome\Application\chrome.exe', r'Chromium\Application\chrome.exe', r'Microsoft\Edge\Application\msedge.exe'):
            for v in ('PROGRAMFILES', 'PROGRAMFILES(X86)', 'LOCALAPPDATA'):
                p = os.path.join(os.environ.get(v) or 'C:\\', app)
                if os.path.isfile(p):
                    return p
    elif sys.platform == 'darwin':
        for app in ('Google Chrome', 'Chromium', 'Microsoft Edge'):
            for d in ('/Applications', os.path.expanduser('~/Applications')):
                p = '%s/%s.app/Contents/MacOS/%s' % (d, app, app)
                if os.path.isfile(p):
                    return p
    return next((p for p in map(shutil.which, ('google-chrome', 'google-chrome-stable', 'chromium', 'chromium-browser', 'microsoft-edge')) if p), None)


def launch(args, **more):
    """a browser with its helpers as one group: end() stops them all"""
    if WIN:
        more['creationflags'] = subprocess.CREATE_NO_WINDOW
    else:
        more['start_new_session'] = True
    if sys.platform == 'darwin':                # else it asks the system's store of passwords, and waits
        args = [args[0], '--use-mock-keychain'] + args[1:]
    return subprocess.Popen(args, stdin=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **more)


def end(p):
    if WIN:
        if p.poll() is None:
            subprocess.run(['taskkill', '/F', '/T', '/PID', str(p.pid)], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, creationflags=subprocess.CREATE_NO_WINDOW)
    else:
        try:
            os.killpg(p.pid, signal.SIGKILL)
        except OSError:
            pass
    p.wait()


class Dead(Exception):
    """the browser went, or does not answer: it is started again"""


class Download(Exception):
    """a press gave a file, not a page: its address"""


class Refused(Exception):
    """a page did not open: Chrome's word for it"""


class Chrome:
    def __init__(self, path, proxy, ua):
        self.ua = ua
        self.dir = tempfile.TemporaryDirectory(prefix='gate-', ignore_cleanup_errors=True)
        r1, w1 = os.pipe()
        r2, w2 = os.pipe()

        def pipes():                            # Chrome reads 3, writes 4
            a, b = os.dup2(r1, 40), os.dup2(w2, 41)
            os.dup2(a, 3)
            os.dup2(b, 4)
            os.close(a)
            os.close(b)
        if WIN:                                 # no numbers there: the handles, by name
            import msvcrt
            hs = [msvcrt.get_osfhandle(r1), msvcrt.get_osfhandle(w2)]
            for h in hs:
                os.set_handle_inheritable(h, True)
            more, tell = {}, ['--remote-debugging-io-pipes=%d,%d' % tuple(hs)]          # close_fds=False: they are inherited
        else:
            more, tell = {'preexec_fn': pipes}, []
        self.p = launch([path, '--headless=new', '--remote-debugging-pipe', '--disable-gpu', '--no-first-run', '--disable-extensions', '--disable-sync', '--mute-audio', '--disable-quic',
                                   '--disable-background-networking', '--disable-component-update', '--hide-scrollbars', '--disable-lcd-text', '--user-data-dir=' + self.dir.name,
                         '--proxy-server=http://127.0.0.1:%d' % proxy, '--proxy-bypass-list=<-loopback>', '--force-webrtc-ip-handling-policy=disable_non_proxied_udp'] + tell + ['about:blank'],
                        close_fds=False, stdout=subprocess.DEVNULL, **more)
        os.close(r1)
        os.close(w2)
        self.w, self.r, self.buf, self.n, self.events = w1, r2, b'', 0, []
        self.came = queue.Queue()               # a pipe cannot be waited for with a time limit on Windows: a thread reads it
        threading.Thread(target=self.listen, daemon=True).start()
        self.navs = {}                          # how many pages each tab has opened

    def listen(self):
        k = b'-'
        while k:
            try:
                k = os.read(self.r, 1 << 20)
            except OSError:
                k = b''
            self.came.put(k)                    # b'': the browser went
        os.close(self.r)

    def send(self, method, sid, p):
        self.n += 1
        m = {'id': self.n, 'method': method, 'params': p}
        if sid:
            m['sessionId'] = sid
        try:
            os.write(self.w, json.dumps(m).encode() + b'\0')
        except OSError:
            raise Dead
        return self.n

    def get(self, end):
        """one message; None: the time is up"""
        while b'\0' not in self.buf:
            try:
                k = self.came.get(timeout=max(0, end - time.time()))
            except queue.Empty:
                return None
            if not k:
                self.came.put(k)                # so it stays
                raise Dead
            self.buf += k
        m, self.buf = self.buf.split(b'\0', 1)
        m = json.loads(m)
        if m.get('method') == 'Page.javascriptDialogOpening':       # it stops the page: agreed to at once
            self.send('Page.handleJavaScriptDialog', m.get('sessionId'), {'accept': True})
        elif 'method' in m:
            if m['method'] == 'Page.frameNavigated' and 'parentId' not in m['params']['frame']:
                self.navs[m.get('sessionId')] = self.navs.get(m.get('sessionId'), 0) + 1
            self.events.append(m)
            del self.events[:-500]
        return m

    def do(self, method, sid=None, till=12, **p):
        n, end = self.send(method, sid, p), time.time() + till
        while True:
            m = self.get(end)
            if m is None:
                raise Dead
            if m.get('id') == n:
                if 'error' in m:
                    raise Refused(m['error'].get('message', ''))
                return m['result']

    def seen(self, sid, names):
        return any(m.get('sessionId') == sid and m['method'] in names for m in self.events)

    def pump(self, sid, secs, until=()):
        """what comes for so long, or until one of those events"""
        end = time.time() + secs
        while time.time() < end and not (until and self.seen(sid, until)):
            self.get(end)

    def open(self, w, h, lang):
        return Page(self, w, h, lang)

    def close(self):
        end(self.p)
        try:
            os.close(self.w)
        except OSError:
            pass
        self.dir.cleanup()


class Page:
    def __init__(self, c, w, h, lang):
        self.c = c
        self.ctx = c.do('Target.createBrowserContext', disposeOnDetach=True)['browserContextId']
        c.do('Browser.setDownloadBehavior', behavior='deny', browserContextId=self.ctx, eventsEnabled=True)
        self.tid = c.do('Target.createTarget', url='about:blank', browserContextId=self.ctx)['targetId']
        self.at = 0
        self.sid = c.do('Target.attachToTarget', targetId=self.tid, flatten=True)['sessionId']
        self.do('Page.enable')
        self.do('Emulation.setUserAgentOverride', userAgent=c.ua, acceptLanguage=lang + ',en;q=0.7')
        self.do('Page.addScriptToEvaluateOnNewDocument', source=INJECT)
        self.size(w, h)

    def do(self, method, **p):
        return self.c.do(method, self.sid, **p)

    def js(self, s):
        r = self.do('Runtime.evaluate', expression=s, returnByValue=True)
        return r.get('result', {}).get('value')

    def size(self, w, h, zoom=100):
        """w, h, and all that comes in and goes out, in the picture's pixels; the site sees a window 100 / zoom times as big"""
        self.w, self.h, self.k = w, h, zoom / 100
        self.do('Emulation.setDeviceMetricsOverride', width=-(-w * 100 // zoom), height=-(-h * 100 // zoom), deviceScaleFactor=self.k, mobile=False)
        self.c.pump(self.sid, 0.3)

    def settle(self, secs):
        """after a press: a new page is waited for, else a moment for the scripts; True: a new page"""
        c = self.c
        c.pump(self.sid, secs, ('Page.frameNavigated', 'Page.frameStartedLoading'))
        self.file()
        if not c.seen(self.sid, ('Page.frameNavigated', 'Page.frameStartedLoading')):
            return False
        self.come()
        self.file()
        return any(m.get('sessionId') == self.sid and m['method'] == 'Page.frameNavigated' and 'parentId' not in m['params']['frame'] for m in c.events)

    def file(self):
        for m in self.c.events:
            if m['method'] == 'Browser.downloadWillBegin' and m['params']['url'].startswith('http'):
                raise Download(m['params']['url'])

    def come(self):
        """the page itself, then a few seconds for its pictures: some sites never end loading"""
        self.c.pump(self.sid, 12, ('Page.domContentEventFired', 'Page.loadEventFired', 'Page.frameStoppedLoading'))
        self.c.pump(self.sid, 4, ('Page.loadEventFired', 'Page.frameStoppedLoading'))
        self.c.pump(self.sid, 0.8)

    def go(self, url):
        self.c.events.clear()
        self.at = 0
        r = self.c.do('Page.navigate', self.sid, till=25, url=url)
        if r.get('errorText'):
            raise Refused(r['errorText'])
        self.come()
        self.at = self.now() if '#' in url else 0       # an address with a place on the page; not a site that goes to its field by itself: a window over the page is at the top
        self.scroll(0)

    def info(self):
        i = self.js(INFO) or {'title': '', 'url': '', 'h': 1, 'o': []}
        i['nav'] = self.c.navs.get(self.sid, 0)
        i['h'] = min(MAXH, max(round(i['h'] * self.k), self.h))
        i['o'] = [[round(v * self.k) for v in p[:4]] + p[4:] for p in i['o']]
        return i

    def scroll(self, y):
        self.js('scrollTo({top:%f,behavior:"instant"})' % (y / self.k))
        return self.now()

    def now(self):
        return round((self.js('scrollY') or 0) * self.k)

    def shot(self, y0, y1):
        """by windows, scrolled: captureBeyondViewport makes the site's window 1 x 1 for a moment, and the site lays itself out
        anew at each picture (resize, media queries). What is fixed is seen in the first window only"""
        im, y = Image.new('RGB', (self.w, y1 - y0), (255, 255, 255)), y0
        edge = 0 if self.k == 1 else 3          # a window's first and last rows can be half white: its size, its place are no whole pixels
        while y < y1:
            want = max(0, y - edge)
            top = self.scroll(want)
            if y == y0 and y:                   # pictures that load when they are scrolled to
                self.c.pump(self.sid, 0.4)
                top = self.now()
            if top:                             # each time: a window may come meanwhile
                self.js(HIDE)
            b = Image.open(io.BytesIO(base64.b64decode(self.do('Page.captureScreenshot', format='png')['data']))).convert('RGB')
            end = b.height if top < want - 1 else b.height - edge       # it went less far: the page's end, no window after this one
            if not 0 <= y - top < end:
                break
            im.paste(b.crop((0, y - top, self.w, end)), (0, y - y0))
            y = top + end
        self.js(UNHIDE)
        self.scroll(0)
        return im

    def covered(self, x, y):
        """a window that stays in its place (cookies ..) lies there: below the first screen it is not in the picture, and takes the press"""
        top = self.scroll(y - self.h // 2) if y >= self.h else self.scroll(0)
        c = self.js('''((x,y)=>{for(let e=document.elementFromPoint(x,y);e&&e!=document.body&&e!=document.documentElement;e=e.parentElement||(e.getRootNode()||{}).host)
if(getComputedStyle(e).position=='fixed')return true;return false})(%f,%f)''' % (x / self.k, (y - top) / self.k))
        self.scroll(0)
        return bool(c)

    def click(self, x, y):
        """True: a new page came; at: where the page scrolled itself (a link to a place on it)"""
        self.c.events.clear()
        self.at = 0
        top = self.scroll(y - self.h // 2) if y >= self.h else self.scroll(0)
        px, py = x / self.k, (y - top) / self.k
        if not self.js('%s(%f,%f)' % (SELECT, px, py)):
            for t, b in (('mouseMoved', 'none'), ('mousePressed', 'left'), ('mouseReleased', 'left')):
                self.do('Input.dispatchMouseEvent', type=t, x=px, y=py, button=b, clickCount=0 if b == 'none' else 1)
        new = self.settle(0.8)
        now = self.now()
        if new or abs(now - top) > 8:
            self.at = now
        self.scroll(0)
        return new

    def text(self, s):
        """into the field pressed before, all of it anew; the only field of a form: Enter too. None: no field there"""
        k = self.js(FOCUS)
        if not k:
            return None
        self.c.events.clear()
        if s:
            self.do('Input.insertText', text=s)
        else:
            for t in ('keyDown', 'keyUp'):
                self.do('Input.dispatchKeyEvent', type=t, key='Delete', code='Delete', windowsVirtualKeyCode=46)
        if k == 1:
            for t in ('keyDown', 'keyUp'):
                self.do('Input.dispatchKeyEvent', type=t, key='Enter', code='Enter', windowsVirtualKeyCode=13, **({'text': '\r'} if t == 'keyDown' else {}))
        return self.settle(1.2)

    def close(self):
        self.c.do('Target.disposeBrowserContext', browserContextId=self.ctx)
