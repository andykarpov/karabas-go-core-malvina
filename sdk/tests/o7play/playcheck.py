#!/usr/bin/env python3
"""О7.4 o7play: Play.mvx's files, its sound and its MIDI against the same done here.

  playcheck.py make <dir> <mkmod.py> <modref>     the files of /disk/Snd (and c.raw: c.mod by upstream micromod on the PC)
  playcheck.py check <dir> <out.wav> <midi.txt> <run output>
  playcheck.py frames <shots dir> <run output> <ref dir> [--update]   the windows (PLAYSHOT) against ref/<name>.png
                                                                       (shot while playing: the info line, the bars, the time
                                                                       line blanked; some bar lit)
                                                                       (--update: written, after a look)

The files: a.wav (22050 Hz stereo 16 bit, 1.2 s), b.wav (8 kHz mono 8 bit, 12 s), c.mod (4 channels, 5.8 s; mkmod.py
seed 5, a pattern of 16 rows), d.mid (SMF 1, 3 tracks: a tempo change, running status, a SysEx, a program, a
controller, a bend, the drums), e.wav (24 bit: not played); the WAVs have a chunk of an odd size (padded) before "data", z.mod (not a module), notes.txt (not listed).

The sound: segment 1 = a.wav from its start to its end at the window's volume 192 (sndcheck.py's voice: the stream
at its rate to 48 kHz); segment 3 = c.mod mixed at 24 kHz to its end (rounded up to 1024 frames), volume 192; segment 4 = the same from
0:05 (→ while stopped: micromod skips to it without mixing). The
segments are the output's runs that are not silent, in order; segment 2 (b.wav: played, stopped, played from 0:05,
paused, on) is only counted: 3 runs, the pause at once
(the second run ~1.15 s, then ~0.65 s silent). The MIDI out: d.mid's channel events in time order (the tracks' order at the same tick), the notes'
velocity * 192 / 256 (at least 1), then at its end the player's "all off" (Bn 40 00 Bn 7B 00 on the 16 channels),
then the system's at the program's end (Bn 7B 00 on the channels it played notes on)."""
import os
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'o7snd'))
import sndcheck as SC  # noqa: E402

VOL = 192


def wav(path, rate, ch, bits, frames, gen):
    data = bytearray()
    for k in range(frames):
        for c in range(ch):
            v = gen(k, c)
            if bits == 8:
                data.append(v & 255)
            elif bits == 16:
                data += struct.pack('<h', v)
            else:
                data += struct.pack('<i', v << 8)[:3]
    bpf = ch * bits // 8
    fmt = struct.pack('<HHIIHH', 1, ch, rate, rate * bpf, bpf, bits)
    body = b'WAVE' + b'fmt ' + struct.pack('<I', len(fmt)) + fmt + b'LIST' + struct.pack('<I', 5) + b'INFOx\0' + b'data' + struct.pack('<I', len(data)) + bytes(data)
    open(path, 'wb').write(b'RIFF' + struct.pack('<I', len(body)) + body)


def gen_a(k, c):                        # never 0 (a run is what is not silent): a saw and a square apart
    v = ((k * 37) % 4000 - 2000) * 7 if c == 0 else (5000 if (k // 50) % 2 else -5000) + k % 13
    return v if v else 1


def gen_b(k, c):
    return 128 + (40 if (k // 20) % 2 else -40) + (k % 7)


def vlq(v):
    out = [v & 0x7F]
    v >>= 7
    while v:
        out.append(0x80 | (v & 0x7F))
        v >>= 7
    return bytes(reversed(out))


def track(events):
    """events: (delta, bytes) -> an MTrk chunk"""
    b = b''.join(vlq(d) + e for d, e in events) + b'\x00\xff\x2f\x00'
    return b'MTrk' + struct.pack('>I', len(b)) + b


def midi_file():
    t0 = [(0, b'\xff\x03\x0aTest Waltz'), (0, b'\xff\x51\x03\x07\xa1\x20'), (960, b'\xff\x51\x03\x03\xd0\x90')]
    t1 = [(0, b'\xc0\x05'), (0, b'\xb0\x07\x64'), (0, b'\x90\x3c\x64'), (240, b'\x3c\x00'), (0, b'\x40\x50'),
          (0, b'\xf0\x05\x7e\x7f\x09\x01\xf7'), (240, b'\x90\x40\x00'), (0, b'\xe0\x00\x48'), (240, b'\x90\x43\x7f'),
          (480, b'\x80\x43\x40'), (240, b'\x90\x3c\x01'), (480, b'\x3c\x00')]
    t2 = [(0, b'\x99\x24\x7f'), (480, b'\x89\x24\x00'), (0, b'\xc1\x30'), (0, b'\x91\x30\x60'), (720, b'\x91\x30\x00'),
          (480, b'\xd1\x20'), (240, b'\x99\x26\x50'), (240, b'\x26\x00')]
    hdr = b'MThd' + struct.pack('>IHHH', 6, 1, 3, 480)
    return hdr + track(t0) + track(t1) + track(t2), (t0, t1, t2)


def midi_expect(tracks):
    evs, k = [], 0
    for tr in tracks:
        tick, rs = 0, 0
        for d, e in tr:
            tick += d
            if e[0] == 0xFF or e[0] == 0xF0:
                rs = 0
                continue
            if e[0] & 0x80:
                rs = e[0]
                data = e[1:]
            else:
                data = e
            evs.append((tick, k, bytes([rs]) + data))
            k += 1
    evs.sort(key=lambda x: (x[0], x[1]))
    out, played = [], set()
    for _, _, m in evs:
        m = bytearray(m)
        if m[0] & 0xF0 == 0x90 and m[2]:
            played.add(m[0] & 15)
            v = m[2] * VOL // 256
            m[2] = v if v else 1
        out += m
    for c in range(16):
        out += [0xB0 | c, 0x40, 0, 0xB0 | c, 0x7B, 0]
    for c in sorted(played):
        out += [0xB0 | c, 0x7B, 0]
    return out


def make(d, mkmod, modref):
    os.makedirs(d, exist_ok=True)
    wav(os.path.join(d, 'a.wav'), 22050, 2, 16, 26460, gen_a)
    wav(os.path.join(d, 'b.wav'), 8000, 1, 8, 96000, gen_b)
    wav(os.path.join(d, 'e.wav'), 44100, 2, 24, 1000, lambda k, c: k)
    subprocess.check_call([sys.executable, mkmod, os.path.join(d, 'c.mod'), '4', '5', '1', '16'])
    open(os.path.join(d, 'd.mid'), 'wb').write(midi_file()[0])
    open(os.path.join(d, 'z.mod'), 'w').write('not a module, only text\n' * 60)
    open(os.path.join(d, 'notes.txt'), 'w').write('notes\n')
    open(os.path.join(d, 'c.cases'), 'w').write('c.mod 24000 0\nc.mod 24000 6\n')   # the song (whole 1024s); 6 s on
    subprocess.check_call([modref, d, os.path.join(d, 'c.cases'), os.path.join(d, 'c.raw')], stdout=subprocess.DEVNULL)


def runs(frames):
    """the output's runs that are not silent: (start, frames)"""
    out, k, n = [], 0, len(frames)
    while k < n:
        if frames[k] == (0, 0):
            k += 1
            continue
        j = k
        while j < n and frames[j] != (0, 0):
            j += 1
        out.append((k, j - k))
        k = j
    return out


def first_diff(got, want):
    for i, (g, w) in enumerate(zip(got, want)):
        if g != w:
            return i
    return min(len(got), len(want))


def check(d, outwav, midi, run):
    bad = 0
    raw = open(outwav, 'rb').read()
    at = raw.index(b'data') + 8
    pcm = raw[at:]
    frames = [struct.unpack('<hh', pcm[i:i + 4]) for i in range(0, len(pcm) - 3, 4)]
    # a.wav: S16 stereo 22050, the CPU's order (the player turned the bytes)
    a = open(os.path.join(d, 'a.wav'), 'rb').read()
    ad = a[a.index(b'data') + 8:]
    a_be = b''.join(ad[i + 1:i + 2] + ad[i:i + 1] for i in range(0, len(ad), 2))
    want_a = SC.mix([SC.Stream(22050, 2, 0, a_be, VOL, VOL)])
    raw2 = open(os.path.join(d, 'c.raw'), 'rb').read()    # big-endian stereo 16 bit, 24 kHz: the song (whole 1024s), then 6 s
    c_raw, c_on = raw2[:len(raw2) - 144384 * 4], raw2[len(raw2) - 144384 * 4:]   # 6 s: 141 x 1024
    want_c = SC.mix([SC.Stream(24000, 2, 0, c_raw, VOL, VOL)])
    n5 = -(-(len(c_raw) // 4 - 120000) // 1024) * 1024          # from 0:05: whole 1024s up to the song's end or past it
    packed = pcm[:len(frames) * 4]
    segs = []
    want_c5 = SC.mix([SC.Stream(24000, 2, 0, c_on[120000 * 4:(120000 + n5) * 4], VOL, VOL)])   # → 0:05 while stopped, played
    for name, want in (('a.wav', want_a), ('c.mod', want_c), ('c.mod from 0:05', want_c5)):
        i0 = next(i for i, f in enumerate(want) if f != (0, 0))   # where it is: its first 64 frames not silent
        key = b''.join(struct.pack('<hh', *f) for f in want[i0:i0 + 64])
        at = packed.find(key, segs[-1][1] * 4 if segs else 0)
        while at >= 0 and at % 4:
            at = packed.find(key, at + 1)
        if at < 0:
            print('playcheck: %s: not in the output' % name)
            return 1
        st = at // 4 - i0
        if any(f != (0, 0) for f in frames[max(0, st - 2400):st]) and name == 'c.mod':
            print('playcheck: c.mod: sound just before it')
            bad += 1
        got = frames[st:st + len(want)]
        if got != want:
            i = first_diff(got, want)
            print('playcheck: %s: %d frames from %d, first wrong at %d: %s, want %s' % (name, len(want), st, i, got[i] if i < len(got) else None, want[i] if i < len(want) else None))
            bad += 1
        if any(f != (0, 0) for f in frames[st + len(want):st + len(want) + 2400]):
            print('playcheck: %s: sound after its end' % name)
            bad += 1
        segs.append((name, st + len(want)))
    b_runs = [r for r in runs(frames[segs[0][1]:segs[1][1] - len(want_c)]) if r[1] > 100]
    if len(b_runs) != 3:                # played; from 0:05 until paused; on again
        print('playcheck: b.wav: %d runs of sound between a.wav and c.mod, want 3' % len(b_runs))
        bad += 1
    elif not 43200 <= b_runs[1][1] <= 67200 or b_runs[2][0] - b_runs[1][0] - b_runs[1][1] < 19200:
        print('playcheck: b.wav: played %d frames until paused (Space after ~1.15 s), silent %d while paused (0.65 s): '
              'not stopped at once' % (b_runs[1][1], b_runs[2][0] - b_runs[1][0] - b_runs[1][1]))
        bad += 1
    got_m = [int(x, 16) for x in open(midi).read().split()]
    want_m = midi_expect(midi_file()[1])
    if got_m != want_m:
        i = first_diff(got_m, want_m)
        print('playcheck: MIDI: %d bytes, want %d; first wrong at %d: %s, want %s' % (len(got_m), len(want_m), i,
              ' '.join('%02X' % v for v in got_m[i:i + 6]), ' '.join('%02X' % v for v in want_m[i:i + 6])))
        bad += 1
    if bad:
        return 1
    print('playcheck: a.wav (%d frames at 48 kHz), c.mod (%d) and from 0:05 (%d) sample by sample at volume 192; b.wav: %d runs; MIDI: %d bytes '
          '(velocity * 192 / 256, all off at the end, the system\'s notes off)' % (len(want_a), len(want_c), len(want_c5), len(b_runs), len(want_m)))
    return 0


def frames(shots, run, ref, update):
    from PIL import Image
    bad, n = 0, 0
    for line in open(run, errors='replace'):
        if not line.startswith('PLAYSHOT '):
            continue
        p = line.split()
        name, cx, cy, ch = p[1], int(p[2]), int(p[3]), int(p[4])
        win = Image.open(os.path.join(shots, name + '_000.png')).convert('RGB').crop((cx - 1, cy - 25, cx - 1 + 420, cy + ch + 1))
        if len(p) == 5:                 # while playing: when it is shot is not exact; the changing parts blanked, the bars lit
            lit = sum(1 for y in range(25 + 80, 25 + 126) for x in range(19, 401)
                      if (lambda c: c[1] > c[0] + 60 and c[1] > c[2] + 60)(win.getpixel((x, y))))
            if lit < 20:
                print('playcheck: frame %s: no bar lit' % name)
                bad += 1
            for y0, y1 in ((25 + 38, 25 + 58), (25 + 80, 25 + 126), (25 + ch - 90, 25 + ch - 72)):
                win.paste((255, 0, 255), (1, y0, 419, y1))
        r = os.path.join(ref, name + '.png')
        n += 1
        if update:
            win.save(r)
            continue
        if not os.path.exists(r) or Image.open(r).convert('RGB').tobytes() != win.tobytes() or Image.open(r).size != win.size:
            print('playcheck: frame %s: not as %s' % (name, r))
            bad += 1
    print('playcheck: %d frames %s' % (n, 'written' if update else 'as the references' if not bad else 'compared'))
    return 1 if bad or not n else 0


def main():
    if sys.argv[1] == 'frames':
        sys.exit(frames(sys.argv[2], sys.argv[3], sys.argv[4], '--update' in sys.argv))
    if sys.argv[1] == 'make':
        make(sys.argv[2], sys.argv[3], sys.argv[4])
    else:
        sys.exit(check(*sys.argv[2:6]))


if __name__ == '__main__':
    main()
