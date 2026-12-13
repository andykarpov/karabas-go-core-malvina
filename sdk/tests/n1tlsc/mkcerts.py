#!/usr/bin/env python3
"""Н1.3 n1tlsc: the test certificates (kept in certs/, made once: run again only to change them). Validity 2026-01-01
.. 2125-12-31 (the expired one: 2020 .. 2021). Names: test.malvina (+ localhost).
  ca-rsa (RSA-2048) -> srv-rsa (RSA-2048), srv-expired
  ca-ec (P-256)     -> srv-ec (P-256)
  ca-pem (P-256)    -> srv-pem: its CA only as a .pem file on the disk (/System/Certs/test.pem), not in roots.ta
  ca-other          -> srv-untrusted: a CA the client does not know
usage: mkcerts.py <certs dir>"""
import datetime, sys
from cryptography import x509
from cryptography.x509.oid import NameOID
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import rsa, ec

D = sys.argv[1]
T0, T1 = datetime.datetime(2026, 1, 1), datetime.datetime(2125, 12, 31)
E0, E1 = datetime.datetime(2020, 1, 1), datetime.datetime(2021, 1, 1)

def key(kind): return rsa.generate_private_key(65537, 2048) if kind == 'rsa' else ec.generate_private_key(ec.SECP256R1())
def name(cn): return x509.Name([x509.NameAttribute(NameOID.ORGANIZATION_NAME, 'Malvina test'), x509.NameAttribute(NameOID.COMMON_NAME, cn)])

def save(n, k, c):
    open(f'{D}/{n}.key', 'wb').write(k.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
    open(f'{D}/{n}.pem', 'wb').write(c.public_bytes(serialization.Encoding.PEM))

def ca(n, kind):
    k = key(kind)
    c = (x509.CertificateBuilder().subject_name(name(n)).issuer_name(name(n)).public_key(k.public_key())
         .serial_number(x509.random_serial_number()).not_valid_before(T0).not_valid_after(T1)
         .add_extension(x509.BasicConstraints(ca=True, path_length=None), critical=True)
         .add_extension(x509.KeyUsage(False, False, False, False, False, True, True, False, False), critical=True)
         .sign(k, hashes.SHA256()))
    save(n, k, c)
    return k, c

def srv(n, kind, cak, cac, t0=T0, t1=T1):
    k = key(kind)
    c = (x509.CertificateBuilder().subject_name(name('test.malvina')).issuer_name(cac.subject).public_key(k.public_key())
         .serial_number(x509.random_serial_number()).not_valid_before(t0).not_valid_after(t1)
         .add_extension(x509.SubjectAlternativeName([x509.DNSName('test.malvina'), x509.DNSName('localhost')]), critical=False)
         .add_extension(x509.BasicConstraints(ca=False, path_length=None), critical=True)
         .sign(cak, hashes.SHA256()))
    save(n, k, c)

rk, rc = ca('ca-rsa', 'rsa'); srv('srv-rsa', 'rsa', rk, rc); srv('srv-expired', 'rsa', rk, rc, E0, E1)
ek, ecc = ca('ca-ec', 'ec'); srv('srv-ec', 'ec', ek, ecc)
pk, pc = ca('ca-pem', 'ec'); srv('srv-pem', 'ec', pk, pc)
ok, oc = ca('ca-other', 'rsa'); srv('srv-untrusted', 'rsa', ok, oc)
