#!/usr/bin/env python3
"""О24 o24cat: srv.py <www> <port file> <log>: the catalogue's made-up server. /ok/, /old/, /next/: the folders; over /ok/:
/slow/ (a big file 8 ms a 2 KB), /bad/ (a byte of each big file changed), /cut/ (a big file's first asking broken off
in its middle), /sig/ (a letter of the catalogue changed), /none/ (nothing there). /many/: updates, one broken off once, two always damaged; /gone/: its files 503; /behind/: over /ok/, its files not there (404); /late/: the catalogue after 3 s (О32). /sys/: with a newer system; /sysslow/."""
import http.server
import os
import sys
import time

WWW, PORT, LOG = sys.argv[1:4]
cut = set()


class H(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        mode, _, path = self.path[1:].partition('/')
        with open(LOG, 'a') as f:
            f.write(self.path + '\n')
        real = os.path.join(WWW, mode if mode in ('old', 'next', 'many', 'olds') else 'many' if mode == 'gone' else 'sys' if mode[:3] == 'sys' else 'ok', path)
        if mode == 'gone' and path.startswith('files/'):
            self.send_error(503)
            return
        if mode == 'late':
            time.sleep(3)
        if mode == 'none' or mode == 'behind' and path.startswith('files/') or '..' in path or not os.path.isfile(real):
            self.send_error(404)
            return
        d = open(real, 'rb').read()
        big = len(d) == 90000
        if mode == 'bad' and big:
            d = d[:70000] + bytes([d[70000] ^ 1]) + d[70001:]
        if mode == 'sig' and path == 'catalog.txt':
            d = d.replace(b'Chess', b'Chesz')
        if mode == 'many' and d.startswith(b'DAMAGED '):
            d = b'd' + d[1:]
        self.send_response(200)
        self.send_header('Content-Length', str(len(d)))
        self.end_headers()
        if mode == 'cut' and big and path not in cut:
            cut.add(path)
            self.wfile.write(d[:40000])
            return
        if mode == 'many' and d.startswith(b'CUT once') and path not in cut:
            cut.add(path)
            self.wfile.write(d[:1000])
            return
        try:
            for k in range(0, len(d), 2048):
                self.wfile.write(d[k:k + 2048])
                if mode in ('slow', 'sysslow') and big:
                    time.sleep(0.008)
        except OSError:                  # cancelled there
            pass

    def log_message(self, *a):
        pass


s = http.server.ThreadingHTTPServer(('127.0.0.1', 0), H)
open(PORT + '.t', 'w').write(str(s.server_port) + '\n')
os.rename(PORT + '.t', PORT)
s.serve_forever()
