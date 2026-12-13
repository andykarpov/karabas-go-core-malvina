#!/bin/bash
# Н1.4 n1zifi: the FAT16 image the emulator mounts as BLK (run.sh adds ports.txt and mode.txt to a copy).
#   mkimg.sh <image>
set -e
IMG=$1
export MTOOLS_SKIP_CHECK=1 TZ=UTC
rm -f -- "$IMG"
mkfs.fat -C -F 16 -n N1ZIFI "$IMG" 16384 >/dev/null
mmd -i "$IMG" ::System
fsck.fat -n "$IMG" >/dev/null
