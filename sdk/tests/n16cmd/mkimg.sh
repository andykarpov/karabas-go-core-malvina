#!/bin/bash
# Н1.6 n16cmd: the FAT16 image: the network commands in its root; /System/Certs/roots.ta = the test CA ca-rsa
# (tests/n1tlsc/certs, built 2026-06-01); /System/Settings for locale.cfg. run.sh adds ports.txt, now.txt, mode.txt.
#   mkimg.sh <image> <command.mvx...>
set -e
IMG=$1; shift
HERE=$(cd "$(dirname "$0")" && pwd)
export MTOOLS_SKIP_CHECK=1 TZ=UTC
rm -f -- "$IMG" "$IMG.ta"
mkfs.fat -C -F 16 -n N16CMD "$IMG" 16384 >/dev/null
python3 "$HERE/../../tools/mkta.py" "$IMG.ta" --time 1780272000 "$HERE/../n1tlsc/certs/ca-rsa.pem" >/dev/null
for c in "$@"; do mcopy -i "$IMG" "$c" ::; done
mmd -i "$IMG" ::System ::System/Certs ::System/Settings
mcopy -i "$IMG" "$IMG.ta" ::System/Certs/roots.ta
rm -f -- "$IMG.ta"
fsck.fat -n "$IMG" >/dev/null
