#!/usr/bin/env python3
"""О7.2 o7midi: the test's sounds (make) and the emulator's MIDI bytes and SND output against OS-API 64 (check).

  midicheck.py make <dir>                 the test's WAV files: info (stereo), warning (mono), error (mono, a LIST chunk
                                          of odd length before "data")
  midicheck.py check <dir> <midi.txt> <out.wav>

MIDI expected: Master Volume 50 % (F0 7F 7F 04 01 7F 3F F7); the running-status call as it is; 6 System Exclusive
blocks of two writers (tags 41 / 42, each in its order 0..2), whole, in any interleaving of blocks; the child's bytes;
then B3 7B 00, B5 7B 00 (its note-on channels, not 7: velocity 0) before the test's mark FE 20 ms
later; nothing more.
SND: silence, info, silence, the first frames of warning (cut by the next request), silence, error, silence, error."""
import struct
import sys


def rnd_frames(seed, n, ch):
    out, s = [], seed
    for _ in range(n * ch):
        s = (s * 1103515245 + 12345) & 0xFFFFFFFF
        v = ((s >> 8) % 20000) - 10000
        out.append(v if v else 1)                  # no zero sample: a segment is the run of non-silent frames
    return out


def wav_bytes(samples, ch, extra=b''):
    data = struct.pack('<%dh' % len(samples), *samples)
    fmt = b'fmt ' + struct.pack('<IHHIIHH', 16, 1, ch, 48000, 48000 * 2 * ch, 2 * ch, 16)
    body = b'WAVE' + fmt + extra + b'data' + struct.pack('<I', len(data)) + data
    return b'RIFF' + struct.pack('<I', len(body)) + body


SOUNDS = {   # name: (seed, frames, channels, extra chunk)
    'info': (11, 3000, 2, b''),
    'warning': (12, 4000, 1, b''),
    'error': (13, 3500, 1, b'LIST' + struct.pack('<I', 5) + b'abcde' + b'\0'),
}


def frames_of(name):         # what the FIFO plays: (L, R)
    seed, n, ch, _ = SOUNDS[name]
    s = rnd_frames(seed, n, ch)
    return [(s[2 * i], s[2 * i + 1]) for i in range(n)] if ch == 2 else [(x, x) for x in s]


def make(d):
    for name, (seed, n, ch, extra) in SOUNDS.items():
        with open('%s/%s.wav' % (d, name), 'wb') as f:
            f.write(wav_bytes(rnd_frames(seed, n, ch), ch, extra))


def check_midi(path):
    b = [int(x, 16) for x in open(path).read().split()]
    i = 0
    want = [0xF0, 0x7F, 0x7F, 0x04, 0x01, 0x7F, 0x3F, 0xF7, 0x90, 0x3C, 0x64, 0x40, 0x64, 0xF8, 0x43, 0xFE, 0x64]
    if b[:len(want)] != want:
        return 'the start (Master Volume, the running-status call): %s' % ' '.join('%02X' % x for x in b[:len(want)])
    i = len(want)
    nxt = {0x41: 0, 0x42: 0}
    for k in range(6):
        blk = b[i:i + 200]
        if len(blk) < 200 or blk[0] != 0xF0 or blk[1] != 0x7D or blk[2] not in nxt or blk[199] != 0xF7:
            return 'System Exclusive block %d at byte %d not whole: %s' % (k, i, ' '.join('%02X' % x for x in blk[:8]))
        tag, n = blk[2], blk[3]
        if n != nxt[tag]:
            return 'writer %02X: block %d where %d was due' % (tag, n, nxt[tag])
        if blk[4:199] != [(j * 7 + tag + n) & 0x7F for j in range(4, 199)]:
            return 'writer %02X block %d: its bytes differ' % (tag, n)
        nxt[tag] += 1
        i += 200
    rest = b[i:]
    want = [0x93, 0x40, 0x64, 0x95, 0x41, 0x64, 0x97, 0x42, 0x00, 0xB3, 0x7B, 0x00, 0xB5, 0x7B, 0x00, 0xFE,
            0xF0, 0x7F, 0x7F, 0x04, 0x01, 0x00, 0x00, 0xF7,     # OS-API 67: muted: Master Volume 0
            0xF0, 0x7F, 0x7F, 0x04, 0x01, 0x32, 0x66, 0xF7,     # unmuted, 80 % (13106); the same again: none
            0xF0, 0x7F, 0x7F, 0x04, 0x01, 0x32, 0x66, 0xF7]     # snd started again: from sound.cfg
    if rest != want:
        return 'after the blocks: %s, want %s' % (' '.join('%02X' % x for x in rest), ' '.join('%02X' % x for x in want))
    return None


def check_wav(path):
    raw = open(path, 'rb').read()
    n = struct.unpack('<I', raw[40:44])[0] // 4
    s = struct.unpack('<%dh' % (2 * n), raw[44:44 + 4 * n])
    got = list(zip(s[0::2], s[1::2]))
    segs, k = [], 0
    while k < n:
        while k < n and got[k] == (0, 0):
            k += 1
        if k >= n:
            break
        e = k
        while e < n and got[e] != (0, 0):
            e += 1
        segs.append(got[k:e])
        k = e
    info, warning, error = frames_of('info'), frames_of('warning'), frames_of('error')
    if len(segs) != 4:
        return '%d sound segments, want 4 (info; warning cut; error; error): lengths %s' % (len(segs), [len(x) for x in segs])
    if segs[0] != info:
        return 'info differs (%d frames, want %d)' % (len(segs[0]), len(info))
    c = len(segs[1])
    if c >= len(warning) or segs[1] != warning[:c]:
        return 'warning: not cut, or not its first %d frames' % c
    if segs[2] != error or segs[3] != error:
        return 'error differs'
    return 'midicheck: SND: info %d frames, warning cut after %d of %d, error %d twice: sample by sample' % (
        len(info), c, len(warning), len(error))


def main():
    if sys.argv[1] == 'make':
        make(sys.argv[2])
        return
    e = check_midi(sys.argv[3])
    if e:
        print('midicheck: MIDI: ' + e)
        sys.exit(1)
    print('midicheck: MIDI: Master Volume, refused calls silent, running status as sent, 6 blocks of 2 writers whole, '
          'notes off on 3 and 5 only')
    r = check_wav(sys.argv[4])
    print(r if r.startswith('midicheck') else 'midicheck: SND: ' + r)
    sys.exit(0 if r.startswith('midicheck') else 1)


if __name__ == '__main__':
    main()
