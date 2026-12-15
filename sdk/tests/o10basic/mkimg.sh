#!/bin/bash
# О10.2 o10basic: the FAT16 image: /System/Bin: basic, sh; for each case of tests/o10lang/cases: /w/NAME (its .bas,
# the files of NAME.d), /in/NAME (stdin), /ref/NAME (the PC's output, the same reference), a line of /cases.txt
# ("NAME args..."; "NAME -" the dialogue: basic without a file; its reference without the echo: noecho.py)
#   mkimg.sh <image> <basic.mvx> <sh.mvx> <cases dir>
set -e
IMG=$1; BAS=$2; SHX=$3; C=$4
T=$(mktemp -d)
trap 'rm -r -- "${T:?}"' EXIT
export MTOOLS_SKIP_CHECK=1
rm -f -- "$IMG"
mkfs.fat -C -F 16 -n O10BAS "$IMG" 16384 >/dev/null
mmd -i "$IMG" ::System ::System/Bin ::w ::in ::ref
mcopy -i "$IMG" "$BAS" ::System/Bin/basic.mvx
mcopy -i "$IMG" "$SHX" ::System/Bin/sh.mvx
: > "$T/empty"
: > "$T/cases.txt"
one() {   # one NAME FILE-OR-EMPTY STDIN ARGS...
	n=$1; f=$2; in=$3; shift 3
	mmd -i "$IMG" "::w/$n"
	[ -n "$f" ] && mcopy -i "$IMG" "$f" "::w/$n/"
	[ -d "$C/$n.d" ] && mcopy -s -i "$IMG" "$C/$n.d/"* "::w/$n/"
	mcopy -i "$IMG" "$in" "::in/$n"
	if [ "$in" = "$C/$n.repl" ]; then   # the dialogue: the PC's reference without the echo of its lines
		python3 "$(dirname "$0")/noecho.py" "$in" "$C/$n.out" "$T/ref"
		mcopy -i "$IMG" "$T/ref" "::ref/$n"
	else
		mcopy -i "$IMG" "$C/$n.out" "::ref/$n"
	fi
	echo "$n $*" >> "$T/cases.txt"
}
for f in "$C"/*.bas; do
	n=$(basename "$f" .bas)
	[ -f "$C/$n.ev" ] && continue   # О10.3: its windows are the PC's fake (msb_fake.c); on the machine: tests/o10ui
	in=$T/empty; [ -f "$C/$n.in" ] && in=$C/$n.in
	if [ -f "$C/$n.args" ]; then one "$n" "$f" "$in" "$n.bas" $(cat "$C/$n.args"); else one "$n" "$f" "$in" "$n.bas" a1 два; fi
done
for f in "$C"/*.repl; do one "$(basename "$f" .repl)" "" "$f" -; done
mcopy -i "$IMG" "$T/cases.txt" ::cases.txt
echo $(( $(ls "$C"/*.bas | wc -l) - $(ls "$C"/*.ev | wc -l) + $(ls "$C"/*.repl | wc -l) )) > "$T/count.txt"   # counted apart from the list
mcopy -i "$IMG" "$T/count.txt" ::count.txt
fsck.fat -n "$IMG" >/dev/null
