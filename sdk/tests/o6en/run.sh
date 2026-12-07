#!/bin/bash
# О6.3 o6en: the system in its built-in English (no locale.cfg) on o6files' disk with Settings.mvx and Apps.mvx added
# (tests/o6en/enmain.c): the texts checked by titles; the frames en_*.png only to look at (no reference: the Russian
# frames of the other tests are the pixel-exact ones).
#   run.sh <build dir> <emulator> <kernel test .mvx> <disk image> <Settings.mvx> <Apps.mvx>
set -e
O4=$1; EMU=$2; TEST=$3; IMG=$4; SET=$5; APPS=$6
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
cp "$IMG" "$T/disk.img"
mcopy -o -i "$T/disk.img" "$SET" ::Programs/Settings.mvx
mcopy -o -i "$T/disk.img" "$APPS" ::System/Apps.mvx
(cd "$T" && timeout "${O4_TIMEOUT:-180}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 6000 --quiet --debug-fifo 8 > "$O4/en_out.txt" 2>&1) || true
o=$O4/en_out.txt
if grep -q 'DEBUG FIFO\|\[DEBUG:\|PANIC\|mv_free:\|  WRONG$' "$o" || [ "$(grep -c '^O6EN END' "$o")" != 1 ] \
	|| ! grep -qx 'O6EN END 0 WRONG' "$o" || ! grep -qx 'KERNEL HALT 0' "$o"; then
	grep -v ' ok$' "$o" | grep -v '^EMU '; cp "$T"/*.png "$O4/" 2>/dev/null || true; echo "o6en: FAILED"; exit 1
fi
grep -c ' ok$' "$o" | sed 's/^/o6en: /; s/$/ checks ok/'
for f in "$T"/en_*_000.png; do cp "$f" "$O4/$(basename "${f%_000.png}").png"; done
echo "o6en: frames to look at: $(cd "$O4" && ls en_*.png | tr '\n' ' ')"
