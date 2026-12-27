#!/usr/bin/env python3
"""О64, by hand: the board's second USB serial port <-> a TCP server (a real node of real.sh).
   bridge.py /dev/serial/by-id/...-if02 127.0.0.1:4403"""
import os
import select
import socket
import sys
import termios
import tty

t = os.open(sys.argv[1], os.O_RDWR | os.O_NOCTTY)
tty.setraw(t, termios.TCSANOW)
host, port = sys.argv[2].rsplit(':', 1)
s = socket.create_connection((host, int(port)))
while True:
    for x in select.select([t, s], [], [])[0]:
        b = os.read(t, 4096) if x is t else s.recv(4096)
        if not b:
            sys.exit('closed: ' + ('the board' if x is t else 'the node'))
        if x is t:
            s.sendall(b)
        else:
            while b:
                b = b[os.write(t, b):]
