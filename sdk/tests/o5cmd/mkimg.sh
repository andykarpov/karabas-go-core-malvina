#!/bin/bash
# О5.6 o5cmd: the FAT16 image: /System/Bin: sh, the commands, spin and stubborn (tool.mvx); /g with files of
# fixed times; /big.txt
#   mkimg.sh <image> <sh.mvx> <tool.mvx> <command.mvx...>
set -e
IMG=$1; SHX=$2; TOOL=$3; shift 3
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1 TZ=UTC
rm -f -- "$IMG"
mkfs.fat -C -F 16 -n O5CMD -i 12345678 "$IMG" 16384 >/dev/null
mmd -i "$IMG" ::System ::System/Bin ::g ::g/sub
mcopy -i "$IMG" "$SHX" ::System/Bin/sh.mvx
for p in spin stubborn; do mcopy -i "$IMG" "$TOOL" "::System/Bin/$p.mvx"; done
for c in "$@"; do mcopy -i "$IMG" "$c" ::System/Bin/; done
printf 'alpha\nbeta\nGamma\n' > "$T/a.txt"
printf 'b\n' > "$T/b.txt"
printf 'мир\nМИР\n' > "$T/Мир.txt"
touch -d '2026-12-06 10:20:00 UTC' "$T/a.txt" "$T/b.txt" "$T/Мир.txt"
mcopy -m -i "$IMG" "$T/a.txt" "$T/Мир.txt" ::g
mcopy -m -i "$IMG" "$T/b.txt" ::g/sub
seq 20000 > "$T/big.txt"
seq 300 > "$T/n300.txt"
mcopy -i "$IMG" "$T/big.txt" "$T/n300.txt" ::
fsck.fat -n "$IMG" >/dev/null
