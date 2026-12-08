#!/bin/bash
# О7.1: the board's SD image /malvina_o7snd.img: FAT16 16 MB, AUTORUN.MVX = o7snd (the DEBUG console = the
# emulator's: "O7SND END 0 WRONG", "KERNEL HALT 0"; timings differ). Phase D writes sectors from LBA 0 up: the image
# is spent by a run (make it again for the next one). -> build/o7board/
set -e
SDK=$(cd "$(dirname "$0")/../.." && pwd)
B=$(cd "$SDK/../build" && pwd)
OUT=$B/o7board
make -s -C "$SDK" o7snd O4_NO_MUTANTS=1 >/dev/null
mkdir -p "$OUT"
export MTOOLS_SKIP_CHECK=1
img=$OUT/malvina_o7snd.img
rm -f -- "$img"
truncate -s 16M "$img"
mkfs.fat -F 16 -n O7SND "$img" >/dev/null
mcopy -i "$img" "$B/sdk/o4/o7snd.mvx" ::AUTORUN.MVX
fsck.fat -n "$img" >/dev/null
cp "$B/sdk/o4/o7snd_out.txt" "$OUT/o7snd_emu.txt"
echo "mk_o7_img: $img"
