#!/usr/bin/env python3
"""О70.4 o70ssh: an SSH 2 server of the test (python cryptography), 127.0.0.1: sshsrv.py <keys dir> <mode> [port] prints its port; a line a connection
on stderr. The user "user", the password "secret". <keys dir>: the server's keys, made when missing (rsa.pem, ec.pem; other.pem for "other").
Modes, joined by "+":
  rsa / ec: only that key; e37: an RSA key with another exponent; ed: only an Ed25519 name; other: another RSA key (the same server set up anew)
  nostrict, lie (strict, yet an IGNORE before NEWKEYS), early (one before all), guess (a wrong first packet of the key exchange), oldkex (no curve25519), nochacha
  badsig, mac (a packet changed on its way), zero (its public key is 0), cut (the connection cut at NEWKEYS)
  banner, kbd (questions only), pubkey, newpw (wants a new password), refuse (no session)
  small (its window: 100 bytes), rekey (new keys after every 20000 bytes sent), noise (IGNORE, DEBUG, keepalives among the rest)
  glue (all it has to say until it waits: together), text (words before its version), http (not an SSH server), fuzz<N> (packets broken at random, before and after the keys)"""
import hashlib
import os
import random
import re
import socket
import struct
import sys
import threading

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, padding, rsa, x25519
from cryptography.hazmat.primitives.asymmetric.utils import decode_dss_signature
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms
from cryptography.hazmat.primitives.poly1305 import Poly1305

keys, modes = sys.argv[1], sys.argv[2]
mode = set(modes.split('+'))
CHACHA = b'chacha20-poly1305@openssh.com'
SV = b'SSH-2.0-Test_1.0 for Malvina'


def prime(r, bits):
    while True:
        n = r.getrandbits(bits) | 3 << bits - 2 | 1
        if n % 65537 != 1 and all(n % q for q in (3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53)) and all(pow(a, n - 1, n) == 1 for a in (2, 3, 5)):
            return n


def key(name):                          # always the same keys (their fingerprints are in the frames), known to all: for this test only
    p = os.path.join(keys, name + '.pem')
    if not os.path.exists(p):
        if name == 'ec':
            k = ec.derive_private_key(int.from_bytes(hashlib.sha256(b'o70ssh').digest(), 'big') >> 1, ec.SECP256R1())
        else:
            r, b = random.Random(name), 1536 if name == 'rsa' else 1024
            e = 65537 if name != 'e37' else 37
            x, y = prime(r, b), prime(r, b)
            d = pow(e, -1, (x - 1) * (y - 1))
            k = rsa.RSAPrivateNumbers(x, y, d, d % (x - 1), d % (y - 1), pow(y, -1, x), rsa.RSAPublicNumbers(e, x * y)).private_key()
        with open(p, 'wb') as f:
            f.write(k.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
    return serialization.load_pem_private_key(open(p, 'rb').read(), None)


RSA, EC, OTHER = key('e37' if 'e37' in mode else 'rsa'), key('ec'), key('other')
if 'other' in mode:
    RSA = OTHER


def st(b):
    return struct.pack('>I', len(b)) + b


def mp(n):
    b = n.to_bytes(n.bit_length() // 8 + 1, 'big') if n else b''
    return st(b)


class End(Exception):
    pass


class Conn:
    def __init__(self, c, n):
        self.c, self.buf, self.n = c, b'', n
        self.txs = self.rxs = 0
        self.tk = self.rk = None
        self.sid = None
        self.strict = False
        self.sent = 0
        self.held, self.out = [], b''
        self.asked = 0
        m = re.search(r'fuzz(\d+)', modes)
        self.fz = random.Random(int(m.group(1)) * 1000 + n) if m else None

    def raw(self, n):
        while len(self.buf) < n:
            self.flush()
            b = self.c.recv(65536)
            if not b:
                raise End('closed by the client')
            self.buf += b
        r, self.buf = self.buf[:n], self.buf[n:]
        return r

    @staticmethod
    def cc(k, seq, ctr, b):
        return Cipher(algorithms.ChaCha20(k, struct.pack('<Q', ctr) + struct.pack('>Q', seq)), None).encryptor().update(b)

    def get(self):
        h = self.raw(4)
        n = struct.unpack('>I', self.cc(self.rk[32:], self.rxs, 0, h) if self.rk else h)[0]
        if n > 35000 or n < 5:
            raise End('a wrong length %d' % n)
        b = self.raw(n)
        if self.rk:
            t = self.raw(16)
            if Poly1305.generate_tag(self.cc(self.rk[:32], self.rxs, 0, bytes(32)), h + b) != t:
                raise End('a wrong tag')
            if n % 8:
                raise End('not a multiple of 8')
            b = self.cc(self.rk[:32], self.rxs, 1, b)
        elif (n + 4) % 8:
            raise End('not a multiple of 8')
        self.rxs += 1
        if b[0] < 4:
            raise End('a short padding')
        return b[1:n - b[0]]

    def put(self, p, bad=False):
        if self.fz and self.fz.random() < (0.25 if self.tk else 0.12) and p[0] != 21:
            p = bytearray(p)
            for _ in range(self.fz.randint(1, 4)):
                what = self.fz.random()
                i = self.fz.randrange(len(p))
                if what < 0.5:
                    p[i] = self.fz.choice([0, 1, 255, 128, self.fz.randrange(256)])
                elif what < 0.75 and len(p) > 2:
                    del p[max(1, i):]
                else:
                    p[i:i] = self.fz.randbytes(self.fz.randint(1, 40))
            p = bytes(p)
        pad = 8 - (len(p) + (1 if self.tk else 5)) % 8
        if pad < 4:
            pad += 8
        b = bytes([pad]) + p + os.urandom(pad)
        h = struct.pack('>I', len(b))
        if self.tk:
            h = self.cc(self.tk[32:], self.txs, 0, h)
            b = self.cc(self.tk[:32], self.txs, 1, b)
            t = Poly1305.generate_tag(self.cc(self.tk[:32], self.txs, 0, bytes(32)), h + b)
            if bad:
                b = bytes([b[0] ^ 1]) + b[1:]
            b += t
        self.txs += 1
        self.out += h + b
        if 'glue' not in mode:
            self.flush()

    def flush(self):
        self.c.sendall(self.out)
        self.out = b''

    def expect(self, *t):
        while True:
            if self.held and self.tk and not self.inkex:
                p = self.held.pop(0)
            else:
                p = self.get()
            if p[0] in (2, 3, 4):
                continue
            if p[0] == 1:
                raise End('the client left: ' + p[9:9 + struct.unpack('>I', p[5:9])[0]].decode())
            if p[0] not in t:
                raise End('type %d, not %s' % (p[0], t))
            return p

    def kex(self):
        self.inkex = True
        first = self.sid is None
        kx = [b'diffie-hellman-group14-sha256'] if 'oldkex' in mode else [b'curve25519-sha256', b'ecdh-sha2-nistp256']
        if 'guess' in mode:
            kx = [b'ecdh-sha2-nistp256'] + kx
        if first and 'nostrict' not in mode:
            kx.append(b'kex-strict-s-v00@openssh.com')
        hk = [b'ssh-ed25519'] if 'ed' in mode else [b'rsa-sha2-256'] if 'rsa' in mode else [b'ecdsa-sha2-nistp256'] if 'ec' in mode else [b'ssh-ed25519', b'ecdsa-sha2-nistp256', b'rsa-sha2-512', b'rsa-sha2-256']
        ci = b'aes128-ctr' if 'nochacha' in mode else CHACHA + b',aes128-ctr'
        s = bytes([20]) + os.urandom(16) + st(b','.join(kx)) + st(b','.join(hk)) + st(ci) * 2 + st(b'hmac-sha2-256') * 2 + st(b'none,zlib@openssh.com') * 2 + st(b'') * 2 \
            + bytes([1 if 'guess' in mode else 0]) + bytes(4)
        if first and 'nostrict' not in mode and 'early' in mode:
            self.put(bytes([2]) + st(b'x'))
        self.put(s)
        if 'guess' in mode:
            self.put(bytes([30]) + st(b'\x04' * 65))
        c = None
        while c is None:
            p = self.get()
            if p[0] == 20:
                c = p
            elif p[0] >= 80 and not first:
                self.held.append(p)                     # sent before it saw ours
            elif p[0] not in (2, 3, 4):
                raise End('type %d in the key exchange' % p[0])
        lists, at = [], 17
        for _ in range(10):
            n = struct.unpack('>I', c[at:at + 4])[0]
            lists.append(c[at + 4:at + 4 + n].split(b','))
            at += 4 + n
        self.strict = self.strict or (first and b'kex-strict-c-v00@openssh.com' in lists[0] and 'nostrict' not in mode)
        alg = next((a for a in lists[1] if a in hk), None)
        if b'curve25519-sha256' not in kx or not alg or CHACHA not in lists[2] or CHACHA not in ci.split(b','):
            raise End('nothing in common')
        q = self.expect(30)[5:]
        x = x25519.X25519PrivateKey.generate()
        k = x.exchange(x25519.X25519PublicKey.from_public_bytes(q))
        if 'zero' in mode:
            k = bytes(32)
        f = bytes(32) if 'zero' in mode else x.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)
        if alg == b'rsa-sha2-256':
            pn = RSA.public_key().public_numbers()
            ks = st(b'ssh-rsa') + mp(pn.e) + mp(pn.n)
        else:
            ks = st(b'ecdsa-sha2-nistp256') + st(b'nistp256') + st(EC.public_key().public_bytes(serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint))
        K = mp(int.from_bytes(k, 'big'))
        H = hashlib.sha256(st(self.cv) + st(SV) + st(c) + st(s) + st(ks) + st(q) + st(f) + K).digest()
        if self.sid is None:
            self.sid = H
        sg = H if 'badsig' not in mode else bytes(32)
        if alg == b'rsa-sha2-256':
            sig = st(RSA.sign(sg, padding.PKCS1v15(), hashes.SHA256()))
        else:
            a, b = decode_dss_signature(EC.sign(sg, ec.ECDSA(hashes.SHA256())))
            sig = st(mp(a) + mp(b))
        self.put(bytes([31]) + st(ks) + st(f) + st(st(alg) + sig))
        if 'lie' in mode:
            self.put(bytes([2]) + st(b'x'))
        if 'cut' in mode:
            raise End('cut')
        self.put(bytes([21]))
        if self.strict:
            self.txs = 0

        def d(l):
            o = hashlib.sha256(K + H + l + self.sid).digest()
            return o + hashlib.sha256(K + H + o).digest()
        self.tk = d(b'D')
        self.expect(21)
        self.rk = d(b'C')
        if self.strict:
            self.rxs = 0
        self.inkex = False
        return alg

    def noise(self, wait=True):
        if 'noise' in mode:
            self.put(bytes([2]) + st(b'noise'))
            self.put(bytes([80]) + st(b'keepalive@openssh.com') + b'\1')
            self.asked += 1
            if wait:
                self.expect(82)
                self.asked -= 1
            self.put(bytes([4, 0]) + st(b'debug') + st(b''))

    def auth(self):
        p = self.expect(5)
        self.put(bytes([6]) + p[1:])
        if 'banner' in mode:
            self.put(bytes([53]) + st('Welcome\x1b[31m!\nПривет\n'.encode()) + st(b''))
        ways = b'keyboard-interactive' if 'kbd' in mode else b'publickey' if 'pubkey' in mode else b'publickey,password,keyboard-interactive'
        while True:
            p = self.expect(50)
            f, at = [], 1
            for _ in range(3):
                n = struct.unpack('>I', p[at:at + 4])[0]
                f.append(p[at + 4:at + 4 + n])
                at += 4 + n
            ok = False
            if f[2] == b'password':
                n = struct.unpack('>I', p[at + 1:at + 5])[0]
                pw = p[at + 5:at + 5 + n]
                if 'newpw' in mode and pw == b'secret':
                    self.put(bytes([60]) + st(b'change it') + st(b''))
                    continue
                ok = (f[0], pw) == (b'user', b'secret')
            elif f[2] == b'keyboard-interactive':
                self.put(bytes([60]) + st(b'Two questions') + st(b'') + st(b'') + struct.pack('>I', 2) + st(b'Password: ') + b'\0' + st(b'Colour? ') + b'\1')
                a = self.expect(61)
                n = struct.unpack('>I', a[5:9])[0]
                ok = f[0] == b'user' and a[1:5] == b'\0\0\0\2' and a[9:9 + n] == b'secret' and a[9 + n:] == st(b'blue')
                if ok:
                    self.put(bytes([60]) + st(b'') + st(b'') + st(b'') + bytes(4))      # and none, as PAM does
                    if self.expect(61) != bytes([61]) + bytes(4):
                        raise End('no empty answer')
            if ok:
                self.put(bytes([52]))
                return
            self.put(bytes([51]) + st(ways) + b'\0')

    # the channel
    def send(self, b, err=False):
        while b:
            while not self.win:
                self.msg()
            k = min(len(b), self.win, self.max)
            self.put((bytes([95]) + struct.pack('>II', self.peer, 1) if err else bytes([94]) + struct.pack('>I', self.peer)) + st(b[:k]))
            b = b[k:]
            self.win -= k
            self.sent += k
            if 'rekey' in mode and self.sent > 20000:
                self.sent = 0
                self.kex()

    def msg(self):
        p = self.expect(82, 93, 94, 96, 97, 98) if self.asked else self.expect(93, 94, 96, 97, 98)
        if p[0] == 82:
            self.asked -= 1
        if p[0] == 93:
            self.win += struct.unpack('>I', p[5:9])[0]
        elif p[0] == 94:
            self.inp += p[9:]
            self.mine -= len(p) - 9
            if self.mine < 0:
                raise End('more than the window')
            if self.mine == 0 or self.mine < 1000 and 'small' not in mode:
                g = 100 if 'small' in mode else 65536
                self.mine += g
                self.put(bytes([93]) + struct.pack('>II', self.peer, g))
        elif p[0] == 96:
            self.ieof = True
        elif p[0] == 98 and p[9:22] == b'window-change':
            self.size = struct.unpack('>II', p[23:31])
        elif p[0] == 97:
            raise End('closed')

    def line(self):
        while b'\r' not in self.inp and b'\n' not in self.inp and not self.ieof:
            self.msg()
        m = re.match(rb'([^\r\n]*)[\r\n]?', self.inp)
        self.inp = self.inp[m.end():]
        return m.group(1)

    def session(self):
        p = self.expect(90)
        n = struct.unpack('>I', p[1:5])[0]
        self.peer, self.win, self.max = struct.unpack('>III', p[5 + n:17 + n])
        self.mine = 100 if 'small' in mode else 65536
        self.inp, self.ieof, self.size, pty = b'', False, None, None
        if 'refuse' in mode:
            self.put(bytes([92]) + struct.pack('>II', self.peer, 1) + st(b'no') + st(b''))
            raise End('refused')
        self.noise()
        self.put(bytes([91]) + struct.pack('>IIII', self.peer, 7, self.mine, 32768))
        while True:
            p = self.expect(98)
            n = struct.unpack('>I', p[5:9])[0]
            w, a = p[9:9 + n], p[10 + n:]
            if struct.unpack('>I', p[1:5])[0] != 7:
                raise End('another channel')
            if w == b'pty-req':
                n = struct.unpack('>I', a[:4])[0]
                pty = (a[4:4 + n].decode(),) + struct.unpack('>II', a[4 + n:12 + n]) + (a[24 + n:].hex(),)
            self.put(bytes([99]) + struct.pack('>I', self.peer))
            if w in (b'shell', b'exec'):
                cmd = a[4:].decode() if w == b'exec' else None
                break
        code = 0
        if cmd is None:
            self.send(b'pty %s %dx%d %s\r\n$ ' % (pty[0].encode(), pty[1], pty[2], pty[3].encode()) if pty else b'no pty\n')
            while True:
                l = self.line()
                self.send(l.replace(b'\3', b'^C') + b'\r\n')
                l = l.lstrip(b'\3')
                if l == b'exit' or self.ieof:
                    break
                if l == b'size':
                    while not self.size:
                        self.msg()
                    self.send(b'%dx%d\r\n' % self.size)
                if l.startswith(b'big'):
                    self.send(bytes(97 + i % 26 for i in range(int(l[3:]))) + b'\r\n')
                self.send(b'$ ')
            code = 3
        elif cmd == 'cat':
            while not self.ieof or self.asked or self.inp:     # send() waits for the window by msg(): the last bytes and the EOF may come there
                if not self.inp:
                    self.msg()
                b, self.inp = self.inp, b''
                self.send(b)
                if b:
                    self.noise(False)
        elif cmd.startswith('big '):
            self.send(bytes((i * 7 + (i >> 8)) & 255 for i in range(int(cmd[4:]))))
        elif cmd.startswith('exit '):
            code = int(cmd[5:])
        elif cmd == 'err':
            self.send(b'to out\n')
            self.send(b'to err\n', True)
        elif cmd == 'mac':
            self.put(bytes([94]) + struct.pack('>I', self.peer) + st(b'x'), True)
        else:
            self.send(('[%s]%s\n' % (cmd, ' pty' if pty else '')).encode())
        self.put(bytes([96]) + struct.pack('>I', self.peer))
        if cmd == 'kill':
            self.put(bytes([98]) + struct.pack('>I', self.peer) + st(b'exit-signal') + b'\0' + st(b'KILL') + b'\0' + st(b'') + st(b''))
        else:
            self.put(bytes([98]) + struct.pack('>I', self.peer) + st(b'exit-status') + b'\0' + struct.pack('>I', code))
        self.put(bytes([97]) + struct.pack('>I', self.peer))
        while self.get()[0] != 97:
            pass
        if self.asked:
            raise End('a keepalive not answered')

    def run(self):
        if 'text' in mode:
            self.c.sendall(b'Hello,\r\nwords first\r\n')
        if 'http' in mode:
            self.c.sendall(b'HTTP/1.0 400 Bad\r\n\r\n' + b'x' * 3000)
            return
        self.c.sendall(SV + b'\r\n')
        v = b''
        while not v.endswith(b'\n'):
            v += self.raw(1)
        self.cv = v.rstrip(b'\r\n')
        alg = self.kex()
        print('key', alg.decode(), 'strict' if self.strict else 'not strict', file=sys.stderr, flush=True)
        self.auth()
        self.session()
        print('all', file=sys.stderr, flush=True)


def serve(c, n):
    c.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    c.settimeout(0.4 if 'fuzz' in modes else 120)
    try:
        Conn(c, n).run()
    except (End, OSError) as e:
        print('end:', e, file=sys.stderr, flush=True)
    except (struct.error, IndexError, AttributeError) as e:
        print('end: broken:', e, file=sys.stderr, flush=True)
    finally:
        c.close()


s = socket.socket()
s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
s.bind(('127.0.0.1', int(sys.argv[3]) if len(sys.argv) > 3 else 0))
s.listen(16)
print(s.getsockname()[1], flush=True)
n = 0
while True:
    c, _ = s.accept()
    n += 1
    threading.Thread(target=serve, args=(c, n), daemon=True).start()
