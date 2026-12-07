#!/bin/bash
# О6.4 o6long: many programs at once (tests/o6long/longmain.c); frames l1 .. l3 to look at for now.
#   run.sh <build dir> <emulator> <kernel test .mvx> <o6apps image> <clock.mvx> <count>
set -e
O4=$1; EMU=$2; TEST=$3; IMG=$4; CLOCK=$5; N=$6
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
cp "$IMG" "$T/disk.img"
for k in $(seq 7 "${NFILES:-$N}"); do mcopy -o -i "$T/disk.img" "$CLOCK" "::Programs/Clock$k.mvx"; done
(cd "$T" && timeout "${O4_TIMEOUT:-300}" "$EMU" --load "$TEST" --disk "$T/disk.img" --frames 9000 --quiet --debug-fifo 8 > "$O4/long_out.txt" 2>&1) || true
o=$O4/long_out.txt
grep -v ' ok$' "$o" | grep -v '^EMU ' | tail -5
for f in "$T"/l*_000.png; do [ -f "$f" ] && cp "$f" "$O4/long_$(basename "${f%_000.png}").png"; done
grep -qx 'O6LONG END 0 WRONG' "$o" && grep -c ' ok$' "$o" | sed 's/^/o6long: /; s/$/ checks ok/'
