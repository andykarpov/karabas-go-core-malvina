#!/bin/bash
# О10.3 o10ui: the image: the fonts' disk in Russian (font.img) with /System/Bin/basic.mvx, /w: the sketches'
# programs (О10.4: with their drawing), close.bas, the files of money.bas; О10.4: save.bas, sound.bas, its sounds (mksnd.py)
#   mkimg.sh <image> <font.img> <basic.mvx>
set -e
IMG=$1; FONT=$2; BAS=$3
HERE=$(cd "$(dirname "$0")" && pwd)
SK=$HERE/../../../docs/sketches/o10-basic
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
cp "$FONT" "$IMG"
mmd -i "$IMG" ::System/Bin 2>/dev/null || true
mmd -i "$IMG" ::w
mcopy -i "$IMG" "$BAS" ::System/Bin/basic.mvx
for p in counter spiral money draw; do mcopy -i "$IMG" "$SK/$p.bas" ::w/; done
python3 "$HERE/mksnd.py" "$T" "$HERE/../o7mod/mkmod.py" > /dev/null
mcopy -i "$IMG" "$HERE/close.bas" "$HERE/save.bas" "$HERE/sound.bas" "$T/a.wav" "$T/a.mid" "$T/a.mod" "$HERE/expenses.csv" "$HERE/плохой.csv" ::w/
fsck.fat -n "$IMG" >/dev/null
