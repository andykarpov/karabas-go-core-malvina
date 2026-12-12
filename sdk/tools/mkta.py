#!/usr/bin/env python3
"""Н1.3: the roots file of lib tls (/disk/System/Certs/roots.ta) from PEM certificates: each one's subject (the DER of
its Name, as BearSSL compares it) and public key, so the board decodes no certificate at a connect.

usage: mkta.py out.ta [--time SECONDS] [--keep-expired] file.pem ...

The file (big endian): "MVTA", u16 version 1, u16 count, i64 built (seconds since 1970: the earliest time lib tls
believes its clock; a clock before it = not set), then count entries:
  u16 dn_len, dn, u8 flags (1: a CA), u8 type (1 RSA: u16 n_len, n, u16 e_len, e; 2 EC: u8 curve (BearSSL: 23 P-256,
  24 P-384, 25 P-521), u16 q_len, q).
A certificate expired at --time (default: now) is left out (said on stderr) unless --keep-expired; a key of another
kind (DSA, Ed25519) too. Same subject and key twice: once."""
import base64, re, struct, sys, time, calendar

def der(b, i):
    """(tag, header length, content length) at i"""
    tag = b[i]; l = b[i + 1]; h = 2
    if l & 0x80:
        n = l & 0x7F
        l = int.from_bytes(b[i + 2:i + 2 + n], 'big'); h += n
    return tag, h, l

def children(b, i):
    tag, h, l = der(b, i)
    j, end = i + h, i + h + l
    out = []
    while j < end:
        t, hh, ll = der(b, j)
        out.append((t, j, hh, ll))
        j += hh + ll
    return out

OID_RSA = bytes.fromhex('2a864886f70d010101')
OID_EC = bytes.fromhex('2a8648ce3d0201')
CURVES = {bytes.fromhex('2a8648ce3d030107'): 23, bytes.fromhex('2b81040022'): 24, bytes.fromhex('2b81040023'): 25}

def asn1_time(b, t, j, h, l):
    s = b[j + h:j + h + l].decode()
    if t == 0x17:   # UTCTime YYMMDDHHMMSSZ
        y = int(s[:2]); y += 2000 if y < 50 else 1900; s = str(y) + s[2:]
    return calendar.timegm(time.strptime(s[:14], '%Y%m%d%H%M%S'))

def parse(cert):
    tbs = children(cert, 0)[0]
    f = children(cert, tbs[1])
    k = 1 if f[0][0] == 0xA0 else 0          # [0] version
    validity, subject, spki = f[k + 3], f[k + 4], f[k + 5]
    nb, na = [asn1_time(cert, *v) for v in children(cert, validity[1])]
    dn = cert[subject[1]:subject[1] + subject[2] + subject[3]]
    alg, bits = children(cert, spki[1])
    ac = children(cert, alg[1])
    oid = cert[ac[0][1] + ac[0][2]:ac[0][1] + ac[0][2] + ac[0][3]]
    bs = cert[bits[1] + bits[2] + 1:bits[1] + bits[2] + bits[3]]   # the BIT STRING less its unused-bits byte
    ca = 0
    for t, j, h, l in f[k + 6:]:            # [3] extensions: basicConstraints cA
        if t != 0xA3: continue
        for _, ej, eh, el in children(cert, children(cert, j)[0][1]):
            ex = children(cert, ej)
            eo = cert[ex[0][1] + ex[0][2]:ex[0][1] + ex[0][2] + ex[0][3]]
            if eo == bytes.fromhex('551d13'):
                v = cert[ex[-1][1] + ex[-1][2]:ex[-1][1] + ex[-1][2] + ex[-1][3]]   # OCTET STRING: SEQ { BOOLEAN cA? }
                ca = 1 if len(v) >= 5 and v[2] == 0x01 and v[4] != 0 else 0
    if oid == OID_RSA:
        seq = children(bs, 0)
        n = bs[seq[0][1] + seq[0][2]:seq[0][1] + seq[0][2] + seq[0][3]].lstrip(b'\0')
        e = bs[seq[1][1] + seq[1][2]:seq[1][1] + seq[1][2] + seq[1][3]].lstrip(b'\0')
        key = struct.pack('>BH', 1, len(n)) + n + struct.pack('>H', len(e)) + e
    elif oid == OID_EC:
        c = cert[ac[1][1] + ac[1][2]:ac[1][1] + ac[1][2] + ac[1][3]]
        if c not in CURVES: return None
        key = struct.pack('>BBH', 2, CURVES[c], len(bs)) + bs
    else:
        return None
    return dn, ca, key, nb, na

def pems(path):
    for m in re.finditer(r'-----BEGIN CERTIFICATE-----(.*?)-----END CERTIFICATE-----', open(path).read(), re.S):
        yield base64.b64decode(''.join(m.group(1).split()))

def main():
    a = sys.argv[1:]
    out = a.pop(0)
    now = int(time.time()); keep = False
    if '--time' in a: i = a.index('--time'); now = int(a[i + 1]); del a[i:i + 2]
    if '--keep-expired' in a: a.remove('--keep-expired'); keep = True
    seen, ents = set(), []
    for p in a:
        for c in pems(p):
            r = parse(c)
            if not r:
                print(f'mkta: {p}: a key of another kind, left out', file=sys.stderr); continue
            dn, ca, key, nb, na = r
            if na < now and not keep:
                print(f'mkta: {p}: expired {time.strftime("%Y-%m-%d", time.gmtime(na))}, left out', file=sys.stderr); continue
            if (dn, key) in seen: continue
            seen.add((dn, key))
            ents.append(struct.pack('>H', len(dn)) + dn + bytes([ca]) + key)
    data = b'MVTA' + struct.pack('>HHq', 1, len(ents), now) + b''.join(ents)
    open(out, 'wb').write(data)
    print(f'mkta: {len(ents)} roots, {len(data)} bytes')

main()
