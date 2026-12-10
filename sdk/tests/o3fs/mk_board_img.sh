#!/bin/bash
# О3.8: the board's images for the two-disk mode: /malvina_o3a.img (AUTORUN.MVX = o3board, A.TXT = "A") and
# /malvina_o3b.img (B.TXT = "B", no AUTORUN: a reset of the machine on B would stop at the loader's menu).
# -> build/malvina_o3a.img, build/malvina_o3b.img
set -e
SDK=$(cd "$(dirname "$0")/../.." && pwd)
B=$(cd "$SDK/.." && pwd)/build
MAKEFLAGS= make -s -C "$SDK" "$B/o3fs/o3board.mvx" >/dev/null
export MTOOLS_SKIP_CHECK=1
for n in a b; do
	IMG=$B/malvina_o3$n.img
	rm -f -- "${IMG:?}"
	mkfs.fat -C -F 16 -n MALVINA_O3${n^^} "$IMG" 16384 >/dev/null
done
printf A > "$B/o3fs/A.TXT"; printf B > "$B/o3fs/B.TXT"
mcopy -i "$B/malvina_o3a.img" "$B/o3fs/o3board.mvx" ::AUTORUN.MVX
mcopy -i "$B/malvina_o3a.img" "$B/o3fs/A.TXT" ::A.TXT
mcopy -i "$B/malvina_o3b.img" "$B/o3fs/B.TXT" ::B.TXT
fsck.fat -n "$B/malvina_o3a.img" >/dev/null && fsck.fat -n "$B/malvina_o3b.img" >/dev/null
echo "mk_board_img: $B/malvina_o3a.img $B/malvina_o3b.img"
