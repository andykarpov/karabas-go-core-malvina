#!/bin/bash
# Н1.3 n1tlsc: the FAT16 image: tlsprog.mvx; /System/Certs/roots.ta = the test CAs ca-rsa and ca-ec (tools/mkta.py,
# built 2026-06-01: a clock before that = not set); /System/Certs/test.pem = ca-pem (a root from a .pem file).
# run.sh adds ports.txt and mode.txt to a copy.
#   mkimg.sh <image> <tlsprog.mvx>
set -e
IMG=$1; PROG=$2
HERE=$(cd "$(dirname "$0")" && pwd)
export MTOOLS_SKIP_CHECK=1 TZ=UTC
rm -f -- "$IMG" "$IMG.ta"
mkfs.fat -C -F 16 -n N1TLS "$IMG" 16384 >/dev/null
python3 "$HERE/../../tools/mkta.py" "$IMG.ta" --time 1780272000 "$HERE/certs/ca-rsa.pem" "$HERE/certs/ca-ec.pem" >/dev/null
mcopy -i "$IMG" "$PROG" ::tlsprog.mvx
mmd -i "$IMG" ::System ::System/Certs
mcopy -i "$IMG" "$IMG.ta" ::System/Certs/roots.ta
mcopy -i "$IMG" "$HERE/certs/ca-pem.pem" ::System/Certs/test.pem
rm -f -- "$IMG.ta"
fsck.fat -n "$IMG" >/dev/null
