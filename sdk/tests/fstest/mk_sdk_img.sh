#!/bin/bash
# The board's SD image /malvina_sdk.img (Ф6.8): FAT16 16 MB, AUTORUN.MVX = fstest (runs after every
# reset, Esc = the loader menu), the examples, a Cyrillic name, HOST.TXT. -> build/malvina_sdk.img
set -e
SDK=$(cd "$(dirname "$0")/../.." && pwd)
B=$SDK/../build/sdk
IMG=$SDK/../build/malvina_sdk.img
make -s -C "$SDK" all "$B/fstest.mvx" "$B/exit7.mvx" >/dev/null
rm -f "$IMG"
mkfs.fat -C -F 16 -n MALVINA "$IMG" 16384 >/dev/null
export MTOOLS_SKIP_CHECK=1
printf 'written by the host\n' > "$B/host.txt"
mcopy -i "$IMG" "$B/host.txt" ::HOST.TXT
mcopy -i "$IMG" "$B/fstest.mvx" ::AUTORUN.MVX
for p in clock exit7 files hello midi sound timer window; do mcopy -i "$IMG" "$B/$p.mvx" "::$p.mvx"; done
mcopy -i "$IMG" "$B/window.mvx" "::Привет, Мальвина.mvx"
fsck.fat -n "$IMG" >/dev/null
echo "mk_sdk_img: $IMG"
