#!/bin/bash
# The board's SD image /malvina_o2.img (О2): FAT16 16 MB, AUTORUN.MVX = o2proc (its pack of programs and
# libraries inside), ktest too. The result on the DEBUG console: "O2PROC END 0 WRONG", "KERNEL HALT 0".
# -> build/malvina_o2.img
set -e
SDK=$(cd "$(dirname "$0")/../.." && pwd)
IMG=$SDK/../build/malvina_o2.img
make -s -C "$SDK" "$SDK/../build/o2proc/o2proc.mvx" "$SDK/../build/sdk/os/ktest.mvx" >/dev/null
rm -f -- "${IMG:?}"
mkfs.fat -C -F 16 -n MALVINA_O2 "$IMG" 16384 >/dev/null
export MTOOLS_SKIP_CHECK=1
mcopy -i "$IMG" "$SDK/../build/o2proc/o2proc.mvx" ::AUTORUN.MVX
mcopy -i "$IMG" "$SDK/../build/sdk/os/ktest.mvx" ::ktest.mvx
fsck.fat -n "$IMG" >/dev/null
echo "mk_o2_img: $IMG"
