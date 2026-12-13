#!/bin/bash
# Н1.2 n1sock: the FAT16 image the emulator mounts as BLK: the program sockprog.mvx (run.sh adds ports.txt to a copy).
#   mkimg.sh <image> <sockprog.mvx>
set -e
IMG=$1; PROG=$2
export MTOOLS_SKIP_CHECK=1 TZ=UTC
rm -f -- "$IMG"
mkfs.fat -C -F 16 -n N1SOCK "$IMG" 16384 >/dev/null
mcopy -i "$IMG" "$PROG" ::sockprog.mvx
fsck.fat -n "$IMG" >/dev/null
