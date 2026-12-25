#!/usr/bin/env python3
"""О59.3, by hand (needs Chrome): what a site notices while the gateway takes its pictures. From the root: python3 -B sdk/tests/o37burrow/quiet.py
Right: no 'resize', 'vv', 'mq', 'ro' at any shot, only 'scroll' below the first window (captureBeyondViewport gave a window of 1 x 1)."""
import sys, time, http.server, threading
sys.path.insert(0, 'tools/gate')
import chrome, gate, shutil
page = b'''<title>t</title><body style="margin:0;height:5000px"><div style="position:fixed;top:0;height:40px;width:100%;background:red"></div><div id=v style="height:100vh;background:#cde"></div>
<iframe src="/f"></iframe><script>var L=[];for(const t of ['resize','scroll','visibilitychange','focus','blur'])addEventListener(t,()=>L.push(t+':'+innerWidth+'x'+innerHeight+'@'+Math.round(scrollY)));
visualViewport.addEventListener('resize',()=>L.push('vv'));for(const q of ['(min-height:600px)','(min-width:900px)'])matchMedia(q).addEventListener('change',()=>L.push('mq '+q));
new ResizeObserver(()=>L.push('ro '+v.offsetHeight)).observe(v);new IntersectionObserver(e=>L.push('io '+e[0].isIntersecting)).observe(document.querySelector('iframe'))</script>'''
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        self.send_response(200); self.send_header('Content-Type', 'text/html'); self.end_headers(); self.wfile.write(b'x' if self.path == '/f' else page)
s = http.server.ThreadingHTTPServer(('127.0.0.1', 0), H); threading.Thread(target=s.serve_forever, daemon=True).start()
gate.ARGS.allow_private = True
f = gate.Filter(); f.start()
c = chrome.Chrome(shutil.which('google-chrome') or shutil.which('chromium'), f.port, gate.UA)
try:
    p = c.open(726, 454, 'ru')
    p.go('http://127.0.0.1:%d/' % s.server_address[1])
    def ev(what):
        time.sleep(.3); print('%-34s' % what, p.js('L.splice(0)'), flush=True)
    ev('opened')
    for a, b in ((0, 454), (0, 512), (384, 1024), (2560, 3200)):
        im = p.shot(a, b); ev('shot %d-%d %s' % (a, b, im.size))
    p.size(726, 454, 50); ev('zoom 50 (a resize is right here)'); p.shot(0, 512); ev('shot 0-512 at 50'); p.info(); ev('info')
finally:
    c.close()
