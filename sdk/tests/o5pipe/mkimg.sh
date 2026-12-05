#!/bin/bash
# О5.1 o5pipe: the FAT16 image the emulator mounts as BLK: hello.txt and the program pipeprog.mvx.
#   mkimg.sh <image> <pipeprog.mvx>
set -e
IMG=$1; PROG=$2
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC
printf 'hello from the fs task :)\n' > "$T/hello.txt"
rm -f -- "$IMG"
mkfs.fat -C -F 16 -n O5PIPE "$IMG" 16384 >/dev/null
mcopy -i "$IMG" "$T/hello.txt" ::hello.txt
mcopy -i "$IMG" "$PROG" ::pipeprog.mvx
fsck.fat -n "$IMG" >/dev/null
