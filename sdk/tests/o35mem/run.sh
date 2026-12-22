#!/bin/bash
# О35 o35mem: what every program takes of the memory (memmain.c; a measurement, no references): the table to stdout and
# $O4/o35mem.txt. The programs: the packages built here, as o31about. ~1 min.
#   run.sh <build dir> <emulator> <test .mvx>
set -e
O4=$1; EMU=$2; TEST=$3
HERE=$(cd "$(dirname "$0")" && pwd)
SDK=$HERE/../..
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
cp "$O4/font.img" "$T/disk.img"
mmd -i "$T/disk.img" ::Programs ::Programs/Games 2>/dev/null || true
: > "$T/mem.lst"
for d in "$SDK"/packages/*/; do
	id=$(basename "$d")
	grep -q '^file build/' "$d/package.txt" || continue
	while read -r _ a b; do
		mmd -i "$T/disk.img" "::$(dirname "$b")" 2>/dev/null < /dev/null || true
		mcopy -o -i "$T/disk.img" "$SDK/../$a" "::$b" < /dev/null
		case $b in *.mvx) echo "$id /disk/$b" >> "$T/mem.lst";; esac
	done < <(grep '^file ' "$d/package.txt")
done
if [ -n "$O35_ONLY" ]; then     # only these programs, in this order (O35_ONLY="view audius view")
	for id in $O35_ONLY; do grep "^$id " "$T/mem.lst"; done > "$T/only.lst"; mv "$T/only.lst" "$T/mem.lst"
fi
"$SDK/tests/l10n/add_ru.sh" "$T/disk.img"
mcopy -o -i "$T/disk.img" "$T/mem.lst" ::mem.lst
o=$O4/o35mem_out.txt
(cd "$T" && timeout "${O4_TIMEOUT:-400}" "$EMU" --load "$TEST" --disk "$T/disk.img" --rtc "2026-12-22 10:00:00" \
	--frames 40000 --quiet --debug-fifo 8 > "$o" 2>&1) || true
grep -q '^MEMEND ' "$o" || { tail -30 "$o"; echo "o35mem: did not end"; exit 1; }
python3 "$HERE/memtable.py" "$o" | tee "$O4/o35mem.txt"
