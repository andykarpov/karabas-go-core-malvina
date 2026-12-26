"""О63 o49bbs: a BBS's side of XMODEM and of Punter C1 for bbssrv.py: written from their descriptions apart from apps/bbs/xfer.c, in another
way: blocking, whole blocks; on zmpy.py's Line."""
import binascii
import threading


def start(ln, say, want):                       # said each second until want comes: the user opens a window meanwhile
    done = threading.Event()

    def again():
        ln.put(say)
        while not done.wait(1):
            ln.put(say)
    t = threading.Thread(target=again, daemon=True)
    t.start()
    b = b''
    while not b.endswith(want):
        b = (b + ln.get())[-3:]
    done.set()
    t.join()
    return want


def word(ln, *want):
    b = b''
    while True:
        b = (b + ln.get())[-3:]
        if b in want:
            return b


# ---------------------------------------------------------------- XMODEM
def x_send(ln, data):                           # blocks of 1024, then of 128; the third is damaged once
    data += b'\x1a' * (-len(data) % 128)
    while ln.get() != b'C':
        pass
    k, at, back = 1, 0, 0
    while at < len(data):
        n = 1024 if len(data) - at >= 1024 else 128
        d = data[at:at + n]
        b = bytes([2 if n == 1024 else 1, k & 255, ~k & 255]) + d + binascii.crc_hqx(d, 0).to_bytes(2, 'big')
        ln.put(b[:50] + bytes([b[50] ^ 4]) + b[51:] if k == 3 and not back else b)
        a = ln.get()
        while a not in b'\x06\x15':
            a = ln.get()
        if a == b'\x06':
            k, at = k + 1, at + n
        else:
            back += 1
    ln.put(b'\x04')
    while ln.get() != b'\x06':
        pass
    return back


def x_recv(ln):
    got, k = b'', 1
    c = start(ln, b'C', b'\x01')
    while c != b'\x04':
        if c == b'\x01':
            b = b''.join(ln.get() for _ in range(132))
            good = b[0] == k & 255 and b[1] == ~k & 255 and binascii.crc_hqx(b[2:], 0) == 0
            if good and k == 2 and not got[128:]:
                k += 1
                got += b[2:130]
                ln.put(b'\x15')                # as if it had come broken: once more, the same number
                again = b''.join(ln.get() for _ in range(133))
                if again[1:] != b:
                    raise ValueError('another block instead')
                ln.put(b'\x06')
            elif good:
                k += 1
                got += b[2:130]
                ln.put(b'\x06')
            else:
                ln.put(b'\x15')
        c = ln.get()
    ln.put(b'\x06')
    return got


# ---------------------------------------------------------------- Punter C1
def block(d, size, index):
    b = bytes([size]) + index.to_bytes(2, 'little') + d
    a = c = 0
    for v in b:
        a = a + v & 0xFFFF
        c ^= v
        c = (c << 1 | c >> 15) & 0xFFFF
    return a.to_bytes(2, 'little') + c.to_bytes(2, 'little') + b


def p_out(ln, blocks, spoil):
    back = 0
    word(ln, b'GOO')
    for k, b in enumerate(blocks):
        while True:
            ln.put(b'ACK')
            word(ln, b'S/B')
            bad = k == spoil and not back
            ln.put(b[:-1] + bytes([b[-1] ^ 1]) if bad else b)
            if word(ln, b'GOO', b'BAD') == b'GOO':
                break
            back += 1
    ln.put(b'ACK')
    word(ln, b'S/B')
    ln.put(b'SYN')
    word(ln, b'SYN')
    ln.put(b'S/B')
    return back


def p_send(ln, data, kind):
    p_out(ln, [block(bytes([kind]), 0, 0xFFFF)], None)
    parts = [data[i:i + 248] for i in range(0, len(data), 248)]
    sizes = [len(p) + 7 for p in parts] + [0]
    return p_out(ln, [block(b'', sizes[0], 0)] + [block(p, sizes[k + 1], 0xFFFF if k == len(parts) - 1 else k + 1) for k, p in enumerate(parts)], 3)


def p_in(ln, size):
    got, back = b'', 0
    start(ln, b'GOO', b'ACK')
    while True:
        ln.put(b'S/B')
        b = b''.join(ln.get() for _ in range(size))
        if block(b[7:], b[4], b[5] | b[6] << 8) != b or (not back and got[248:]):
            back += 1
            ln.put(b'BAD')
            word(ln, b'ACK')
            continue
        got += b[7:]
        ln.put(b'GOO')
        word(ln, b'ACK')
        if b[6] == 255:
            break
        size = b[4]
    ln.put(b'S/B')
    word(ln, b'SYN')
    ln.put(b'SYN')
    word(ln, b'S/B')
    return got, back


def p_recv(ln):
    kind, _ = p_in(ln, 8)
    got, back = p_in(ln, 7)
    return got, kind[0], back
