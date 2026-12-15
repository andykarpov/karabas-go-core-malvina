#!/bin/bash
# О10.3 o10ui: the image: the fonts' disk in Russian (font.img) with /System/Bin/basic.mvx, /w: the sketches'
# programs without their drawing (strip.py: О10.4), close.bas, the files of money.bas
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
for p in counter spiral money; do
	python3 "$HERE/strip.py" "$SK/$p.bas" "$T/$p.bas"
	mcopy -i "$IMG" "$T/$p.bas" ::w/
done
mcopy -i "$IMG" "$HERE/close.bas" "$HERE/расходы.csv" "$HERE/плохой.csv" ::w/
fsck.fat -n "$IMG" >/dev/null
