#!/usr/bin/env python3
"""О18.2 o18mcode: a stand-in for karabas.uk /api/malvina/code (karabas-go-api) for the online checks of mcodetest.py.
The reply by a word of the question: show, slow, garbage, esc, big, limit, e404, noans, multi; else a plain answer.
Every request's query goes to the log file, one JSON line each.
  fakesrv.py LOG [PORT]   -> prints its port (PORT if free, else any), serves until killed"""
import json
import sys
import time
import urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

LOG = sys.argv[1]


class H(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.0'

    def log_message(self, *a):
        pass

    def do_GET(self):
        u = urllib.parse.urlsplit(self.path)
        raw = u.query
        q = urllib.parse.parse_qs(raw, keep_blank_values=True)
        with open(LOG, 'a', encoding='utf-8') as f:
            f.write(json.dumps({'path': u.path, 'raw': raw, 'q': {k: v[0] for k, v in q.items()}}, ensure_ascii=False) + '\n')
        text = q.get('q', [''])[0]
        ru = q.get('l', [''])[0] == 'ru'
        code = 200
        if ru and 'покажи' in text:     # the frames in Russian (shots.sh)
            body = ('MC1 ok\ntool Read(/System/kernel.mvx)\nres Прочитано 41 220 байт. Всё понятно. Ничего не понятно.\n'
                    'tool Update(task.c)\nres +1 -1 строка\ndel   41 -   if (bug) crash();\nadd   41 +   if (bug) crash(); /* TODO */\n'
                    'say Баг исправлен на сервере. Теперь он там и живёт.\n')
        elif ru:
            body = 'MC1 ok\nsay Привет с karabas.uk! Сервер тоже ничего не понимает, но быстрее.\n'
        elif 'show' in text:
            body = ('MC1 ok\ntool Read(/System/kernel.mvx)\nres Read 41 220 bytes.\ntool Update(task.c)\nres +1 -1 line\n'
                    'del   41 -   if (bug) crash();\nadd   41 +   if (bug) crash(); /* TODO */\nsay Bug fixed by the server.\n')
        elif 'slow' in text:
            time.sleep(6)
            body = 'MC1 ok\nsay Too late.\n'
        elif 'garbage' in text:
            body = '<html><body>Not here</body></html>\n'
        elif 'esc' in text:
            body = 'MC1 ok\nsay A\x1b[2JB\x07C \U0001F600 D\x1b]0;x\x07E\nunknown tag line\n'
        elif 'big' in text:
            body = 'MC1 ok\n' + ''.join('say line %d %s\n' % (i, 'x' * 300) for i in range(40))
        elif 'limit' in text:
            body = 'MC1 limit\nsay Too many questions, wait a minute.\n'
        elif 'e404' in text:
            code, body = 404, 'MC1 ok\nsay A 404 page.\n'
        elif 'noans' in text:
            body = 'MC1 ok\ntool Read(x)\n'
        elif 'multi' in text:
            body = 'MC1 ok\nsay First paragraph.\nsay Second paragraph.\nnote a grey note\n'
        else:
            if 'hello' in text:
                time.sleep(1)           # the spinner seen
            body = 'MC1 ok\nsay Server says hi.\n'
        b = body.encode('utf-8', 'surrogatepass')
        self.send_response(code)
        self.send_header('Content-Type', 'text/plain; charset=utf-8')
        self.send_header('Content-Length', str(len(b)))
        try:
            self.end_headers()
            self.wfile.write(b)
        except OSError:                 # the client gone (a time out, Esc)
            pass


try:
    s = ThreadingHTTPServer(('127.0.0.1', int(sys.argv[2]) if len(sys.argv) > 2 else 0), H)
except OSError:
    s = ThreadingHTTPServer(('127.0.0.1', 0), H)
print(s.server_address[1], flush=True)
s.serve_forever()
