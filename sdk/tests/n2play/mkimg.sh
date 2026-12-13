#!/bin/bash
# Н2.2 n2play: the FAT16 image the emulator mounts as BLK, with the files of mkfiles.py (run.sh adds ports.txt and
# mode.txt to a copy; a.pcm, the WAV's frames, stays beside it for run.sh).
#   mkimg.sh <image>
set -e
IMG=$1
D=$(dirname "$IMG")
export MTOOLS_SKIP_CHECK=1 TZ=UTC
python3 "$(dirname "$0")/mkfiles.py" "$D"
rm -f -- "$IMG"
mkfs.fat -C -F 16 -n N2PLAY "$IMG" 16384 >/dev/null
mmd -i "$IMG" ::System
for f in a.wav m.xm m.mod bad.xm; do mcopy -i "$IMG" "$D/$f" "::$f"; done
fsck.fat -n "$IMG" >/dev/null
