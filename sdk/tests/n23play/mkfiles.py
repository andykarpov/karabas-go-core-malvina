#!/usr/bin/env python3
"""Н2.3 n23play: the files of /disk/Snd. s.mp3: an ID3v2.3 tag (TPE1, TIT2 in UTF-16: Cyrillic), then MPEG frames
(the model plays any bytes after the mark at 128 kbit/s), 160 000 bytes: 10 s; t.xm: an XM's header with its name;
u.it: an IT's ("IMPM"); r.m3u: s.mp3, t.xm, a radio (#EXTINF titles); c.mod: a ProTracker song (mkmod.py), played
by ZiFi32's tracker or, without the module, by micromod.   mkfiles.py <dir> <mkmod.py>"""
import os
import struct
import subprocess
import sys

d, mkmod = sys.argv[1], sys.argv[2]
os.makedirs(d, exist_ok=True)


def frame(fid, text):
    b = b'\x01' + text.encode('utf-16')     # with the BOM
    return fid + struct.pack('>I', len(b)) + b'\0\0' + b


tags = frame(b'TPE1', 'Кино') + frame(b'TIT2', 'Звезда по имени Солнце') + bytes(64)
syn = bytes([(len(tags) >> 21) & 127, (len(tags) >> 14) & 127, (len(tags) >> 7) & 127, len(tags) & 127])
head = b'ID3\x03\x00\x00' + syn + tags
body = bytearray()
while len(head) + len(body) < 160000:
    body += b'\xff\xfb\x90\x00' + bytes(((i * 7) & 255) for i in range(413))
open(os.path.join(d, 's.mp3'), 'wb').write(head + bytes(body[:160000 - len(head)]))
xm = b'Extended Module: ' + b'Malvina demo tune'.ljust(20) + b'\x1a' + b'FastTracker v2.00   ' + b'\x04\x01'
open(os.path.join(d, 't.xm'), 'wb').write(xm + bytes(((i * 13) & 255) for i in range(6000)))
it = b'IMPM' + b'Space debris'.ljust(26, b'\0')
open(os.path.join(d, 'u.it'), 'wb').write(it + bytes(((i * 3) & 255) for i in range(3000)))
open(os.path.join(d, 'r.m3u'), 'w', encoding='utf-8').write(
    '#EXTM3U\n#EXTINF:10,Кино — Звезда по имени Солнце\ns.mp3\n'
    '#EXTINF:-1,Malvina demo tune\nt.xm\n'
    '#EXTINF:-1,Радио Мальвина\nhttp://radio.example/live\n')
# v.ogg (Н2.4): an Ogg Vorbis head (44.1 kHz) and a last page of granule 882000 (20 s) on 32 KB: by the module's
# BITRATE (128 kbit/s here) 2 s
og = bytearray(32768)
og[0:4] = b'OggS'
og[28:35] = b'\x01vorbis'
og[40:44] = struct.pack('<I', 44100)
og[-40:-36] = b'OggS'
og[-34:-26] = struct.pack('<q', 882000)
open(os.path.join(d, 'v.ogg'), 'wb').write(bytes(og))
subprocess.check_call([sys.executable, mkmod, os.path.join(d, 'c.mod'), '4', '5', '1', '16'])
