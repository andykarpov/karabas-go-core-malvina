#!/usr/bin/env python3
"""Н1.3 n1tlsc: tools/mkta.py checked against another parser (python cryptography): the roots of the real roots.ta
(os/tls/certs: Mozilla's set + the Let's Encrypt intermediates), each entry's subject DER, CA flag and key.
usage: tacheck.py <roots.ta> <pem> ...  (the same PEM files, the same --time)"""
import re, base64, struct, sys
from cryptography import x509
from cryptography.hazmat.primitives.asymmetric import rsa, ec

CURVE = {'secp256r1': 23, 'secp384r1': 24, 'secp521r1': 25}

def entries(path):
    b = open(path, 'rb').read()
    assert b[:4] == b'MVTA' and struct.unpack('>H', b[4:6])[0] == 1
    n = struct.unpack('>H', b[6:8])[0]; i = 16; out = []
    for _ in range(n):
        dl = struct.unpack('>H', b[i:i + 2])[0]; dn = b[i + 2:i + 2 + dl]; i += 2 + dl
        ca, ty = b[i], b[i + 1]; i += 2
        if ty == 1:
            nl = struct.unpack('>H', b[i:i + 2])[0]; nn = b[i + 2:i + 2 + nl]; i += 2 + nl
            el = struct.unpack('>H', b[i:i + 2])[0]; e = b[i + 2:i + 2 + el]; i += 2 + el
            out.append((dn, ca, ('rsa', int.from_bytes(nn, 'big'), int.from_bytes(e, 'big'))))
        else:
            c = b[i]; ql = struct.unpack('>H', b[i + 1:i + 3])[0]; q = b[i + 3:i + 3 + ql]; i += 3 + ql
            out.append((dn, ca, ('ec', c, q)))
    assert i == len(b), 'trailing bytes'
    return out

def want(paths):
    from cryptography.hazmat.primitives import serialization
    out = []
    for p in paths:
        for m in re.finditer(r'-----BEGIN CERTIFICATE-----(.*?)-----END CERTIFICATE-----', open(p).read(), re.S):
            c = x509.load_der_x509_certificate(base64.b64decode(''.join(m.group(1).split())))
            k = c.public_key()
            try: ca = 1 if c.extensions.get_extension_for_class(x509.BasicConstraints).value.ca else 0
            except x509.ExtensionNotFound: ca = 0
            if isinstance(k, rsa.RSAPublicKey):
                key = ('rsa', k.public_numbers().n, k.public_numbers().e)
            elif isinstance(k, ec.EllipticCurvePublicKey):
                key = ('ec', CURVE[k.curve.name], k.public_bytes(serialization.Encoding.X962, serialization.PublicFormat.UncompressedPoint))
            else: continue
            out.append((c.subject.public_bytes(), ca, key, c.not_valid_after.replace(tzinfo=__import__("datetime").timezone.utc).timestamp()))
    return out

ta = entries(sys.argv[1])
built = struct.unpack('>q', open(sys.argv[1], 'rb').read()[8:16])[0]
w = []
for dn, ca, key, na in want(sys.argv[2:]):
    if na >= built and (dn, ca, key) not in w: w.append((dn, ca, key))
bad = [k for k in range(max(len(ta), len(w))) if k >= len(ta) or k >= len(w) or ta[k] != w[k]]
if bad:
    print(f'tacheck: {len(bad)} entries differ (of {len(ta)} / {len(w)}), first {bad[0]}'); sys.exit(1)
print(f'tacheck: {len(ta)} roots = cryptography\'s')
